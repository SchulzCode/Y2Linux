use super::*;
use crate::commands::session::{client as ask, install};
use crate::testing::Fixture;
use serde_json::{json, Value};
use std::{
    fs,
    io::{BufRead, BufReader},
    os::unix::net::UnixStream,
    sync::{Arc, Mutex},
    thread::JoinHandle,
    time::Instant,
};
use y2p_core::command::{Outcome as Ran, Scripted};

/// Test clocks run this much faster; the ten-minute waits of the failure screen faster still.
const SCALE: f64 = 0.05;
const FAILURE_SCALE: f64 = 0.004;

/// A session over real processes (shell scripts, Python where one talks to the socket).
struct Player {
    fixture: Fixture,
    notify: OwnedFd,
    scale: f64,
    thread: Option<JoinHandle<Result<(), Failure>>>,
}

const TALK: &str = r#"
import os, socket, sys, time
s = socket.socket(socket.AF_UNIX); s.connect(os.environ['Y2_SESSION_SOCKET'])
say = lambda text: s.sendall(text.encode() + b'\n')
log = open(os.environ['LOG'], 'a', buffering=1)
"#;

impl Player {
    fn new() -> (Self, OwnedFd) {
        let fixture = Fixture::new();
        fixture
            .mkdir("/run/y2")
            .mkdir("/data/apps")
            .mkdir("/data/system/platform")
            .mkdir("/data/updates")
            .put("/sys/class/backlight/y2-backlight/bl_power", "0\n")
            .put("/sys/class/power_supply/BAT0/status", "Discharging\n")
            .mkdir("/sys/block");
        let (stop, notify) = sys::pipe(libc::O_NONBLOCK).unwrap();
        let player = Self {
            fixture,
            notify,
            scale: SCALE,
            thread: None,
        };
        let log = player.log_path();
        player.script(
            "/usr/libexec/reborn-splash",
            &format!("echo \"screen $1\" >> {log}\ntrap 'echo screen-end >> {log}; exit 0' TERM\nwhile :; do sleep 0.02; done"),
        );
        // The starter: what it was given, then the program as this test's user.
        player.script(
            "/usr/libexec/y2/y2-app-run",
            &format!("echo \"runs as $1 $2 $3\" >> {log}\nshift 3\nexec \"$@\""),
        );
        player
            .fixture
            .put("/proc/self/status", "Name:\tx\nSeccomp:\t0\n");
        (player, stop)
    }

    fn log_path(&self) -> String {
        self.fixture.path("/log").to_string_lossy().into_owned()
    }

    fn script(&self, name: &str, body: &str) {
        self.fixture
            .put_mode(name, &format!("#!/bin/sh\n{body}\n"), 0o755);
    }

    /// The image's default home: it owns Power, as Reborn does.
    fn image_home(&self, body: &str) {
        self.script("/usr/bin/player", body);
        let manifest = json!({"schema": 1, "id": "player", "name": "Player", "version": "1",
            "api": 1, "role": "home", "exec": "/usr/bin/player", "default": true,
            "power": "program", "control": "/run/player.sock", "splash_handoff": true,
            "logs": "/data/player/logs", "directories": ["/data/player", "/run/player"]});
        self.fixture
            .put_json("/usr/share/y2linux/programs/player.json", &manifest);
    }

    fn offer(&self, id: &str, role: &str, text: &str) -> String {
        let folder = format!("/media/internal/music/Apps/{id}");
        let manifest = json!({"schema": 1, "id": id, "name": id, "version": "1", "api": 1,
            "role": role, "exec": "bin/run"});
        self.fixture
            .put_json(&format!("{folder}/manifest.json"), &manifest)
            .put(&format!("{folder}/bin/run"), text);
        folder
    }

    /// Install a program written in Python that has said hello to the session.
    fn install(&self, id: &str, role: &str, body: &str) {
        let body = TALK.replace("os.environ['LOG']", &format!("{:?}", self.log_path())) + body;
        let folder = self.offer(id, role, &format!("#!/usr/bin/env python3\n{body}\n"));
        install::install(&self.fixture.root, &folder).unwrap();
    }

    /// A device with one key: a pipe stands in for its node.
    fn button(&self, code: u32) -> fs::File {
        let word = code / libc::c_ulong::BITS;
        let bit = 1u64 << (code % libc::c_ulong::BITS);
        let bitmap = format!("{bit:x}{}", " 0".repeat(word as usize));
        self.fixture
            .put("/sys/class/input/event0/device/capabilities/key", &bitmap)
            .mkdir("/dev/input");
        let node = self.fixture.path("/dev/input/event0");
        let made = std::process::Command::new("mkfifo").arg(&node).status();
        assert!(made.unwrap().success());
        // Open for both, so that neither end waits for the other.
        fs::File::options()
            .read(true)
            .write(true)
            .open(&node)
            .unwrap()
    }

    fn start(&mut self, stop: OwnedFd) {
        let root = self.fixture.root.clone();
        let mut session = Session::new(&root, stop, self.scale).unwrap();
        self.thread = Some(std::thread::spawn(move || session.run()));
    }

    fn log(&self) -> Vec<String> {
        fs::read_to_string(self.fixture.path("/log"))
            .unwrap_or_default()
            .lines()
            .map(str::to_owned)
            .collect()
    }

    fn count(&self, line: &str) -> usize {
        self.log().iter().filter(|l| *l == line).count()
    }

    fn wait(&self, what: &str, done: impl Fn(&Self) -> bool) {
        let until = Instant::now() + Duration::from_secs(15);
        while !done(self) {
            assert!(Instant::now() < until, "{what}; log: {:?}", self.log());
            std::thread::sleep(Duration::from_millis(5));
        }
    }

    fn front(&self) -> Option<String> {
        y2p_core::front::record(&self.fixture.root).map(|f| f.id)
    }

    fn ask(&self, op: &str, id: Option<&str>) -> Result<(), String> {
        ask::ask(&self.fixture.root, op, id)
    }

    /// A platform request over the session's socket, as sleep sends it.
    fn platform(&self, op: &str, dark: bool) -> Value {
        let mut stream = UnixStream::connect(self.fixture.path("/run/y2/session.sock")).unwrap();
        let request = json!({"version": 1, "id": 6582, "command": {"op": op, "dark": dark}});
        stream.write_all(format!("{request}\n").as_bytes()).unwrap();
        let mut line = String::new();
        BufReader::new(stream).read_line(&mut line).unwrap();
        serde_json::from_str(&line).unwrap()
    }

    fn stop(&mut self) -> Result<(), Failure> {
        sys::signal_note(self.notify.as_raw_fd(), b's');
        self.thread.take().unwrap().join().unwrap()
    }
}

impl Drop for Player {
    fn drop(&mut self) {
        if self.thread.is_some() {
            let _ = self.stop();
        }
    }
}

const WAITING: &str =
    "echo player >> LOG\ntrap 'echo player-end >> LOG; exit 0' TERM\nwhile :; do sleep 0.02; done";

fn waiting(player: &Player) -> String {
    WAITING.replace("LOG", &player.log_path())
}

#[test]
fn an_app_is_opened_from_the_home_and_returns_to_it() {
    let (mut player, stop) = Player::new();
    player.image_home(&waiting(&player));
    player.install(
        "hello",
        "app",
        "log.write('hello\\n'); say('{\"op\":\"ready\"}'); time.sleep(0.3)",
    );
    player.start(stop);
    player.wait("the home starts", |p| p.count("player") == 1);
    assert_eq!(
        player.ask("open", Some("missing")).unwrap_err(),
        "not_installed"
    );
    assert_eq!(
        player.ask("open", Some("player")).unwrap_err(),
        "not_an_app"
    );
    assert_eq!(player.ask("close", None).unwrap_err(), "no_app_open");
    player.ask("open", Some("hello")).unwrap();
    player.wait("the app runs", |p| p.count("hello") == 1);
    assert_eq!(player.front().as_deref(), Some("hello"));
    let gone = install::remove(&player.fixture.root, "hello");
    // The fixture's /proc has no such process, so nothing is "running" there: the real check is
    // y2p_core::front's own test.
    assert!(gone.is_ok());
    player.wait("the home is back", |p| p.count("player") == 2);
    assert_eq!(
        player.log(),
        [
            "player",
            "player-end",
            "runs as 20000 30001,30002,30003 1",
            "hello",
            "player"
        ]
    );
    player.stop().unwrap();
    assert_eq!(
        player.front().as_deref(),
        Some("player"),
        "serve() withdraws the record"
    );
}

#[test]
fn a_managed_home_draws_sleeps_wakes_and_answers_the_update_check() {
    let (mut player, stop) = Player::new();
    player.image_home(&waiting(&player));
    player.install(
        "launcher",
        "home",
        r#"
say('{"op":"ready"}')
for line in s.makefile():
    log.write(line)
    if 'screen_off' in line: say('{"op":"screen_is_off"}')
"#,
    );
    install::choose_home(&player.fixture.root, "launcher").unwrap();
    player.start(stop);
    let ready = "/run/y2/application-ready.json";
    player.wait("the first frame", |p| p.fixture.exists(ready));
    assert_eq!(
        player.platform("status", false)["result"]["healthy"],
        json!(true)
    );
    let refused = player.platform("sleep_prepare", false);
    assert_eq!(refused["error"], json!("screen_not_off"), "lit");
    // Nobody but the program speaks for it.
    let mut other = UnixStream::connect(player.fixture.path("/run/y2/session.sock")).unwrap();
    other.write_all(b"{\"op\":\"screen_is_off\"}\n").unwrap();
    assert_eq!(player.platform("sleep_prepare", false)["ok"], json!(false));
    // Left alone it goes dark; only then the player may sleep.
    player.wait("dark", |p| p.count(r#"{"event":"screen_off"}"#) == 1);
    let light = "/sys/class/backlight/y2-backlight/bl_power";
    player.wait("light off", |p| p.fixture.read(light) == "4\n");
    player.wait("ready to sleep", |p| {
        p.platform("sleep_prepare", false)["result"]
            == json!({"sleep_ready": true, "screen_off": true})
    });
    let dark = player.platform("sleep_restore", true);
    // The sleep receipt calls a wake without `sleep_ready` a failed one.
    let answer = |off: bool| json!({"sleep_ready": true, "screen_off": off});
    assert_eq!(dark["result"], answer(true));
    assert_eq!(player.count(r#"{"event":"screen_on"}"#), 0);
    let lit = player.platform("sleep_restore", false);
    assert_eq!(lit["result"], answer(false));
    player.wait("lit again", |p| p.count(r#"{"event":"screen_on"}"#) == 1);
    player.wait("light on", |p| p.fixture.read(light) == "0\n");
    player.stop().unwrap();
}

#[test]
fn a_home_that_fails_gives_way_to_the_default_one() {
    let (mut player, stop) = Player::new();
    player.image_home(&waiting(&player));
    player.install("broken", "home", "log.write('broken\\n'); sys.exit(3)");
    install::choose_home(&player.fixture.root, "broken").unwrap();
    player.start(stop);
    player.wait("the default home", |p| p.count("player") == 1);
    assert_eq!(player.count("broken"), 3);
    let last = player
        .fixture
        .read("/data/system/platform/program-last.json");
    let last: LastFailure = serde_json::from_str(&last).unwrap();
    assert_eq!(
        (last.id.as_str(), last.reason.as_str()),
        ("broken", "exited")
    );
    assert_eq!((last.status, last.home_replaced), (Some(3), true));
    // Asking for the home again does not bring the broken one back.
    player.ask("home", None).unwrap();
    assert_eq!(player.front().as_deref(), Some("player"));
}

#[test]
fn a_home_that_never_draws_is_given_up_and_a_program_that_ignores_stop_is_killed() {
    let (mut player, stop) = Player::new();
    player.image_home(&waiting(&player));
    player.install(
        "dark",
        "home",
        "import signal; signal.signal(signal.SIGTERM, signal.SIG_IGN); log.write('dark\\n'); time.sleep(60)",
    );
    install::choose_home(&player.fixture.root, "dark").unwrap();
    player.start(stop);
    player.wait("the default home", |p| p.count("player") == 1);
    assert_eq!(player.count("dark"), 1);
}

#[test]
fn an_update_waiting_for_its_check_starts_the_default_home() {
    let (mut player, stop) = Player::new();
    player.image_home(&waiting(&player));
    player.install(
        "launcher",
        "home",
        "log.write('launcher\\n'); time.sleep(60)",
    );
    install::choose_home(&player.fixture.root, "launcher").unwrap();
    let state = "/data/updates/state.json";
    player
        .fixture
        .put(state, r#"{"schema": 2, "state": "PendingHealth"}"#);
    player.start(stop);
    player.wait("the default home", |p| p.count("player") == 1);
    assert_eq!(player.count("launcher"), 0);
    let refused = player.ask("open", Some("launcher")).unwrap_err();
    assert_eq!(refused, "update_check");
}

/// The default home fails at every start (#49).
fn failing() -> (Player, OwnedFd, Arc<Mutex<Vec<String>>>) {
    let (mut player, stop) = Player::new();
    player.scale = FAILURE_SCALE;
    player.image_home(&format!("echo player >> {}\nexit 101", player.log_path()));
    let calls = Arc::new(Mutex::new(Vec::new()));
    let seen = calls.clone();
    let runner = Scripted::responding(move |argv, _| {
        seen.lock().unwrap().push(argv[1..].join(" "));
        let saved = argv.contains(&"sd");
        Ran {
            ok: true,
            reason: None,
            output: Some(format!("{{\"saved\": {saved}}}")),
        }
    });
    player.fixture.root = player.fixture.root.clone().with_runner(Arc::new(runner));
    (player, stop, calls)
}

#[test]
fn an_exhausted_budget_shows_the_screen_and_a_card_change_retries() {
    let (mut player, stop, calls) = failing();
    let state = "/data/updates/state.json";
    player
        .fixture
        .put(state, r#"{"schema": 2, "state": "PendingHealth"}"#);
    player.start(stop);
    player.wait("the screen", |p| p.count("screen --failed") == 1);
    assert_eq!(player.count("player"), 5);
    let record = player
        .fixture
        .read("/data/logs/session/supervisor-last.json");
    assert!(record.contains("restart_budget_exhausted"), "{record}");
    player.fixture.mkdir("/sys/block/mmcblk1");
    player.wait("the screen again", |p| p.count("screen --failed") == 2);
    assert_eq!(player.count("player"), 10);
    // Never powered off under an update that waits for its check; the light goes out.
    player.wait("the light goes out", |p| p.count("screen-end") == 2);
    std::thread::sleep(Duration::from_millis(300));
    let light = "/sys/class/backlight/y2-backlight/bl_power";
    player.wait("light off", |p| p.fixture.read(light) == "4\n");
    let calls = calls.lock().unwrap().clone();
    let report = |to: &str| format!("report save --to {to} --topic crash");
    assert_eq!(
        calls,
        [report("internal"), report("sd")],
        "one report a boot, no power-off"
    );
    player.stop().unwrap();
}

#[test]
fn on_battery_the_player_powers_off_after_the_wait_and_a_stop_ends_the_screen() {
    let (mut player, stop, calls) = failing();
    player.start(stop);
    let off = "shutdown poweroff --reason service";
    player.wait("the power-off", |_| {
        calls.lock().unwrap().iter().any(|c| c == off)
    });
    assert_eq!(player.count("screen-end"), 1);
    player.stop().unwrap();
}

#[test]
fn a_home_that_owns_power_and_ends_cleanly_ends_the_session() {
    let (mut player, stop) = Player::new();
    player.image_home("exit 0");
    player.start(stop);
    player.thread.take().unwrap().join().unwrap().unwrap();
    assert_eq!(player.log(), Vec::<String>::new());
    assert!(
        player.fixture.path("/run/player").is_dir(),
        "its directories were made"
    );
    assert!(player
        .fixture
        .exists("/data/player/logs/startup-last.jsonl"));
}

#[test]
fn a_program_is_checked_before_it_is_copied() {
    let (player, _stop) = Player::new();
    let root = &player.fixture.root;
    player.image_home("exit 0");
    let folder = player.offer("tool", "app", "#!/bin/sh\n");
    let manifest = format!("{folder}/manifest.json");
    let written: Value = serde_json::from_str(&player.fixture.read(&manifest)).unwrap();
    let refused = |field: &str, value: Value, reason: &str| {
        let mut changed = written.clone();
        changed[field] = value;
        player.fixture.put_json(&manifest, &changed);
        assert_eq!(
            install::install(root, &folder).unwrap_err(),
            reason,
            "{field}"
        );
    };
    refused("exec", json!("../../../bin/sh"), "manifest_exec");
    refused("exec", json!("/bin/sh"), "manifest_exec");
    refused("exec", json!("bin/other"), "no_program_file");
    refused("id", json!("../x"), "manifest_id");
    refused("id", json!("player"), "part_of_the_system");
    refused("api", json!(7), "needs_newer_player");
    refused("buttons", json!("game"), "manifest_buttons"); // since interface 4
    refused(
        "permissions",
        json!(["sound"]),
        "manifest_permissions", // interface 1 has none
    );
    // One for a newer player says so, whatever else in it is unknown here.
    let mut newer = written.clone();
    newer["api"] = json!(7);
    newer["permissions"] = json!(["telepathy"]);
    player.fixture.put_json(&manifest, &newer);
    let refusal = install::install(root, &folder).unwrap_err();
    assert_eq!(refusal, "needs_newer_player");
    for (role, permissions, reason) in [
        ("app", json!(["telepathy"]), "manifest_unreadable"),
        ("app", json!(["sound", "sound"]), "manifest_permissions"),
        ("app", json!(["music"]), "manifest_permissions"), // since interface 3
        ("app", json!(["listening"]), "manifest_permissions"), // since interface 5
        ("app", json!(["video"]), "manifest_permissions"), // since interface 6
        ("home", json!(["sound"]), "manifest_home_needs_full_access"),
    ] {
        let mut changed = written.clone();
        changed["api"] = json!(2);
        changed["role"] = json!(role);
        changed["permissions"] = permissions;
        player.fixture.put_json(&manifest, &changed);
        assert_eq!(install::install(root, &folder).unwrap_err(), reason);
    }
    // What was listened to can't be sent anywhere.
    let mut sends = written.clone();
    sends["api"] = json!(5);
    sends["permissions"] = json!(["listening", "files", "network"]);
    player.fixture.put_json(&manifest, &sends);
    let refusal = install::install(root, &folder).unwrap_err();
    assert_eq!(refusal, "manifest_listening_and_network");
    refused("power", json!("program"), "manifest_image_only_field");
    player.fixture.put_json(&manifest, &written);
    let link = player.fixture.path(&format!("{folder}/link"));
    std::os::unix::fs::symlink("/etc/passwd", &link).unwrap();
    assert_eq!(install::install(root, &folder).unwrap_err(), "special_file");
    fs::remove_file(&link).unwrap();
    assert_eq!(install::install(root, &folder).unwrap(), "tool");
    // Its own files stay over an update and go with a removal.
    player.fixture.put("/data/apps/tool/data/score", "9");
    install::install(root, &folder).unwrap();
    assert_eq!(player.fixture.read("/data/apps/tool/data/score"), "9");
    assert_eq!(
        install::choose_home(root, "tool").unwrap_err(),
        "not_a_home"
    );
    let failure = "/data/system/platform/program-last.json";
    let last = json!({"schema": 1, "id": "tool", "name": "Tool", "reason": "exited",
        "status": 3, "home_replaced": false});
    player.fixture.put_json(failure, &last);
    player
        .fixture
        .put("/data/logs/session/tool/startup-last.jsonl", "");
    install::remove(root, "tool").unwrap();
    for gone in ["/data/apps/tool", "/data/logs/session/tool", failure] {
        assert!(!player.fixture.exists(gone), "{gone}");
    }
    assert_eq!(install::remove(root, "tool").unwrap_err(), "not_installed");
}

/// A home that waits, an app with `permissions` whose Python is `body`, and the session running.
fn with_app(permissions: Value, body: &str) -> Player {
    let (mut player, stop) = Player::new();
    player.image_home("while :; do sleep 0.02; done");
    let body = TALK.replace("os.environ['LOG']", &format!("{:?}", player.log_path())) + body;
    let folder = player.offer("tool", "app", &format!("#!/usr/bin/env python3\n{body}\n"));
    let manifest = json!({"schema": 1, "id": "tool", "name": "Tool", "version": "1", "api": 6,
        "role": "app", "exec": "bin/run", "permissions": permissions});
    player
        .fixture
        .put_json(&format!("{folder}/manifest.json"), &manifest);
    install::install(&player.fixture.root, &folder).unwrap();
    player.start(stop);
    player.wait("the home", |p| p.front().as_deref() == Some("player"));
    player
}

#[test]
fn an_apps_screen_stays_on_while_it_is_watched_and_then_goes_dark_after_the_owners_time() {
    let body = "import time\nsay('{\"op\":\"ready\"}')\nsay('{\"op\":\"keep_lit\",\"on\":true}')\n\
                time.sleep(1.5)\nlog.write('over\\n')\nsay('{\"op\":\"keep_lit\",\"on\":false}')\n\
                for line in s.makefile(): log.write(line)\n";
    let mut player = with_app(json!([]), body);
    // Half a second of the test's clock; the session's own time would be three.
    player.fixture.put("/run/y2/screen-timeout", "10\n");
    let opened = Instant::now();
    player.ask("open", Some("tool")).unwrap();
    let dark = r#"{"event":"screen_off"}"#;
    player.wait("dark", |p| p.count(dark) == 1);
    let log = player.log();
    let at = |line: &str| log.iter().position(|l| l == line);
    assert!(at("over") < at(dark), "{log:?}");
    assert!(
        opened.elapsed() < Duration::from_secs(4),
        "the owner's time"
    );
    player.stop().unwrap();
}

/// Ask over the socket and keep the answer (and what came with it) in the log.
const ASK: &str = r#"
def ask(line):
    say(line)
    text, fds, _, _ = socket.recv_fds(s, 4096, 1)
    log.write(text.decode().strip() + '\n')
    return fds
"#;

#[test]
fn an_app_runs_as_its_own_user_and_can_ask_nothing_about_others() {
    let body = format!(
        "{ASK}\nlog.write(os.environ['Y2_SESSION_SOCKET'][-24:] + '\\n')\n\
         log.write(','.join(k for k in os.environ if k.startswith('SECRET')) + '.\\n')\n\
         for op in ['open\",\"id\":\"tool', 'home', 'status', 'nonsense', 'sound', 'volume']:\n    \
         ask('{{\"op\":\"' + op + '\"}}')\n\
         ask('{{\"id\":1,\"command\":{{\"op\":\"sleep_prepare\"}}}}')\n\
         ask('{{\"op\":\"file\",\"path\":\"sd/a\"}}')\n\
         ask('{{\"op\":\"music_add\",\"path\":\"sd/a.mp3\"}}')\n\
         ask('{{\"op\":\"listening\"}}')\n\
         log.write('done\\n')\ntime.sleep(60)"
    );
    let mut player = with_app(json!([]), &body);
    player.ask("open", Some("tool")).unwrap();
    player.wait("its questions", |p| p.count("done") == 1);
    assert_eq!(player.count("runs as 20000 30001 0"), 1);
    assert_eq!(player.count("/run/y2-app/session.sock"), 1);
    let refused = r#"{"ok":false,"reason":"not_allowed"}"#;
    assert_eq!(player.count(refused), 10, "{:?}", player.log());
    assert_eq!(
        player.front().as_deref(),
        Some("tool"),
        "nothing it asked was done"
    );
    player.ask("close", None).unwrap();
    player.wait("the home again", |p| p.front().as_deref() == Some("player"));
    player.stop().unwrap();
}

#[test]
fn an_app_opened_over_another_one_opens() {
    let mut player = with_app(json!([]), "time.sleep(60)");
    player.install("other", "app", "time.sleep(60)");
    player.ask("open", Some("tool")).unwrap();
    player.wait("the first app", |p| p.front().as_deref() == Some("tool"));
    player.ask("open", Some("other")).unwrap();
    player.wait("the second app", |p| p.front().as_deref() == Some("other"));
    player.ask("close", None).unwrap();
    player.wait("the home again", |p| p.front().as_deref() == Some("player"));
    player.stop().unwrap();
}

#[test]
fn files_come_from_the_storages_alone() {
    let names = [
        "sd/Books/a.txt",
        "sd/Books",
        "sd/../data/secret",
        "sd/link",
        "sd/Books/../../../data/secret",
        "data/secret",
        "/data/secret",
        "sd/pipe",
        "sd/none",
        "internal/song",
    ];
    let body = format!(
        "{ASK}\nimport json, stat\nfor name in json.loads({:?}):\n    \
         fds = ask(json.dumps({{'op': 'file', 'path': name}}))\n    \
         kind = [os.read(f, 99).decode() if stat.S_ISREG(os.fstat(f).st_mode) \
         else ' '.join(sorted(os.listdir(f))) for f in fds]\n    \
         log.write(name + ' = ' + str(kind) + '\\n')\nlog.write('done\\n')\ntime.sleep(60)",
        json!(names).to_string()
    );
    let mut player = with_app(json!(["files"]), &body);
    player
        .fixture
        .put("/media/sd/Books/a.txt", "words")
        .put("/media/internal/music/song", "la")
        .put("/data/secret", "hidden");
    let link = player.fixture.path("/media/sd/link");
    std::os::unix::fs::symlink(player.fixture.path("/data/secret"), link).unwrap();
    let pipe = player.fixture.path("/media/sd/pipe");
    let made = std::process::Command::new("mkfifo").arg(pipe).status();
    assert!(made.unwrap().success());
    player.ask("open", Some("tool")).unwrap();
    player.wait("its questions", |p| p.count("done") == 1);
    assert_eq!(player.count("sd/Books/a.txt = ['words']"), 1);
    assert_eq!(player.count("sd/Books = ['a.txt']"), 1);
    assert_eq!(player.count("internal/song = ['la']"), 1);
    for name in names
        .iter()
        .filter(|n| !["sd/Books/a.txt", "sd/Books", "internal/song"].contains(n))
    {
        assert_eq!(
            player.count(&format!("{name} = []")),
            1,
            "{name}: {:?}",
            player.log()
        );
    }
    player.stop().unwrap();
}

#[test]
fn the_listening_history_is_one_file_to_read_and_needs_its_own_permission() {
    let body = format!(
        "{ASK}\nfor _ in range(2):\n    \
         fds = ask('{{\"op\":\"listening\"}}')\n    \
         log.write(str([os.read(f, 99).decode() for f in fds]) + '\\n')\n    \
         for f in fds:\n        \
             try: os.write(f, b'x')\n        \
             except OSError: log.write('read only\\n')\n    \
         os.path.exists({mark:?}) or open({mark:?}, 'w')\n    \
         while os.path.exists({mark:?}) and _ == 0: time.sleep(0.01)\n\
         log.write('done\\n')\ntime.sleep(60)",
        mark = "MARK"
    );
    let share = y2p_contract::programs::LISTENING;
    let refused = "{\"ok\":false,\"reason\":\"not_allowed\"}";
    for (permissions, answers) in [
        (
            json!(["listening"]),
            ["['plays']", "{\"ok\":false,\"reason\":\"no_history\"}"],
        ),
        (json!(["files"]), [refused, refused]),
    ] {
        let mark = std::env::temp_dir().join(format!("y2-listening-{}", std::process::id()));
        let _ = fs::remove_file(&mark);
        let body = body.replace("MARK", &mark.to_string_lossy());
        let mut player = with_app(permissions, &body);
        player.fixture.put(share, "plays");
        player.ask("open", Some("tool")).unwrap();
        player.wait("the first answer", |_| mark.exists());
        assert!(player.count(answers[0]) >= 1, "{:?}", player.log());
        // A link in its place is not followed.
        player.fixture.put("/data/secret", "hidden");
        let share = player.fixture.path(share);
        fs::remove_file(&share).unwrap();
        std::os::unix::fs::symlink(player.fixture.path("/data/secret"), &share).unwrap();
        fs::remove_file(&mark).unwrap();
        player.wait("the second answer", |p| p.count("done") == 1);
        assert!(player.count(answers[1]) >= 1, "{:?}", player.log());
        assert_eq!(player.count("hidden"), 0);
        player.stop().unwrap();
    }
}

#[test]
fn an_app_that_talks_too_much_is_dropped_and_the_player_still_listens() {
    let body = "try:\n    for _ in range(100000): say('{\"op\":\"volume\",\"change\":1}' * 1 + '\\n' * 40)\n\
                except OSError: log.write('dropped\\n')\ntime.sleep(60)";
    let mut player = with_app(json!(["sound"]), body);
    player.ask("open", Some("tool")).unwrap();
    player.wait("the end of its connection", |p| p.count("dropped") == 1);
    player.ask("close", None).unwrap();
    player.wait("the home again", |p| p.front().as_deref() == Some("player"));
    player.stop().unwrap();
}

#[test]
fn a_player_that_cannot_isolate_opens_no_app() {
    let mut player = with_app(json!([]), "time.sleep(60)");
    player.fixture.put("/proc/self/status", "Name:\tx\n");
    let refused = player.ask("open", Some("tool")).unwrap_err();
    assert_eq!(refused, "isolation_unavailable");
    assert_eq!(player.front().as_deref(), Some("player"));
    player.stop().unwrap();
}

/// A curtain that tells its look, frees the display when the program is gone and ends once the next
/// one has drawn (here: when the session lets go of it, or after a while).
fn with_curtain(player: &Player) {
    let log = player.log_path();
    player.script(
        "/usr/libexec/y2/y2-curtain",
        &format!(
            "echo \"curtain $2\" >> {log}\necho 1\nwhile kill -0 $1 2>/dev/null && \
             ! grep -q '^State:.Z' /proc/$1/status; do sleep 0.01; done\necho 2\n\
             echo curtain-free >> {log}\nsleep 0.05"
        ),
    );
}

#[test]
fn the_last_picture_stays_on_between_two_programs() {
    let mut player = with_app(json!([]), "time.sleep(60)");
    with_curtain(&player);
    player.ask("open", Some("tool")).unwrap();
    player.wait("the app", |p| p.front().as_deref() == Some("tool"));
    let light = "/sys/class/backlight/y2-backlight/bl_power";
    let lit = |p: &Player| fs::read_to_string(p.fixture.path(light)).unwrap() == "0\n";
    assert!(lit(&player), "never dark in between");
    std::thread::sleep(Duration::from_millis(300));
    player.ask("close", None).unwrap();
    player.wait("the home again", |p| p.front().as_deref() == Some("player"));
    assert!(lit(&player));
    let log = fs::read_to_string(player.log_path()).unwrap();
    let curtain: Vec<&str> = log.lines().filter(|l| l.starts_with("curtain")).collect();
    assert_eq!(
        curtain,
        [
            "curtain open",
            "curtain-free",
            "curtain back",
            "curtain-free"
        ]
    );
    player.stop().unwrap();
}

#[test]
fn without_a_picture_to_keep_the_switch_is_dark() {
    let mut player = with_app(json!([]), "time.sleep(60)");
    player.script("/usr/libexec/y2/y2-curtain", "exit 1");
    player.ask("open", Some("tool")).unwrap();
    player.wait("the app", |p| p.front().as_deref() == Some("tool"));
    let light = player
        .fixture
        .path("/sys/class/backlight/y2-backlight/bl_power");
    assert_eq!(fs::read_to_string(light).unwrap(), "4\n");
    player.stop().unwrap();
}

#[test]
fn holding_back_in_an_app_starts_the_home_with_its_apps_open() {
    let (mut player, stop) = Player::new();
    let log = player.log_path();
    player.image_home(&format!(
        "echo \"apps=$Y2_SESSION_APPS\" >> {log}\nwhile :; do sleep 0.02; done"
    ));
    player.install("tool", "app", "time.sleep(60)");
    let mut button = player.button(158); // Back
    player.start(stop);
    player.wait("the home", |p| p.count("apps=") == 1);
    player.ask("open", Some("tool")).unwrap();
    player.wait("the app", |p| p.front().as_deref() == Some("tool"));
    let mut press = vec![0u8; 2 * std::mem::size_of::<libc::c_long>()];
    press.extend([1, 0, 158, 0, 1, 0, 0, 0]);
    std::io::Write::write_all(&mut button, &press).unwrap();
    player.wait("the home with its apps", |p| p.count("apps=tool") == 1);
    player.stop().unwrap();
}

#[test]
fn power_held_asks_a_game_for_its_menu_and_leaves_one_that_hangs() {
    let (mut player, stop) = Player::new();
    player.image_home(&waiting(&player));
    let talk = TALK.replace("os.environ['LOG']", &format!("{:?}", player.log_path()));
    // It answers the first time only.
    let body = "s.recv(100); log.write('menu\\n'); say('{\"op\":\"menu_taken\"}'); time.sleep(60)";
    let folder = player.offer(
        "game",
        "app",
        &format!("#!/usr/bin/env python3\n{talk}{body}\n"),
    );
    let manifest = json!({"schema": 1, "id": "game", "name": "Game", "version": "1", "api": 4,
        "role": "app", "exec": "bin/run", "buttons": "game"});
    player
        .fixture
        .put_json(&format!("{folder}/manifest.json"), &manifest);
    install::install(&player.fixture.root, &folder).unwrap();
    let mut power = player.button(116);
    player.start(stop);
    player.wait("the home", |p| p.count("player") == 1);
    player.ask("open", Some("game")).unwrap();
    player.wait("the game", |p| p.front().as_deref() == Some("game"));
    let mut press = |down: u8| {
        let mut event = vec![0u8; 2 * std::mem::size_of::<libc::c_long>()];
        event.extend([1, 0, 116, 0, down, 0, 0, 0]);
        std::io::Write::write_all(&mut power, &event).unwrap();
    };
    press(1);
    player.wait("its menu", |p| p.count("menu") == 1);
    press(0);
    std::thread::sleep(Duration::from_secs_f64(SCALE * 4.0));
    assert_eq!(player.front().as_deref(), Some("game"), "it answered");
    press(1);
    std::thread::sleep(Duration::from_secs_f64(SCALE * 1.5));
    press(0);
    player.wait("the home again", |p| p.count("player") == 2);
    player.stop().unwrap();
}

#[test]
fn a_home_that_was_given_up_starts_again_once_the_owner_chooses_it_again() {
    let (mut player, stop) = Player::new();
    player.image_home(&waiting(&player));
    // Y2Linux #207: given up, still there, and choosing it did nothing until the next start.
    let good = player.fixture.path("/data/good");
    let body = format!(
        "log.write('shell\\n'); log.flush(); time.sleep(60) if os.path.exists({good:?}) else sys.exit(3)"
    );
    player.install("shell", "home", &body);
    let root = player.fixture.root.clone();
    install::choose_home(&root, "shell").unwrap();
    player.start(stop);
    player.wait("the default home", |p| p.count("player") == 1);
    assert_eq!(player.count("shell"), 3);
    let list = catalog::list(&root);
    assert!(list
        .programs
        .iter()
        .any(|p| p.id == "shell" && p.from.is_none()));
    assert!(list.last_failure.is_some());
    // Another home than the chosen one changes nothing; the chosen one gets all its starts again.
    player.ask("home", Some("other")).unwrap();
    assert_eq!(player.front().as_deref(), Some("player"));
    install::choose_home(&root, "shell").unwrap();
    assert!(catalog::last_failure(&root).is_none());
    player.ask("home", Some("shell")).unwrap();
    player.wait("the default home again", |p| p.count("player") == 2);
    assert_eq!(player.count("shell"), 6);
    fs::write(&good, "").unwrap();
    player.ask("home", Some("shell")).unwrap();
    player.wait("the chosen home", |p| {
        p.count("shell") == 7 && p.front().as_deref() == Some("shell")
    });
    player.stop().unwrap();
}

/// Adds, lists and removes as the SDK does; each answer as one word in the log.
const MUSIC: &str = r#"
import json, struct, threading
def session(**line):
    t = socket.socket(socket.AF_UNIX); t.connect(os.environ['Y2_SESSION_SOCKET'])
    for _ in range(200):
        t.sendall(json.dumps(line).encode() + b'\n')
        text, fds, _, _ = socket.recv_fds(t, 4096, 1)
        answer = json.loads(text)
        if answer.get('reason') != 'busy': break
        time.sleep(0.01)
    return answer, [socket.socket(fileno=f) for f in fds]
def add(path, data, size=None, end=True, op='music_add'):
    answer, came = session(op=op, path=path, **({} if size is None else {'size': size}))
    if not came: return answer['reason']
    try:
        for at in range(0, len(data), 1000):
            part = data[at:at + 1000]
            came[0].sendall(struct.pack('<I', len(part)) + part)
        if not end: return 'left'
        came[0].sendall(bytes(4))
    except OSError: pass
    return json.loads(came[0].makefile().readline()).get('reason', 'added')
def listed(storage, op='music_list'):
    answer, came = session(op=op, path=storage)
    if not came: return answer['reason']
    lines = [json.loads(l) for l in came[0].makefile()]
    assert lines.pop() == {'ok': True}
    return ' '.join(sorted(f"{l['file']}={l['size']}" for l in lines))
def note(*said): log.write(' '.join(map(str, said)) + '\n')
"#;

/// A card this start mounted, protected and in a window, so that nothing has to be remounted here.
fn with_card(player: &Player) {
    let boot = "/proc/sys/kernel/random/boot_id";
    let mounts =
        "51 22 179:97 / /media/sd rw,nosuid,nodev,noexec,noatime - vfat /dev/mmcblk1p1 rw\n";
    player
        .fixture
        .put(boot, "boot-a\n")
        .put("/proc/self/mountinfo", mounts)
        .mkdir("/media/sd")
        .put_json(
            "/run/y2/media-mount.json",
            &json!({"boot_id": "boot-a", "mount_id": 51, "device_id": "179:97",
                    "device": "/dev/mmcblk1p1", "read_only": "protected"}),
        );
}

#[test]
fn an_app_adds_music_to_its_own_folder_alone() {
    let body = format!(
        "{MUSIC}\n\
         note('add', add('sd/A/B/1.flac', b'x' * 2500, 2500), add('internal/2.mp3', b'yy'))\n\
         note('list', listed('sd'), listed('internal'))\n\
         note('again', add('sd/A/B/1.flac', b'new'), listed('sd'))\n\
         note('no', add('sd/../../../data/x.mp3', b'x'), add('sd/x.sh', b'x'), add('usb/x.mp3', b'x'))\n\
         note('short', add('sd/C/3.mp3', b'xx', 3), add('sd/C/4.mp3', b''), listed('sd'))\n\
         note('left', add('sd/C/5.mp3', b'xx', end=False), listed('sd'))\n\
         note('huge', add('sd/6.mp3', b'x', 1 << 60))\n\
         note('remove', session(op='music_remove', path='sd/A/B/1.flac')[0]['ok'], '[' + listed('sd') + ']',\n\
              session(op='music_remove', path='sd/A/B/1.flac')[0]['reason'])\n\
         note('where', *[s['name'] + str(s['free'] < s['total']) for s in session(op='music_storages')[0]['storages']])\n\
         add('sd/left.mp3', b'xx', end=False)\nnote('done')\ntime.sleep(60)"
    );
    let mut player = with_app(json!(["music"]), &body);
    with_card(&player);
    player
        .fixture
        .put("/media/sd/Mine/song.mp3", "mine")
        .mkdir("/media/internal/music")
        // What a power cut left.
        .put("/media/sd/App Music/tool/.incoming", "half");
    player.ask("open", Some("tool")).unwrap();
    player.wait("its work", |p| p.count("done") == 1);
    let said = [
        "add added added",
        "list sd/A/B/1.flac=2500 internal/2.mp3=2",
        "again added sd/A/B/1.flac=3",
        "no bad_name not_music no_such_storage",
        "short not_whole not_whole sd/A/B/1.flac=3",
        "left left sd/A/B/1.flac=3",
        "huge no_space",
        "remove True [] no_such_file",
        "where internalTrue sdTrue",
    ];
    for line in said {
        assert_eq!(player.count(line), 1, "{line}: {:?}", player.log());
    }
    assert_eq!(player.fixture.read("/media/sd/Mine/song.mp3"), "mine");
    let own = "/media/sd/App Music/tool";
    assert!(!player.fixture.exists(&format!("{own}/A")), "empty folders");
    // Ended in the middle of a file: nothing of it stays, and the card's window closes.
    player.ask("close", None).unwrap();
    player.wait("the card to close", |p| {
        let windows = p.fixture.json("/run/y2/sd-write.json");
        windows["holders"] == json!({}) && !p.fixture.exists(&format!("{own}/.incoming"))
    });
    player.stop().unwrap();
}

#[test]
fn videos_have_a_folder_and_a_permission_of_their_own() {
    let body = format!(
        "{MUSIC}\n\
         note('add', add('sd/Home/Film.mp4', b'x' * 2500, 2500, op='video_add'), add('sd/Home/Film.srt', b'1', op='video_add'))\n\
         note('no', add('sd/a.mp3', b'x', op='video_add'), add('sd/a.mp3', b'x'), listed('sd'))\n\
         note('list', listed('sd', op='video_list'))\n\
         note('remove', session(op='video_remove', path='sd/Home/Film.srt')[0]['ok'], listed('sd', op='video_list'))\n\
         note('where', len(session(op='music_storages')[0]['storages']))\n\
         note('battery', *session(op='battery')[0].values())\nnote('done')\ntime.sleep(60)"
    );
    let mut player = with_app(json!(["video"]), &body);
    with_card(&player);
    let battery = json!({"battery": {"percent": 63, "charging": true}});
    player.fixture.put_json("/run/y2/power.json", &battery);
    player.ask("open", Some("tool")).unwrap();
    player.wait("its work", |p| p.count("done") == 1);
    for line in [
        "add added added",
        "no not_video not_allowed not_allowed",
        "list sd/Home/Film.mp4=2500 sd/Home/Film.srt=1",
        "remove True sd/Home/Film.mp4=2500",
        "where 2",
        "battery True 63 True",
    ] {
        assert_eq!(player.count(line), 1, "{line}: {:?}", player.log());
    }
    let own = "/media/sd/App Videos/tool/Home/Film.mp4";
    assert!(player.fixture.exists(own));
    player.stop().unwrap();
}

#[test]
fn a_link_in_its_folder_leads_an_app_nowhere() {
    let body = format!(
        "{MUSIC}\nnote('add', add('internal/out/1.mp3', b'x'))\n\
         note('remove', session(op='music_remove', path='internal/out/song.mp3')[0]['reason'])\n\
         note('list [' + listed('internal') + ']', listed('sd'))\ntime.sleep(60)"
    );
    let mut player = with_app(json!(["music"]), &body);
    player
        .fixture
        .put("/media/internal/music/Mine/song.mp3", "mine")
        .mkdir("/media/internal/music/App Music/tool");
    let at = |name: &str| {
        player
            .fixture
            .path(&format!("/media/internal/music/{name}"))
    };
    std::os::unix::fs::symlink(at("Mine"), at("App Music/tool/out")).unwrap();
    player.ask("open", Some("tool")).unwrap();
    player.wait("its work", |p| {
        p.log().iter().any(|l| l.starts_with("list"))
    });
    let failed = player.count("add storage_failed") + player.count("add name_taken");
    assert_eq!(failed, 1, "{:?}", player.log());
    assert_eq!(
        player.count("list [] no_such_storage"),
        1,
        "{:?}",
        player.log()
    );
    assert_eq!(
        player.fixture.read("/media/internal/music/Mine/song.mp3"),
        "mine"
    );
    assert!(!player.fixture.exists("/media/internal/music/Mine/1.mp3"));
    player.stop().unwrap();
}

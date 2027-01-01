//! The automatic triggers (tests/test_error_reports.py: Report, Triggers): each fires once per new
//! event, an earlier release's or an already reported crash stays quiet, and one check makes one report.
// SPDX-License-Identifier: GPL-2.0-only
use super::*;
use crate::commands::reports::{loads_bytes, Value, ValueExt};
use crate::commands::reports::{state, test_player as player};
use crate::testing::{ok, Fixture};
use serde_json::json;
use std::time::{Duration, UNIX_EPOCH};

/// The player's tools as the Python tests' `runner` answers them, dmesg with `dmesg` if given.
fn answers(dmesg: Option<&str>) -> Vec<(Vec<String>, command::Outcome)> {
    player::answers()
        .into_iter()
        .map(|(argv, output)| match (argv[0], dmesg) {
            ("dmesg", Some(text)) => ok(&argv, text),
            _ => ok(&argv, &output),
        })
        .collect()
}

/// This root with the player's tools answering (dmesg with `dmesg` if given).
fn answering(root: &Root, dmesg: Option<&str>) -> Root {
    root.clone().with_answers(answers(dmesg))
}

fn fired_with(root: &Root, dmesg: Option<&str>) -> Vec<(String, String)> {
    check(&answering(root, dmesg)).unwrap()
}

fn fired(root: &Root) -> Vec<(String, String)> {
    fired_with(root, None)
}

fn triggers(root: &Root) -> Vec<String> {
    fired(root).into_iter().map(|(t, _)| t).collect()
}

fn pairs(list: &[(&str, &str)]) -> Vec<(String, String)> {
    list.iter()
        .map(|(t, d)| (t.to_string(), d.to_string()))
        .collect()
}

fn run(root: &Root) -> Value {
    serde_json::json!(run_checks(&answering(root, None)).unwrap())
}

fn enable(root: &Root) {
    state::set_enabled(&answering(root, None), true).unwrap();
}

/// `os.utime(path, (when, when))`.
fn touch(path: &std::path::Path, when: u64) {
    std::fs::File::options()
        .write(true)
        .open(path)
        .unwrap()
        .set_modified(UNIX_EPOCH + Duration::from_secs(when))
        .unwrap();
}

fn setup() -> Fixture {
    let fixture = Fixture::new();
    player::player(fixture.base());
    fixture
}

#[test]
fn triggers_fire_once_each() {
    let fixture = setup();
    let root = &fixture.root;
    let mut first = fired(root);
    first.sort();
    assert_eq!(
        first,
        pairs(&[("kernel_crash", "previous boot"), ("reborn_crash", "panic")])
    );
    assert!(fired(root).is_empty());
    fixture.put_json(
        "/data/system/platform/previous-boot-evidence.json",
        &json!({"previous_orderly_shutdown": false, "previous_boot_id": "boot-0",
            "reset_cause": null, "previous_last_stage": "ui",
            "loader": {"boot_reason": 4, "reset": "warm"},
            "pmic": {"long_press_reset_reason": "no_long_press_record"}}),
    );
    fixture.put_json(
        "/data/updates/state.json",
        &json!({"state": "RolledBack", "sequence": 6901}),
    );
    fixture.put("/proc/sys/kernel/tainted", "512\n");
    fixture.put("/sys/power/suspend_stats/fail", "2\n");
    fixture.put("/sys/fs/ext4/mmcblk0p8/errors_count", "1\n");
    fixture.put(
        "/sys/devices/platform/18070000.connectivity/status",
        "activated=1 powered=1 chip=6582 error=-110 transport_errors=0\n",
    );
    let found = fired(root);
    let mut names: Vec<&str> = found.iter().map(|(t, _)| t.as_str()).collect();
    names.sort();
    // the panic was reported above
    assert_eq!(
        names,
        [
            "kernel_warning",
            "radio_failure",
            "sleep_failure",
            "storage_error",
            "unclean_restart",
            "update_failure"
        ]
    );
    let detail = |name: &str| found.iter().find(|(t, _)| t == name).unwrap().1.clone();
    assert!(detail("unclean_restart").contains("loader warm(4)"));
    assert!(detail("unclean_restart").ends_with("pmic no_long_press_record"));
    assert_eq!(detail("radio_failure"), "connectivity error=-110");
    assert!(fired(root).is_empty());
    // A sleep a wake event cancelled (-EBUSY while suspending devices) is routine.
    fixture.put("/sys/power/suspend_stats/fail", "5\n");
    fixture.put("/sys/power/suspend_stats/last_failed_errno", "-16\n");
    fixture.put("/sys/power/suspend_stats/last_failed_step", "suspend\n");
    assert!(fired(root).is_empty());
    fixture.put("/sys/power/suspend_stats/failed_resume", "1\n");
    assert_eq!(triggers(root), ["sleep_failure"]);
    // Wi-Fi joining a network, or a wrong password / an absent network, is no radio failure.
    for error in [
        json!(null),
        json!("wrong_credentials"),
        json!("ap_unavailable"),
    ] {
        fixture.put_json(
            "/run/y2/wifi-failure.json",
            &json!({"error": error, "failures": 1}),
        );
        assert!(fired(root).is_empty());
    }
    assert_eq!(run(root), Value::Array(Vec::new())); // not enabled: nothing queued
}

#[test]
fn a_kept_panic_record_is_not_sent_again() {
    // F50: 8e9181e5 re-sent fcdf3a25's 10-25 panic: the dmesg record stays in pstore while the
    // console and pmsg records change every start.
    let fixture = setup();
    let root = &fixture.root;
    fixture.remove("/sys/fs/pstore/console-ramoops-0");
    let dump = |name: &str, uptime: f64, when: u64| {
        let path = format!("/sys/fs/pstore/{name}");
        fixture.put(
            &path,
            &format!(
                "<0>[  {}] reboot: Power down\n<0>[  {uptime}] Kernel panic - not syncing: Attempted to kill init!\n",
                uptime - 2.0
            ),
        );
        touch(&fixture.path(&path), when);
    };
    dump("dmesg-ramoops-0", 769.016180, 1_761_390_000);
    fixture.put(
        "/sys/fs/pstore/console-ramoops-0",
        "[  769.016180] Kernel panic - not syncing\n",
    );
    assert!(fired(root).contains(&("kernel_crash".into(), "previous boot".into())));
    for start in 0..3 {
        fixture.put(
            "/sys/fs/pstore/console-ramoops-0",
            &format!("[    5.{start}] boot {start}\n"),
        );
        fixture.put(
            "/sys/fs/pstore/pmsg-ramoops-0",
            &format!("{start}.00 shutdown execute poweroff user\n"),
        );
        assert!(triggers(root).is_empty());
    }
    // A cold start flipped a digit of the kernel timestamp: the record time still names it.
    fixture.put(
        "/sys/fs/pstore/dmesg-ramoops-0",
        "<0>[  769.0161$0] Kernel panic - not syncing\n",
    );
    touch(
        &fixture.path("/sys/fs/pstore/dmesg-ramoops-0"),
        1_761_390_000,
    );
    assert!(triggers(root).is_empty());
    // A new panic in another record is news, even beside the kept one.
    dump("dmesg-ramoops-1", 310.695269, 1_761_480_000);
    assert_eq!(triggers(root), ["kernel_crash"]);
    assert!(triggers(root).is_empty());
    // Updated from a release that keyed on the hash of all records: a crash it saw is not resent.
    let mut value = serde_json::json!(state::state(root));
    let seen = value.get_mut("seen").unwrap();
    seen.take_field("pstore_crash");
    seen.set("pstore", Value::from("old-hash"));
    state::save(root, &value).unwrap();
    assert!(triggers(root).is_empty());
    dump("dmesg-ramoops-2", 12.5, 1_761_490_000);
    assert_eq!(triggers(root), ["kernel_crash"]);
}

fn reports(result: &Value) -> Vec<Value> {
    match result {
        Value::Array(items) => items.clone(),
        other => panic!("{other:?}"),
    }
}

#[test]
fn opting_in_reports_only_what_happens_afterwards() {
    let fixture = setup();
    let root = &fixture.root;
    enable(root); // old pstore and panic records exist
    assert_eq!(run(root), Value::Array(Vec::new()));
    fixture.put("/data/reborn/logs/panic-last.json", r#"{"message": "new"}"#);
    touch(
        &fixture.path("/data/reborn/logs/panic-last.json"),
        2_000_000_000,
    );
    let result: Vec<(Value, Value)> = reports(&run(root))
        .iter()
        .map(|r| {
            (
                r.get("trigger").cloned().unwrap(),
                r.get("queued").cloned().unwrap(),
            )
        })
        .collect();
    assert_eq!(result, [(Value::from("reborn_crash"), Value::Bool(true))]);
}

#[test]
fn one_check_sends_one_report_for_all_its_triggers() {
    // a8125bf1 (8.10): unclean restart, Reborn crash and rolled-back update within seconds went out
    // as three near copies against the daily limit.
    let fixture = setup();
    let root = &fixture.root;
    enable(root);
    fixture.put_json(
        "/data/system/platform/previous-boot-evidence.json",
        &json!({"previous_orderly_shutdown": false, "previous_boot_id": "boot-0",
            "reset_cause": "None", "previous_last_stage": "application_ready"}),
    );
    fixture.put_json(
        "/data/reborn/logs/panic-last.json",
        &json!({"version": "8.10", "location": "playlists.rs:223", "message": "not a char boundary"}),
    );
    fixture.put_json(
        "/data/updates/state.json",
        &json!({"state": "RolledBack", "sequence": 7500}),
    );
    let result = reports(&run(root));
    assert_eq!(result.len(), 1);
    assert_eq!(result[0].get("queued"), Some(&Value::Bool(true)));
    let expected = Value::Array(
        ["unclean_restart", "reborn_crash", "update_failure"]
            .iter()
            .map(|t| Value::from(*t))
            .collect(),
    );
    assert_eq!(result[0].get("triggers"), Some(&expected));
    let queued = state::queued(root);
    assert_eq!(queued.len(), 1);
    let members = player::members(&std::fs::read(&queued[0]).unwrap());
    let index = loads_bytes(&members["report.json"]).unwrap();
    assert_eq!(
        (index.get("trigger"), index.get("triggers")),
        (Some(&Value::from("unclean_restart")), Some(&expected))
    );
    assert!(index
        .get("detail")
        .and_then(Value::as_str)
        .unwrap()
        .contains("reborn_crash: panic"));
    assert_eq!(run(root), Value::Array(Vec::new()));
}

#[test]
fn a_crash_loop_reports_its_panic_once() {
    let fixture = setup();
    let root = &fixture.root;
    enable(root);
    let panic = "/data/reborn/logs/panic-last.json";
    let record = |extra: serde_json::Value| {
        let mut value = json!({"version": "8.11", "location": "playlists.rs:223",
            "message": "not a char boundary"});
        for (k, v) in extra.as_object().unwrap() {
            value[k] = v.clone();
        }
        value
    };
    let mut found = Vec::new();
    for second in 0..5u64 {
        // rewritten at every restart
        fixture.put_json(panic, &record(json!({"session": second.to_string()})));
        touch(&fixture.path(panic), 2_000_000_000 + second);
        found.extend(triggers(root));
    }
    assert_eq!(found, ["reborn_crash"]);
    fixture.put_json(panic, &record(json!({"location": "other.rs:1"})));
    assert_eq!(fired(root), pairs(&[("reborn_crash", "panic")]));
    // A worker panic Reborn caught (one file skipped, still running) is reported, named apart.
    fixture.put_json(
        panic,
        &record(json!({"location": "worker.rs:9", "isolated": true})),
    );
    assert_eq!(fired(root), pairs(&[("reborn_crash", "isolated panic")]));
    fixture.put_json(
        panic,
        &record(json!({"location": "worker.rs:9", "isolated": true, "session": "next"})),
    );
    assert!(fired(root).is_empty());
}

#[test]
fn an_earlier_release_panic_is_not_reported_again_after_an_update() {
    // 19a41489, d48362a7: a player updated past 8.12 resent its old 8.10 #49 panic once on the new
    // release. Still recorded, still in a report's files.
    let fixture = setup();
    let root = &fixture.root;
    enable(root);
    // The image carries the version in versions.json (no release.json on a player).
    fixture.put_json(
        "/etc/y2linux/versions.json",
        &json!({"reborn_version": "1.0.0-beta.8.17"}),
    );
    let old = json!({"version": "1.0.0-beta.8.10-product-ui-v3", "location": "playlists.rs:223",
        "message": "not a char boundary"});
    fixture.put_json("/data/reborn/logs/panic-last.json", &old);
    assert!(fired(root).is_empty());
    assert!(fired(root).is_empty());
    // The running release's own panic (Reborn adds its build suffix) is reported.
    let mut own = old.clone();
    own["version"] = json!("1.0.0-beta.8.17-product-ui-v3");
    fixture.put_json("/data/reborn/logs/panic-last.json", &own);
    assert_eq!(fired(root), pairs(&[("reborn_crash", "panic")]));
}

#[test]
fn a_boot_time_dsi_lag_counts_only_when_no_frame_reached_the_screen() {
    let fixture = setup();
    let root = &fixture.root;
    let lag = "[    1.011318] mtk-dsi 1400c000.dsi: modeset: DSI register reads still lag after 3 power cycles\n";
    fixture.put_json(
        "/run/y2/application-ready.json",
        &json!({"boot_id": "boot-1", "first_frame": true}),
    );
    let found: Vec<String> = fired_with(root, Some(lag))
        .into_iter()
        .map(|(t, _)| t)
        .collect();
    assert!(!found.contains(&"display_failure".to_owned())); // the panel lit: worked around
    assert!(fired_with(root, Some(lag)).is_empty());
    fixture.put_json(
        "/run/y2/application-ready.json",
        &json!({"boot_id": "boot-0", "first_frame": true}),
    );
    let found: Vec<String> = fired_with(root, Some(lag))
        .into_iter()
        .map(|(t, _)| t)
        .collect();
    assert_eq!(found, ["display_failure"]); // no frame this boot
    fixture.put("/proc/sys/kernel/random/boot_id", "boot-2\n");
    fixture.put_json(
        "/run/y2/application-ready.json",
        &json!({"boot_id": "boot-2", "first_frame": true}),
    );
    let dmesg = format!("{lag}[  900.0] [drm] flip_done timed out\n");
    assert_eq!(
        fired_with(root, Some(&dmesg)),
        pairs(&[("display_failure", "flip_done timed out")])
    );
}

#[test]
fn storage_errors_are_the_internal_emmcs_not_a_pulled_card() {
    for line in [
        "I/O error, dev mmcblk0, sector 4096 op 0x0:(READ)",
        "EXT4-fs error (device mmcblk0p8): x",
        "EXT4-fs (mmcblk0p8): Remounting filesystem read-only",
    ] {
        assert!(storage().is_match(line), "{line}");
    }
    for line in [
        "I/O error, dev mmcblk1, sector 0 op 0x0:(READ)",
        "mmc1: card 59b4 removed",
        "FAT-fs (mmcblk1p1): Filesystem has been set read-only",
    ] {
        assert!(!storage().is_match(line), "{line}");
    }
}

#[test]
fn a_sleep_run_at_a_bad_drain_reports_once_per_release() {
    let fixture = setup();
    let root = &fixture.root;
    let _ = fired(root);
    let record = |boot: &str, ma: f64, hours: f64| {
        json!({"schema": 1, "boot_id": boot, "sleep_runs": [
            {"since": 0.0, "asleep_seconds": hours * 3600.0 - 40.0, "awake_seconds": 40.0,
             "gauge_mah": ma * hours, "ma": ma, "measured_seconds": hours * 3600.0 - 1800.0,
             "open": true}]})
    };
    // A good night, a short bad one and another boot's bad night stay quiet.
    for (boot, ma, hours) in [
        ("boot-1", 3.0, 8.0),
        ("boot-1", 14.0, 8.0),
        ("boot-1", 30.0, 3.4),
        ("boot-0", 30.0, 8.0),
    ] {
        fixture.put_json(
            "/data/system/platform/energy.json",
            &record(boot, ma, hours),
        );
        assert!(fired(root).is_empty());
    }
    fixture.put_json(
        "/data/system/platform/energy.json",
        &record("boot-1", 27.5, 6.0),
    );
    assert_eq!(
        fired(root),
        pairs(&[(
            "sleep_failure",
            "sleep drain 27.5 mA over 5.5 h (40 s awake)"
        )])
    );
    assert!(fired(root).is_empty());
}

#[test]
fn a_failed_required_part_reports_although_the_health_command_exits_2() {
    // Until 10.4.1 the answer was dropped with the failing exit status: at least 27 reports carried a
    // failed required part, none was sent for it.
    let fixture = setup();
    let root = &fixture.root;
    let _ = fired(root);
    let answer = json!({"subsystems": {
        "audio": {"state": "failed", "required": true},
        "lastfm": {"state": "failed", "required": false}}});
    let mut answers = answers(None);
    for (argv, outcome) in &mut answers {
        if argv.starts_with(&["rebornctl".into(), "health".into()]) {
            *outcome = command::Outcome {
                ok: false,
                reason: Some("command_failed".into()),
                output: Some(answer.to_string()),
            };
        }
    }
    let failing = root.clone().with_answers(answers);
    assert_eq!(
        check(&failing).unwrap(),
        pairs(&[("reborn_failure", "audio")])
    );
    assert!(check(&failing).unwrap().is_empty());
}

#[test]
fn a_trigger_at_the_daily_limit_waits_for_its_report() {
    let fixture = setup();
    let root = &fixture.root;
    enable(root);
    let today = super::super::clock::date(super::super::clock::Instant::now(root));
    let mut value = state::state(root);
    value.daily.insert(today, 5);
    value.save(root).unwrap();
    fixture.put_json(
        "/data/updates/state.json",
        &json!({"state": "RolledBack", "sequence": 7500}),
    );
    let refused = reports(&run(root));
    assert_eq!(refused[0].get("reason"), Some(&Value::from("daily_limit")));
    assert_eq!(state::state(root).waiting.len(), 1);
    // The next day, on another boot, the journal unchanged: seen, and still reported.
    let mut value = state::state(root);
    value.daily.clear();
    value.save(root).unwrap();
    fixture.put("/proc/sys/kernel/random/boot_id", "boot-2\n");
    let sent = reports(&run(root));
    assert_eq!(sent[0].get("queued"), Some(&Value::Bool(true)));
    assert_eq!(sent[0].get("trigger"), Some(&Value::from("update_failure")));
    assert!(state::state(root).waiting.is_empty());
    let queued = state::queued(root);
    let members = player::members(&std::fs::read(&queued[0]).unwrap());
    let index = loads_bytes(&members["report.json"]).unwrap();
    assert_eq!(
        index.get("detail"),
        Some(&Value::from("RolledBack (earlier boot)"))
    );
    assert_eq!(run(root), Value::Array(Vec::new()));
}

#[test]
fn a_report_waits_until_the_music_stops() {
    // F100: building one broke the sound, on the player's own output and over Bluetooth.
    let wired = "/proc/asound/card0/pcm0p/sub0/status";
    let radiod = "/run/y2/radiod-state.json";
    let bluetooth = |running: bool| {
        json!({"schema": "org.y2linux.radiod/v1", "sequence": 1,
               "bluetooth": {"service": "ready", "wanted": true, "available": true, "powered": true,
                             "discovering": false, "bluealsa": true, "preference": "AAC",
                             "scan": {"state": "idle"}, "devices": [],
                             "pcms": [{"object": "/o", "device": "/d", "transport": "A2DP-source",
                                       "mode": "sink", "generation": 1, "running": running}]},
               "wifi": {"wanted": false, "on": false, "held": false}})
    };
    for over_bluetooth in [false, true] {
        let fixture = setup();
        let root = &fixture.root;
        enable(root);
        let sound = |on: bool| {
            if over_bluetooth {
                fixture.put_json(radiod, &bluetooth(on));
            } else {
                let text = if on {
                    "state: RUNNING\nowner_pid   : 9\n"
                } else {
                    "closed\n"
                };
                fixture.put(wired, text);
            }
        };
        sound(true);
        fixture.put_json(
            "/data/updates/state.json",
            &json!({"state": "RolledBack", "sequence": 7500}),
        );
        for _ in 0..2 {
            let _ = run(root);
            assert!(state::queued(root).is_empty(), "{over_bluetooth}");
            assert!(!state::state(root).waiting.is_empty());
        }
        sound(false);
        assert_eq!(
            reports(&run(root))[0].get("queued"),
            Some(&Value::Bool(true))
        );
        assert!(state::state(root).waiting.is_empty());
    }
}

#[test]
fn what_is_lost_is_counted_and_reported() {
    let fixture = setup();
    let root = &fixture.root;
    enable(root);
    let mut value = state::state(root);
    let waiting = |n: usize| Waiting {
        trigger: "update_failure".into(),
        detail: n.to_string(),
        ..Waiting::default()
    };
    value.wait((0..18).map(waiting).collect());
    assert_eq!((value.waiting.len(), value.lost["waiting"]), (16, 2));
    assert_eq!(value.waiting[0].detail, "2"); // the oldest go first
    value.save(root).unwrap();
    assert_eq!(reports(&run(root)).len(), 1);
    let queued = state::queued(root);
    let members = player::members(&std::fs::read(&queued[0]).unwrap());
    let index = loads_bytes(&members["report.json"]).unwrap();
    assert_eq!(
        index.get("lost").and_then(|l| l.get("waiting")),
        Some(&Value::from(2))
    );
    // Opting out forgets what waited.
    let mut value = state::state(root);
    value.wait(vec![waiting(1)]);
    value.save(root).unwrap();
    state::set_enabled(&answering(root, None), false).unwrap();
    assert!(state::state(root).waiting.is_empty());
}

#[test]
fn a_kernel_taint_leads_a_report_only_alone() {
    let fixture = setup();
    let root = &fixture.root;
    enable(root);
    fixture.put("/proc/sys/kernel/tainted", "512\n");
    let timeout = "[  900.0] [drm] flip_done timed out\n";
    let result = run_checks(&answering(root, Some(timeout))).unwrap();
    assert_eq!(result[0].trigger.as_deref(), Some("display_failure"));
    assert_eq!(
        result[0].triggers.as_deref(),
        Some(&["display_failure".to_owned(), "kernel_warning".to_owned()][..])
    );
}

/// One journal line.
fn row(value: serde_json::Value) -> String {
    value.to_string() + "\n"
}

#[test]
fn a_program_that_ends_badly_reports_once_for_each_way() {
    let fixture = setup();
    let root = &fixture.root;
    let _ = fired(root);
    let exits = "/data/system/platform/program-exits.jsonl";
    let ended = |status: i32| {
        row(
            json!({"event": "program", "boot_id": "boot-1", "program": "reborn",
            "reason": "signalled", "status": status}),
        )
    };
    fixture.put(exits, &ended(11));
    assert_eq!(
        fired(root),
        pairs(&[("program_failure", "reborn signalled 11")])
    );
    fixture.put(exits, &(ended(11) + &ended(11)));
    assert!(fired(root).is_empty());
    fixture.put(exits, &(ended(11) + "half a li\n" + &ended(6)));
    fixture.put(
        "/data/logs/session/service-power-exits.jsonl",
        &row(json!({"service": "power", "status": 1, "attempt": 1, "boot_id": "boot-0"})),
    );
    assert_eq!(
        fired(root),
        pairs(&[(
            "program_failure",
            "reborn signalled 6, service power exited 1 (previous start)"
        )])
    );
}

#[test]
fn a_start_that_ended_in_the_rescue_reports_its_code() {
    let fixture = setup();
    let root = &fixture.root;
    let _ = fired(root);
    fixture.put(
        "/sys/fs/pstore/pmsg-ramoops-0",
        "1.2 stage rescue_s1\nrescue s1 missing/invalid internal Y2DATA\n",
    );
    assert_eq!(
        fired(root),
        pairs(&[("start_failure", "s1 missing/invalid internal Y2DATA")])
    );
    assert!(fired(root).is_empty());
}

#[test]
fn every_state_of_an_update_is_kept_once() {
    let fixture = setup();
    let root = &fixture.root;
    fixture.put("/data/.y2data-schema", "1\n");
    fixture.put("/run/y2-data-device", "/dev/mmcblk0p7\n");
    let mount = "30 22 179:7 / /data rw - ext4 /dev/mmcblk0p7 rw\n";
    fixture.put("/proc/self/mountinfo", mount);
    let step = |state: &str, sequence: i64| {
        let step = json!({"schema": 2, "state": state, "sequence": sequence, "failure": "",
            "release_version": "1.0.0-beta.10.3"});
        fixture.put_json("/data/updates/state.json", &step);
        update_history(root).unwrap();
        update_history(root).unwrap();
    };
    step("Acknowledged", 26400);
    step("RolledBack", 26500);
    step("Acknowledged", 26600);
    let rows = fixture.read(journal::UPDATES);
    assert_eq!(rows.lines().count(), 3, "{rows}");
    assert!(rows.contains("RolledBack") && rows.contains("26500"));
}

#[test]
fn faults_that_come_back_report_once_in_a_release() {
    let fixture = setup();
    let root = &fixture.root;
    let _ = fired(root);
    let incident = |boot: &str| {
        json!({"schema": 1, "boot_id": boot, "kind": "audio_dropout", "count": 3,
            "detail": "3 in 60 s on bluetooth", "evidence": {"codec": "LDAC"}})
    };
    let name = "/data/logs/session/incident-last.json";
    fixture.put_json(name, &incident("boot-0"));
    assert!(fired(root).is_empty()); // an earlier start's
    fixture.put_json(name, &incident("boot-1"));
    let first = pairs(&[("audio_dropout", "3 in 60 s on bluetooth")]);
    assert_eq!(fired(root), first);
    fixture.put("/proc/sys/kernel/random/boot_id", "boot-2\n");
    fixture.put_json(name, &incident("boot-2"));
    assert!(fired(root).is_empty());
    // The next release says whether it is fixed.
    fixture.put_json(
        "/etc/y2linux/release.json",
        &json!({"reborn_version": "99.0"}),
    );
    assert_eq!(fired(root), first);
}

#[test]
fn a_headset_that_keeps_dropping_out_reports_and_a_walk_out_of_range_does_not() {
    let fixture = setup();
    let root = &fixture.root;
    let _ = fired(root);
    let lost = |at: f64, reason: &str| {
        row(json!({"event": "peer_disconnected", "monotonic_s": at,
            "bluez_reason": format!("org.bluez.Reason.{reason}")}))
    };
    let journal = "/data/system/platform/bluetooth-journal.jsonl";
    let start = root.clock().monotonic() - 10.0;
    let earlier: String = (0..6)
        .map(|i| lost(start + f64::from(i), "Timeout"))
        .collect();
    let ours: String = (0..3).map(|i| lost(f64::from(i), "Timeout")).collect();
    let by_hand: String = (3..9).map(|i| lost(f64::from(i), "Remote")).collect();
    // Six in the start before, three in this one, and the headset switched off six times.
    fixture.put(journal, &(earlier.clone() + &ours + &by_hand));
    assert!(fired(root).is_empty());
    fixture.put(
        journal,
        &(earlier + &ours + &by_hand + &lost(9.5, "Timeout")),
    );
    assert_eq!(
        fired(root),
        pairs(&[("bluetooth_failure", "link lost 4 times in this start")])
    );
    assert!(fired(root).is_empty());
}

#[test]
fn wifi_that_does_not_come_back_reports_only_when_its_network_is_there() {
    let fixture = setup();
    let root = &fixture.root;
    let _ = fired(root);
    let journal = "/data/system/platform/wifi-journal.jsonl";
    let away = row(
        json!({"event": "wifi_restart", "boot_id": "boot-1", "scan_entries": 0,
        "events": {"counts": {"SCAN-RESULTS": 9}}}),
    );
    let near = row(json!({"event": "wifi_reselect", "boot_id": "boot-1", "in_range": 1}));
    let refused = row(json!({"event": "wifi_restart", "boot_id": "boot-1",
        "events": {"counts": {"ASSOC-REJECT": 6}}}));
    let back = row(json!({"event": "wifi_recovered", "boot_id": "boot-1"}));
    fixture.put(journal, &away.repeat(9));
    assert!(fired(root).is_empty());
    fixture.put(journal, &(near.repeat(3) + &back + &near));
    assert!(fired(root).is_empty());
    fixture.put(journal, &(back + &near + &refused + &near));
    assert_eq!(
        fired(root),
        pairs(&[("wifi_failure", "3 repairs without a connection")])
    );
}

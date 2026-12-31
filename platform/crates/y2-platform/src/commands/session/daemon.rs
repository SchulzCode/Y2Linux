//! `y2-platform session-daemon`: keeps one program in front. It starts the home, changes to an app
//! and back when asked, gives a home that fails up for the default one, and shows the failure screen
//! when that one fails too. While a program that owns Power itself runs, nothing here wakes the CPU.
// SPDX-License-Identifier: GPL-2.0-only
use super::{
    catalog::{self, Entry, LAST_FAILURE},
    curtain::Curtain,
    failed::{self, Failed},
    front, input,
    running::{self, End, Running},
    server::Server,
};
use crate::{
    commands::{
        journal,
        power::{client, coordinator::Intent, quiet_exit},
        service::update,
    },
    reply::{atomic_json, private_directory, At, Failure, Outcome},
};
use serde::Serialize;
use std::{
    io::Write,
    os::{
        fd::{AsFd, AsRawFd, BorrowedFd, OwnedFd},
        unix::process::ExitStatusExt,
    },
    process::ExitStatus,
    time::Duration,
};
use y2p_contract::programs::LastFailure;
use y2p_core::{
    front::ProcessIdentity,
    json::{Object, ObjectExt},
    sys, Root,
};

/// Starts in a row, each ended within [`SHORT`], before a home is given up.
const DEFAULT_HOME_STARTS: u32 = 5;
const CHOSEN_HOME_STARTS: u32 = 3;
const SHORT: f64 = 60.0;
/// How the last program ended, read by `status system` and error reports.
const RECORD: &str = "/data/logs/session/supervisor-last.json";

pub struct Session {
    pub(super) root: Root,
    pub(super) server: Server,
    pub(super) identity: ProcessIdentity,
    /// Readable once the daemon is to stop.
    stop: OwnedFd,
    /// The default home runs whatever is chosen, until the next start.
    default_only: bool,
    /// The picture between two programs, while the next one starts.
    pub(super) curtain: Option<Curtain>,
    /// The app the owner left with Back held: the home starts with its apps open.
    pub(super) left: Option<String>,
    /// Test clocks run faster.
    scale: f64,
}

/// What ended a wait.
pub(super) struct Woken {
    pub stop: bool,
}

/// One line about how a program ended (`supervisor-last.json`).
#[derive(Serialize)]
pub(super) struct Record<'a> {
    pub event: &'a str,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub program: Option<&'a str>,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub status: Option<i32>,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub attempts: Option<u32>,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub action: Option<&'a str>,
}

/// One bad end of a program (journal.rs `EXITS`).
#[derive(Serialize)]
struct Ended<'a> {
    program: &'a str,
    /// `exited`, `signalled`, `not_started`, `no_first_frame` or `no_space`.
    reason: &'a str,
    /// The exit status or the signal.
    status: Option<i32>,
    ran_s: f64,
    /// Whether it was the memory: what was left, and the kernel's OOM kills since the start.
    memory_available_kb: Option<i64>,
    oom_kills: Option<i64>,
}

/// What follows a home that ended.
enum After {
    Again,
    GiveUp,
    Finished,
}

impl Session {
    pub(super) fn new(root: &Root, stop: OwnedFd, scale: f64) -> Result<Self, Failure> {
        let runtime = root.path("/run/y2");
        private_directory(&runtime)?;
        let logs = root.path("/data/logs/session");
        std::fs::create_dir_all(&logs).at(&logs)?;
        let mut session = Self {
            root: root.clone(),
            server: Server::listen(root)?,
            identity: ProcessIdentity {
                pid: 0,
                start_ticks: 0,
            },
            stop,
            default_only: false,
            curtain: None,
            left: None,
            scale,
        };
        session.identity = session.identity_of(std::process::id().into())?;
        // A session that was killed left its record, and perhaps its program with the display.
        if let Some(left) = y2p_core::front::program(root) {
            let _ = sys::kill(left.pid as libc::pid_t, libc::SIGKILL);
            std::thread::sleep(Duration::from_millis(500));
        }
        front::withdraw(root)?;
        session.note("hardware", super::hardware::publish(root));
        Ok(session)
    }

    pub(super) fn now(&self) -> f64 {
        self.root.clock().monotonic()
    }

    pub(super) fn scaled(&self, seconds: f64) -> f64 {
        seconds * self.scale
    }

    /// The policy's clock: seconds as on the player.
    pub(super) fn unscaled(&self, now: f64) -> f64 {
        now / self.scale
    }

    /// A process of this machine (never a fixture's /proc: the session starts real ones).
    pub(super) fn identity_of(&self, pid: i64) -> Result<ProcessIdentity, Failure> {
        y2p_core::front::live(&Root::new("/"), pid)
            .ok_or_else(|| Failure::value("process_identity_unavailable"))
    }

    /// A failure the session outlives, for its log.
    pub(super) fn note(&self, what: &str, result: Result<(), Failure>) {
        if let Err(error) = result {
            let _ = writeln!(std::io::stderr(), "session: {what}: {}", error.message());
        }
    }

    pub(super) fn record(&self, record: &Record) {
        let written = atomic_json(&self.root.path(RECORD), record, false);
        self.note(RECORD, written);
    }

    /// Wait for the socket, one of `others`, the end of the daemon or `deadline`.
    pub(super) fn wait<'f>(
        &self,
        deadline: Option<f64>,
        others: impl Iterator<Item = BorrowedFd<'f>>,
    ) -> Result<Woken, Failure> {
        let entry = |fd: BorrowedFd| libc::pollfd {
            fd: fd.as_raw_fd(),
            events: libc::POLLIN,
            revents: 0,
        };
        let mut fds = vec![entry(self.stop.as_fd())];
        fds.extend(self.server.fds().map(entry));
        fds.extend(others.map(entry));
        // No deadline: an hour is as good as none and costs nothing.
        let left = deadline.map_or(3600.0, |at| (at - self.now()).clamp(0.0, 3600.0));
        let left = Duration::from_secs_f64(left);
        match sys::poll(&mut fds, left, sys::Rounding::Up) {
            Ok(_) => {}
            Err(e) if e.kind() == std::io::ErrorKind::Interrupted => {}
            Err(e) => return Err(e.into()),
        }
        Ok(Woken {
            stop: fds.first().is_some_and(|f| f.revents != 0),
        })
    }

    /// Wait `seconds`; whether the daemon is to stop.
    pub(super) fn pause(&self, seconds: f64) -> Result<bool, Failure> {
        let until = self.now() + self.scaled(seconds);
        while self.now() < until {
            // The socket's clients wait: they would end this wait at once.
            let mut stop = [libc::pollfd {
                fd: self.stop.as_raw_fd(),
                events: libc::POLLIN,
                revents: 0,
            }];
            let left = Duration::from_secs_f64((until - self.now()).max(0.0));
            match sys::poll(&mut stop, left, sys::Rounding::Up) {
                Ok(0) => {}
                Ok(_) => return Ok(true),
                Err(e) if e.kind() == std::io::ErrorKind::Interrupted => {}
                Err(e) => return Err(e.into()),
            }
        }
        Ok(false)
    }

    pub(super) fn shutting_down(&self) -> bool {
        std::fs::metadata(self.root.path("/run/y2/shutdown.json")).is_ok_and(|m| m.len() > 0)
    }

    /// The home to start now.
    pub(super) fn home(&self) -> Option<Entry> {
        let entries = catalog::runnable(&self.root);
        let default_only = self.default_only || update::journal_state(&self.root).installing();
        let home = if default_only {
            catalog::default_home(&entries)
        } else {
            catalog::chosen_home(&self.root, &entries)
        };
        home.cloned()
    }

    /// The owner chose a home by hand: it gets its starts again, also after it was given up or Back
    /// was held at the start.
    pub(super) fn chosen(&mut self, id: &str) {
        if catalog::chosen_home(&self.root, &catalog::runnable(&self.root))
            .is_some_and(|home| home.id() == id)
        {
            self.default_only = false;
        }
    }

    fn is_default(&self, entry: &Entry) -> bool {
        let entries = catalog::runnable(&self.root);
        catalog::default_home(&entries).is_some_and(|d| d.id() == entry.id())
    }

    /// One start of `entry` until it ends.
    fn once(&mut self, entry: &Entry) -> Result<(End, f64), Failure> {
        let mut running = match Running::start(self, entry) {
            Ok(running) => running,
            Err(error) => {
                self.ended(entry, "not_started", None, 0.0);
                self.note(entry.id(), Err(error));
                return Ok((End::Exited(ExitStatus::from_raw(127 << 8)), 0.0));
            }
        };
        let end = running.run();
        let seconds = running.seconds();
        let mut bad = None;
        match end {
            Ok(end) => {
                match &end {
                    End::Exited(status) if !status.success() => {
                        let (reason, code) = running::describe(*status);
                        bad = Some((reason, code));
                    }
                    End::NoFirstFrame => bad = Some(("no_first_frame", None)),
                    End::NoSpace => bad = Some(("no_space", None)),
                    _ => {}
                }
                running.stop(&end);
                if let Some((reason, code)) = bad {
                    self.ended(entry, reason, code, seconds);
                }
                Ok((end, seconds))
            }
            Err(error) => {
                running.stop(&End::Stopped);
                Err(error)
            }
        }
    }

    /// Every bad end in the exit journal: `supervisor-last.json` holds one, and a home that ended
    /// more than once in a boot (43 reports of 25 players) left no trace of the earlier ones.
    fn ended(&self, entry: &Entry, reason: &str, code: Option<i32>, seconds: f64) {
        if self.shutting_down() {
            return;
        }
        let memory = |file: &str, field: &str| {
            self.root
                .read(file)?
                .lines()
                .find_map(|line| line.strip_prefix(field))?
                .split_whitespace()
                .next()?
                .parse()
                .ok()
        };
        let row = Ended {
            program: entry.id(),
            reason,
            status: code,
            ran_s: seconds.round(),
            memory_available_kb: memory("/proc/meminfo", "MemAvailable:"),
            oom_kills: memory("/proc/vmstat", "oom_kill "),
        };
        journal::append(&self.root, journal::EXITS, journal::LIMIT, "program", &row);
    }

    /// Keep how a program failed for `app list`.
    fn failed(&self, entry: &Entry, end: &End, home_replaced: bool) {
        let (reason, status) = match end {
            End::Exited(status) => running::describe(*status),
            End::NoSpace => ("no_space", None),
            _ => ("no_first_frame", None),
        };
        let record = LastFailure {
            schema: 1,
            id: entry.id().to_owned(),
            name: entry.manifest.name.clone(),
            reason: reason.into(),
            status,
            home_replaced,
        };
        let written = atomic_json(&self.root.path(LAST_FAILURE), &record, true);
        self.note(LAST_FAILURE, written);
    }

    /// An app, until it ends or is left. Whatever happened, the home follows.
    fn app(&mut self, entry: &Entry) -> Result<End, Failure> {
        let (end, _) = self.once(entry)?;
        let crashed = matches!(&end, End::Exited(status) if !status.success());
        if crashed || matches!(end, End::NoSpace) {
            self.failed(entry, &end, false);
        }
        self.left = matches!(end, End::Apps).then(|| entry.id().to_owned());
        Ok(end)
    }

    /// Count a home's end.
    fn after(&self, entry: &Entry, end: &End, seconds: f64, attempts: &mut u32) -> After {
        let clean = matches!(end, End::Exited(status) if status.success());
        if self.shutting_down() || (clean && !entry.managed()) {
            return After::Finished;
        }
        if seconds >= self.scaled(SHORT) {
            *attempts = 0;
        }
        *attempts += 1;
        let status = match end {
            End::Exited(status) => running::describe(*status).1,
            _ => None,
        };
        self.record(&Record {
            event: "process_exit",
            program: Some(entry.id()),
            status,
            attempts: Some(*attempts),
            action: None,
        });
        let budget = if self.is_default(entry) {
            DEFAULT_HOME_STARTS
        } else {
            CHOSEN_HOME_STARTS
        };
        if *attempts >= budget || matches!(end, End::NoFirstFrame) {
            After::GiveUp
        } else {
            After::Again
        }
    }

    /// Until the daemon is to stop or the player shuts down.
    pub(super) fn run(&mut self) -> Result<(), Failure> {
        self.default_only = input::back_held(&self.root);
        let mut attempts = 0;
        loop {
            let Some(home) = self.home() else {
                return Err(Failure::value("no_home_program"));
            };
            let (end, seconds) = self.once(&home)?;
            let end = match end {
                End::Open(app) => {
                    let mut end = self.app(&app)?;
                    while let End::Open(next) = end {
                        end = self.app(&next)?;
                    }
                    end
                }
                end @ (End::Exited(_) | End::NoFirstFrame) => {
                    match self.after(&home, &end, seconds, &mut attempts) {
                        After::Finished => return Ok(()),
                        After::Again => {
                            if self.pause(f64::from(attempts) * 2.0)? {
                                return Ok(());
                            }
                        }
                        After::GiveUp => {
                            attempts = 0;
                            if !self.is_default(&home) {
                                self.failed(&home, &end, true);
                                self.default_only = true;
                            } else if failed::show(self)? == Failed::Stop {
                                return Ok(());
                            }
                        }
                    }
                    continue;
                }
                end => end,
            };
            match end {
                End::Stopped => return Ok(()),
                End::PowerOff => return self.power_off(),
                // Another home may follow, with all its starts.
                _ => attempts = 0,
            }
            if self.shutting_down() {
                return Ok(());
            }
        }
    }

    /// The owner held Power: the program is gone, so the shutdown need not wait for it.
    fn power_off(&self) -> Result<(), Failure> {
        let request = Object::new()
            .with("action", "poweroff")
            .with("reason", "user");
        let intent: Intent = client::rpc(&self.root, &request)?;
        let ready = Object::new()
            .with("operation", "ack")
            .with("id", intent.id)
            .with("outcome", "Ready");
        self.note("shutdown", client::rpc(&self.root, &ready).map(drop));
        self.pause(60.0).map(drop)
    }
}

crate::signal_wake::signal_wake!();

pub fn serve(root: &Root) -> Outcome {
    let runtime = root.path("/run/y2");
    private_directory(&runtime)?;
    let path = runtime.join("session.lock");
    let _lock = y2p_core::lock::try_exclusive(&path)
        .at(&path)?
        .ok_or_else(Failure::busy)?;
    let wake = SignalWake::new()?;
    let mut session = Session::new(root, wake.read.try_clone()?, 1.0)?;
    let result = session.run();
    let withdrawn = front::withdraw(root);
    session.note("front.json", withdrawn);
    result?;
    quiet_exit(0)
}

#[cfg(test)]
#[path = "daemon_tests.rs"]
mod daemon_tests;

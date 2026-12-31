//! The USB service: consumer MTP + advanced ECM;
//! Linux is the only filesystem owner, except for the SD card the owner lets a computer have as a USB drive
//! (`disk`: unmounted first, never shared). The responder
//! pins media roots per lifetime; mount identity changes require unbinding/stopping it before a
//! replacement view. `service-daemon` ticks it every pass and stops it when it ends.
// SPDX-License-Identifier: GPL-2.0-only
use super::process::{self, Child, Launch, Start};
use super::radiofw;
use crate::commands::journal;
use crate::commands::storage::{
    internal, media,
    observe::setup_status,
    sys::{emmc_entry, mounts, read, Mount},
};
use crate::reply::{atomic_json, mkdir_parents, write_text, Failure};
use serde::Deserialize;
use serde_json::{json, Value};
use std::{fs, path::Path, thread, time::Duration};
use y2p_core::{py, Root};

mod disk;
mod gadget;
mod responder;
mod views;

use self::disk::DiskRecord;
use self::views::*;

const GADGET: &str = "/sys/kernel/config/usb_gadget/y2";
const SCHEMA: &str = "org.y2linux.usb-transfer/v1";
const STABLE_SECONDS: f64 = 60.0;
/// How many of the service's last decisions usb-transfer.json keeps (`changes`).
const CHANGES: usize = 12;
const OLD: &str = "/run/y2/old-storage";
/// The fixed MTP storages, in their slot order (stable MTP storage IDs).
const NAMES: [(&str, &str); 4] = [
    ("/media/internal/music", "Internal Storage"),
    ("/media/sd", "SD Card"),
    ("/data/firmware/inbox", "Firmware"),
    ("/run/y2/old-storage", "Old Storage"),
];
// A connected computer may write to the SD card at any time: the protected card (media.py) is
// writable while the host has the player enumerated, and read-only again once the cable is gone.
// Renewed every 10 s for 30 s.
const SD_WINDOW_RENEW: f64 = 10.0;
const SD_WINDOW_SECONDS: i64 = 30;

/// `selection(mode, disk)`: the gadget functions of a mode (MTP with the SD card's drive or without).
fn selection(mode: &str, disk: bool) -> Result<&'static [&'static str], Failure> {
    match mode {
        "mtp" if disk => Ok(&["ffs.mtp", disk::FUNCTION, "ecm.usb0"]),
        "mtp" => Ok(&["ffs.mtp", "ecm.usb0"]),
        "developer" => Ok(&["acm.usb0", "ecm.usb0"]),
        _ => Err(Failure::value("unsupported_usb_mode")),
    }
}

/// /run/y2/usb-transfer.json (org.y2linux.usb-transfer/v1): what Reborn's USB screen and the
/// storage commands read of the connection.
#[derive(serde::Serialize, Clone, Debug, PartialEq)]
pub struct Transfer {
    schema: &'static str,
    boot_id: Option<String>,
    pub state: String,
    pub reason: Option<String>,
    pub mode: Option<&'static str>,
    cable: Option<String>,
    functions: &'static [&'static str],
    views: Vec<View>,
    filesystem_owner: &'static str,
    block_export: bool,
    refresh_generation: u64,
    active: bool,
    /// The responder's last copy error (an errno: 28 for a copy that did not fit).
    error: Option<i64>,
    restarts: i64,
    sd_disk: DiskRecord,
    /// The service's last decisions, oldest first (Y2Linux #117: a connection lost while the screen
    /// went dark left no trace of what undid it).
    changes: Vec<Change>,
}

/// One decision of the service: when (monotonic seconds), what, and about what.
#[derive(serde::Serialize, Clone, Debug, PartialEq)]
pub struct Change {
    at: f64,
    event: &'static str,
    detail: Option<String>,
}

/// What the running responder reports in /run/y2/mtp-events.json (a record of another responder
/// counts as none): a copy in progress, its last error and how many changes to the library it made.
/// Each field reads leniently.
#[derive(Deserialize, Default)]
#[serde(default)]
pub(crate) struct Activity {
    #[serde(deserialize_with = "y2p_core::lenient::or_none")]
    pid: Option<i64>,
    #[serde(deserialize_with = "y2p_core::lenient::or_default")]
    active: bool,
    #[serde(deserialize_with = "y2p_core::lenient::or_none")]
    pub(crate) error: Option<i64>,
    #[serde(deserialize_with = "y2p_core::lenient::or_none")]
    generation: Option<i64>,
    /// Failed operations of this responder; `error` is gone with the next copy that works.
    #[serde(deserialize_with = "y2p_core::lenient::or_default")]
    errors: i64,
    /// The last failed one (`create`, `write`, `finish`, `move`, `copy`) and its errno.
    #[serde(deserialize_with = "y2p_core::lenient::text")]
    last_operation: Option<String>,
    #[serde(deserialize_with = "y2p_core::lenient::or_none")]
    last_error: Option<i64>,
}

impl Activity {
    /// The record as it is, whichever responder wrote it.
    pub(crate) fn record(root: &Root) -> Self {
        y2p_core::lenient::read(root.json_object("/run/y2/mtp-events.json"))
    }

    fn read(root: &Root, responder: Option<i32>) -> Self {
        let Some(pid) = responder else {
            return Self::default();
        };
        let record = Activity::record(root);
        if record.pid != Some(i64::from(pid)) {
            return Self::default();
        }
        record
    }
}

/// A failure's row in the USB journal: the state it met, never a file's name.
#[derive(serde::Serialize)]
struct Failed<'a> {
    detail: Option<&'a str>,
    cable: Option<&'a str>,
    mode: Option<&'static str>,
    restarts: i64,
}

/// The owner's USB mode (`usb-mode`'s record): `mtp` unless it names another.
#[derive(Deserialize, Default)]
#[serde(default)]
struct ModeRecord {
    mode: Option<Value>,
}

/// What `tick` compares to reuse validated views until identity/options change.
#[derive(PartialEq)]
struct Signature {
    present: bool,
    files: Vec<Option<String>>,
    cards: Vec<(String, Option<String>, Option<String>)>,
}

pub struct UsbService {
    root: Root,
    child: Option<Child>,
    mode: Option<&'static str>,
    views: Option<Vec<View>>,
    bound: bool,
    failures: i64,
    started: f64,
    previous_cable: Option<String>,
    seen_generation: i64,
    refresh_generation: u64,
    last_record: Option<Transfer>,
    signature: Option<Signature>,
    cached_views: Vec<View>,
    terminal: bool,
    /// path -> identity, in insertion order (a dict).
    mounted: Vec<(String, Identity)>,
    sd_window: f64,
    /// This boot's id, read for the first record: it cannot change while the service runs.
    boot_id: Option<Option<String>>,
    /// What starts the responder and its IPC commands.
    launch: Launch,
    /// The gadget has the SD card's drive (`mass_storage.0`).
    disk: bool,
    disk_record: DiskRecord,
    /// Why the card stays with the player until the cable is plugged in again.
    kept: Option<&'static str>,
    /// The first pass ended a lend the previous service left.
    lend_recovered: bool,
    /// The gadget being set up has the drive and is not bound yet.
    disk_pending: bool,
    /// A composition with the drive failed to set up or bind: plain MTP until the service restarts
    /// (test build 289: the controller had no endpoint for it and the player had no USB at all).
    disk_failed: bool,
    changes: std::collections::VecDeque<Change>,
    /// The responder's failed operations already in the journal.
    seen_errors: i64,
}

impl UsbService {
    pub fn new(root: &Root) -> Self {
        Self {
            root: root.clone(),
            child: None,
            mode: None,
            views: None,
            bound: false,
            failures: 0,
            started: 0.0,
            previous_cable: None,
            seen_generation: 0,
            refresh_generation: 0,
            last_record: None,
            signature: None,
            cached_views: Vec::new(),
            terminal: false,
            mounted: Vec::new(),
            sd_window: 0.0,
            boot_id: None,
            launch: process::launcher(),
            disk: false,
            disk_record: DiskRecord::default(),
            kept: None,
            lend_recovered: false,
            disk_pending: false,
            disk_failed: false,
            changes: std::collections::VecDeque::new(),
            seen_errors: 0,
        }
    }

    /// Keep one decision for `changes`; the oldest goes past `CHANGES`.
    fn note(&mut self, event: &'static str, detail: Option<String>) {
        let at = (self.root.clock().monotonic() * 10.0).round() / 10.0;
        if self.changes.len() == CHANGES {
            self.changes.pop_front();
        }
        self.changes.push_back(Change { at, event, detail });
    }

    /// Keep a failure for `changes` and for good: /run is gone with the restart that often follows.
    fn failure(&mut self, event: &'static str, detail: Option<String>) {
        let fields = Failed {
            detail: detail.as_deref(),
            cable: self.previous_cable.as_deref(),
            mode: self.mode,
            restarts: self.failures,
        };
        journal::append(&self.root, journal::USB, journal::LIMIT, event, &fields);
        self.note(event, detail);
    }

    /// The responder's failed operations since the last pass, once each pass.
    fn transfer_errors(&mut self, activity: &Activity) {
        if activity.errors > self.seen_errors {
            let detail = format!(
                "{} errno {} ({} new)",
                activity.last_operation.as_deref().unwrap_or("unknown"),
                activity.last_error.unwrap_or(0),
                activity.errors - self.seen_errors
            );
            self.failure("transfer_error", Some(detail));
        }
        self.seen_errors = activity.errors;
    }

    fn child_running(&mut self) -> bool {
        self.child.as_mut().is_some_and(Child::running)
    }

    /// usb-transfer.json, written only when it changed; its value.
    fn record(
        &mut self,
        state: &str,
        reason: Option<&str>,
        cable: &Option<String>,
        activity: &Activity,
    ) -> Result<Transfer, Failure> {
        let root = &self.root;
        let boot_id = self.boot_id.get_or_insert_with(|| root.boot_id()).clone();
        let record = Transfer {
            schema: SCHEMA,
            boot_id,
            state: state.to_owned(),
            reason: reason.map(str::to_owned),
            mode: self.mode,
            cable: cable.clone(),
            functions: self
                .mode
                .map_or(Ok(&[][..]), |mode| selection(mode, self.disk))?,
            views: self.views.clone().unwrap_or_default(),
            filesystem_owner: "linux",
            block_export: self.disk_record.state == "Lent",
            refresh_generation: self.refresh_generation,
            active: activity.active,
            error: activity.error,
            restarts: self.failures,
            sd_disk: self.disk_record.clone(),
            changes: self.changes.iter().cloned().collect(),
        };
        if self.last_record.as_ref() != Some(&record) {
            atomic_json(&self.root.path("/run/y2/usb-transfer.json"), &record, false)?;
            self.last_record = Some(record.clone());
        }
        Ok(record)
    }

    /// A connected computer may write to the SD card: its window is renewed while the host has the
    /// player enumerated and ended once the cable is gone. A window that cannot be had (no card, a
    /// check running, an unreadable record) never stops the service.
    fn sd_writable(&mut self, cable: &Option<String>) {
        let host = matches!(cable.as_deref(), Some("configured" | "suspended"));
        let now = self.root.clock().monotonic();
        if host && now - self.sd_window >= SD_WINDOW_RENEW {
            // Never wait for the card's lock here: a check or repair holding it is asked again next
            // tick (the window is renewed well before it ends).
            let answer =
                media::write_window_within(&self.root, "usb", SD_WINDOW_SECONDS, false, 0.0);
            if answer.is_ok_and(|answer| answer.holders.is_some_and(|holders| !holders.is_empty()))
            {
                self.sd_window = now;
            }
        } else if !host
            && self.sd_window != 0.0
            && media::write_window_within(&self.root, "usb", 60, true, 0.0)
                .is_ok_and(|answer| answer.reason != Some("media_operation_in_progress"))
        {
            self.sd_window = 0.0;
        }
    }

    /// One pass: the record `/run/y2/usb-transfer.json` shows (written only when it changed).
    pub fn tick(&mut self) -> Result<Transfer, Failure> {
        mkdir_parents(&self.root.path("/run/y2"), 0o777)?;
        let udcs = self.root.glob("/sys/class/udc/*");
        if udcs.len() != 1 {
            // Started without a cable there is no controller yet: the switch is still the owner's (#225).
            self.show_switch(None);
            return self.record(
                "Unavailable",
                Some("no_unique_udc"),
                &None,
                &Activity::default(),
            );
        }
        let udc = &udcs[0];
        let cable = read(&udc.join("state"));
        self.sd_writable(&cable);
        if self.terminal {
            self.show_switch(cable.as_deref());
            return self.record(
                "Failed",
                Some("responder_restart_budget"),
                &cable,
                &Activity::default(),
            );
        }
        // Anything but a mode's name is refused by `attempt` (unsupported_usb_mode).
        let requested = serde_json::from_value::<ModeRecord>(Value::Object(
            self.root.json_object("/data/system/platform/usb-mode.json"),
        ))
        .unwrap_or_default()
        .mode
        .unwrap_or_else(|| json!("mtp"));
        let name = udc
            .file_name()
            .map(|n| n.to_string_lossy().into_owned())
            .unwrap_or_default();
        match self
            .lost_bind()
            .and_then(|()| self.attempt(requested, &cable, &name))
        {
            Err(error) => {
                self.failure("failed", Some(error.message()));
                if std::mem::take(&mut self.disk_pending) {
                    self.disk_failed = true;
                }
                if self.stop().is_err() {
                    self.terminal = true;
                }
                if self.started != 0.0
                    && self.root.clock().monotonic() - self.started > STABLE_SECONDS
                {
                    self.failures = 0;
                }
                self.failures += 1;
                self.terminal = self.terminal || self.failures >= 5;
                if self.failures < 5 {
                    self.mode = None;
                }
                self.record(
                    "Failed",
                    Some(&error.message()),
                    &cable,
                    &Activity::default(),
                )
            }
            other => other,
        }
    }

    /// The kernel can unbind the gadget behind the service (FunctionFS does when the responder's
    /// endpoints close). Y2Linux #117: after a transfer broke, the player stayed invisible to every
    /// computer, through cable changes, until a restart. A lost bind is a failed attempt: the gadget
    /// and responder are set up again, within the restart budget; there is nothing left to unbind.
    fn lost_bind(&mut self) -> Result<(), Failure> {
        let lost = self.bound
            && self
                .root
                .read(&format!("{GADGET}/UDC"))
                .is_some_and(|udc| udc.is_empty());
        if lost {
            self.bound = false;
            return Err(Failure::os_message("gadget_unbound"));
        }
        Ok(())
    }

    /// The part of a tick whose refusal counts against the responder's restart budget.
    fn attempt(
        &mut self,
        requested: Value,
        cable: &Option<String>,
        udc: &str,
    ) -> Result<Transfer, Failure> {
        let requested_text = requested.as_str().unwrap_or_default();
        selection(requested_text, false).map_err(|e| {
            if requested.is_string() {
                e
            } else {
                Failure::value("unsupported_usb_mode")
            }
        })?;
        let mut requested: &'static str = if requested_text == "mtp" {
            "mtp"
        } else {
            "developer"
        };
        // A lend that starts takes the SD view away in this same pass. A lend that fails gives the card
        // back; it never counts against the responder (Music Transfer goes on).
        if self.lend_pass(cable.as_deref()).is_err() {
            self.give_up_lend();
        }
        // Reuse validated views until identity/options change. This adds no recurring blkid
        // process, storage read, or polling wakeup.
        let root = &self.root;
        let signature = Signature {
            present: radiofw::present(root),
            files: [
                "/proc/self/mountinfo",
                "/run/y2/internal-media-setup.json",
                "/run/y2/internal-media.json",
                "/run/y2/media-mount.json",
                "/run/y2/usb-release-sd.json",
                "/run/y2/sd-lent.json",
            ]
            .iter()
            .map(|f| root.read(f))
            .collect(),
            // The SD card's entries: the eMMC's never change while the player runs.
            cards: root
                .glob("/sys/class/block/mmcblk*")
                .iter()
                .filter(|p| !emmc_entry(p))
                .map(|p| {
                    (
                        p.file_name()
                            .map(|n| n.to_string_lossy().into_owned())
                            .unwrap_or_default(),
                        read(&p.join("dev")),
                        read(&p.join("device/cid")),
                    )
                })
                .collect(),
        };
        if self.signature.as_ref() != Some(&signature) {
            self.cached_views = media_views(root);
            self.signature = Some(signature);
        }
        let mut views = if requested == "mtp" {
            self.cached_views.clone()
        } else {
            Vec::new()
        };
        let attached = cable.as_deref() != Some("not attached");
        let mut disk = requested == "mtp" && media::lend::enabled(&self.root) && !self.disk_failed;
        if let Some(mode) = self.mode {
            // A connected computer keeps the composition it enumerated; a change applies unplugged.
            if attached {
                requested = mode;
                disk = self.disk;
                views = if mode == "mtp" {
                    self.cached_views.clone()
                } else {
                    Vec::new()
                };
            }
        }
        if self.mode != Some(requested) || self.disk != disk {
            if self.mode.is_some() {
                self.refresh_generation = self.root.clock().monotonic_ns();
            }
            self.disk_pending = disk;
            let detail = format!(
                "{} to {requested}, drive {disk}",
                self.mode.unwrap_or("none")
            );
            self.note("setup", Some(detail));
            self.setup(requested, views, disk)?;
        } else if self.mode == Some("mtp")
            && self.views.as_ref() != Some(&views)
            && self.child_running()
        {
            let paths: Vec<&str> = views.iter().map(|v| v.path).collect();
            self.note("views", Some(paths.join(" ")));
            self.reconcile(views)?;
        }
        if self.child.is_some() && !self.child_running() {
            let ending = self.child.as_ref().and_then(Child::ending);
            self.failure("responder_exited", ending);
            self.stop()?;
            // A responder that served for a minute before dying is a new incident, not another step
            // toward the permanent-failure budget.
            if self.root.clock().monotonic() - self.started > STABLE_SECONDS {
                self.failures = 0;
            }
            self.failures += 1;
            if self.failures >= 5 {
                self.terminal = true;
                return self.record(
                    "Failed",
                    Some("responder_restart_budget"),
                    cable,
                    &Activity::default(),
                );
            }
            self.mode = None;
            return self.record(
                "Starting",
                Some("responder_restarting"),
                cable,
                &Activity::default(),
            );
        }
        if !self.bound {
            let ready = self.mode == Some("developer")
                || (self
                    .root
                    .read(&format!("{GADGET}/functions/ffs.mtp/ready"))
                    .as_deref()
                    == Some("1")
                    && (1..=3).all(|i| self.root.path(&format!("/dev/ffs-mtp/ep{i}")).exists()));
            if !ready {
                if self.root.clock().monotonic() - self.started > 15.0 {
                    return Err(Failure::os_message("responder_descriptor_timeout"));
                }
                return self.record(
                    "Starting",
                    Some("waiting_for_descriptors"),
                    cable,
                    &Activity::default(),
                );
            }
            self.write("UDC", udc)?;
            self.note("bound", Some(udc.to_owned()));
            self.bound = true;
            self.disk_pending = false;
        }
        let activity = Activity::read(&self.root, self.child.as_ref().map(Child::pid));
        self.transfer_errors(&activity);
        if let Some(generation) = activity.generation.filter(|g| *g > self.seen_generation) {
            self.seen_generation = generation;
            self.refresh_generation = self.root.clock().monotonic_ns();
        }
        let hosted = matches!(cable.as_deref(), Some("configured" | "suspended"));
        if self.previous_cable.as_deref() == Some("configured") && !hosted {
            self.refresh_generation = self.root.clock().monotonic_ns();
        }
        if self.previous_cable != *cable {
            self.note("cable", cable.clone());
        }
        self.previous_cable = cable.clone();
        let mut state = match cable.as_deref() {
            Some("not attached") => "Disconnected",
            Some("configured") => "Ready",
            _ => "Starting",
        };
        if state == "Ready" && activity.active {
            state = "Copying";
        }
        if state == "Ready"
            && self.mode == Some("mtp")
            && self.views.as_ref().is_none_or(Vec::is_empty)
        {
            state = "Unavailable";
        }
        self.record(state, None, cable, &activity)
    }
}

#[cfg(test)]
#[path = "usb_tests.rs"]
mod usb_tests;

#[cfg(test)]
mod tests {
    use super::*;

    fn view_of(path: &'static str, access: &'static str) -> View {
        View {
            path,
            name: name_of(path),
            mount_id: 31,
            device_id: "179:8".into(),
            uuid: None,
            filesystem: "vfat".into(),
            access,
        }
    }

    #[test]
    fn the_responder_configuration_declares_every_slot() {
        let views = [view_of("/media/sd", "ro")];
        let text = config(&views).unwrap();
        assert!(text.ends_with(
            "storage \"/media/internal/music\" \"Internal Storage\" \"rw,notmounted\"\n\
             storage \"/media/sd\" \"SD Card\" \"ro,removable\"\n\
             storage \"/data/firmware/inbox\" \"Firmware\" \"rw,notmounted\"\n\
             storage \"/run/y2/old-storage\" \"Old Storage\" \"rw,notmounted\"\n"
        ));
        assert_eq!(expectations(&views), "/media/sd 179:8 31\n");
        let mut odd = view_of("/media/sd", "rw");
        odd.name = Some("Card");
        assert_eq!(config(&[odd]).err().unwrap().message(), "unsafe_media_view");
    }
}

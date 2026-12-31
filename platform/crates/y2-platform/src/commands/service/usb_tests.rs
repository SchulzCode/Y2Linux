//! usb.py's product tests (tests/test_usb_product.py `USBProduct`, `MediaViews`) against `UsbService`
//! on a fixture root: descriptor readiness before the UDC bind, the bounded restart budget, the live
//! MTP view and the media that may be exported. The views are the real `media_views` of a fixture
//! Y2Media; where Python patched `media_views`, the cached views are set while the files they were
//! read from stay unchanged. A stand-in responder (a shell that sleeps) starts in place of umtprd.
// SPDX-License-Identifier: GPL-2.0-only
use super::*;
use crate::commands::storage::sys::release_sd;
use crate::testing::{ok, repository, Fixture};
use std::{
    cell::RefCell,
    os::unix::fs::{symlink as link, MetadataExt},
    rc::Rc,
};

const UUID: &str = "79324c69-6e75-4801-8000-000000000103";
const MOUNT: &str = "5 1 179:2 / /media/internal rw - ext4 /dev/mmcblk0p8 rw";
const DEVICE: &str =
    "/sys/devices/platform/11230000.mmc/mmc_host/mmc0/mmc0:0001/block/mmcblk0/mmcblk0p8";
const INTERNAL: &str = "/media/internal/music";

type Instead = Box<dyn FnMut(&[&str]) -> Option<Vec<String>>>;

/// Y2Media mounted at /media/internal: device 179:2 on the eMMC controller with Y2Media's geometry,
/// its music folder present (`blkid` answers its UUID, see `answers`).
fn media(fixture: &Fixture) {
    fixture
        .put(&format!("{DEVICE}/start"), "3742720")
        .put(&format!("{DEVICE}/size"), "11460608")
        .put(&format!("{DEVICE}/partition"), "8")
        .put(&format!("{DEVICE}/dev"), "179:2")
        .mkdir("/sys/dev/block")
        .put("/proc/self/mountinfo", MOUNT)
        .mkdir(INTERNAL);
    link(fixture.path(DEVICE), fixture.path("/sys/dev/block/179:2")).unwrap();
}

fn answers(uuid: &str) -> Vec<(Vec<String>, y2p_core::command::Outcome)> {
    vec![
        ok(
            &["blkid", "-p", "-s", "UUID", "-o", "value", "/dev/mmcblk0p8"],
            uuid,
        ),
        ok(&["mount", "-t", "functionfs", "mtp", "/dev/ffs-mtp"], ""),
    ]
}

/// The stand-in for `umtprd -conf …`; a responder IPC command (`-cmd:…`) is refused.
fn responder(argv: &[&str]) -> Option<Vec<String>> {
    (argv.get(1) == Some(&"-conf")).then(|| {
        ["/bin/sh", "-c", "exec sleep 30"]
            .map(String::from)
            .to_vec()
    })
}

/// What the service starts: the host argv `instead` answers for a request, or (for `None`) a
/// refusal as for a missing program.
fn stand_in(mut instead: Instead) -> Launch {
    Box::new(move |_, argv, how| match instead(argv) {
        Some(host) => {
            let host: Vec<&str> = host.iter().map(String::as_str).collect();
            process::spawn(&Root::new("/"), &host, how)
        }
        None => Err(Failure::os(
            std::io::Error::from_raw_os_error(libc::ENOENT),
            Path::new(argv[0]),
        )),
    })
}

struct Usb {
    fixture: Fixture,
    service: UsbService,
}

impl Usb {
    /// USBProduct.setUp: the UDC not attached, configfs and /run/y2 present, Internal Storage ready.
    fn new() -> Usb {
        let fixture = Fixture::new().with_answers(answers(UUID));
        fixture
            .put("/proc/sys/kernel/random/boot_id", "boot-one")
            .put("/sys/class/udc/musb/state", "not attached")
            .mkdir("/sys/kernel/config/usb_gadget")
            .mkdir("/run/y2");
        media(&fixture);
        let mut service = UsbService::new(&fixture.root);
        service.launch = stand_in(Box::new(responder));
        Usb { fixture, service }
    }

    /// What the service starts from now on (a stand-in responder at first).
    fn launching(&mut self, instead: Instead) {
        self.service.launch = stand_in(instead);
    }

    /// A gadget attribute as the platform reads it (stripped).
    fn gadget(&self, relative: &str) -> String {
        self.fixture
            .root
            .read(&format!("{GADGET}/{relative}"))
            .unwrap()
    }

    fn tick(&mut self) -> Value {
        serde_json::json!(self.service.tick().unwrap())
    }

    fn descriptors(&self) {
        for i in 1..=3 {
            self.fixture.put(&format!("/dev/ffs-mtp/ep{i}"), "");
        }
        self.fixture
            .put(&format!("{GADGET}/functions/ffs.mtp/ready"), "1");
    }

    fn cable(&self, state: &str) {
        self.fixture.put("/sys/class/udc/musb/state", state);
    }

    /// One tick sets the gadget up, then the descriptors are written and a host configures it.
    fn ready(&mut self) -> Value {
        self.tick();
        self.descriptors();
        self.cable("configured");
        self.tick()
    }

    fn pid(&self) -> i32 {
        self.service.child.as_ref().map(Child::pid).unwrap()
    }

    /// The responder exits.
    fn responder_exits(&mut self) {
        let child = self.service.child.as_mut().unwrap();
        child.kill();
        assert!(child.wait(2.0));
    }

    fn internal_view(&self) -> View {
        self.service.views.clone().unwrap()[0].clone()
    }
}

impl Drop for Usb {
    fn drop(&mut self) {
        let _ = self.service.stop();
    }
}

fn sd_view() -> View {
    View {
        path: "/media/sd",
        name: Some("SD Card"),
        mount_id: 9,
        device_id: "179:9".into(),
        uuid: Some("u".into()),
        filesystem: "vfat".into(),
        access: "rw",
    }
}

fn paths(record: &Value) -> Vec<&str> {
    record["views"]
        .as_array()
        .unwrap()
        .iter()
        .map(|v| v["path"].as_str().unwrap())
        .collect()
}

/// Whether `pid` is still a process (a stopped child is reaped).
fn alive(pid: i32) -> bool {
    // SAFETY: signal 0 only checks that the process exists.
    unsafe { libc::kill(pid, 0) == 0 }
}

// ---- USBProduct ----------------------------------------------------------------------------------

#[test]
fn no_udc_bind_before_all_functionfs_descriptors() {
    let mut usb = Usb::new();
    let state = usb.tick();
    assert_eq!(state["reason"], "waiting_for_descriptors");
    assert!(!usb.fixture.exists(&format!("{GADGET}/UDC")));
    assert_eq!(usb.ready()["state"], "Ready");
    assert_eq!(usb.gadget("UDC"), "musb");
    assert_eq!(usb.gadget("os_desc/use"), "1");
    assert!(is_link(&usb.fixture.path(&format!("{GADGET}/os_desc/c.1"))));
    assert_eq!(selection("mtp", false).unwrap(), ["ffs.mtp", "ecm.usb0"]);
}

fn is_link(path: &Path) -> bool {
    path.symlink_metadata()
        .is_ok_and(|m| m.file_type().is_symlink())
}

#[test]
fn no_block_export_or_triple_function_selection() {
    for invalid in [
        "msc",
        "mass_storage",
        "mtp+acm+ecm",
        "/dev/mmcblk0",
        "Y2DATA",
        "BOOTIMG",
    ] {
        for disk in [false, true] {
            assert_eq!(
                selection(invalid, disk).err().unwrap().message(),
                "unsupported_usb_mode"
            );
        }
    }
    assert_eq!(
        selection("developer", true).unwrap(),
        ["acm.usb0", "ecm.usb0"]
    );
    // The only block export: the SD card's drive, in the MTP composition the owner switched on.
    assert_eq!(
        selection("mtp", true).unwrap(),
        ["ffs.mtp", "mass_storage.0", "ecm.usb0"]
    );
    assert_eq!(selection("mtp", false).unwrap(), ["ffs.mtp", "ecm.usb0"]);
    let named = |path: &'static str| View {
        path,
        name: Some("Internal Storage"),
        mount_id: 5,
        device_id: String::new(),
        uuid: None,
        filesystem: "ext4".into(),
        access: "rw",
    };
    for path in ["/", "/data", "/dev/mmcblk0", "/data/reborn", "/data/ssh"] {
        assert!(config(&[named(path)]).is_err(), "{path}");
    }
    assert!(config(&[named(INTERNAL)])
        .unwrap()
        .contains("storage \"/media/internal/music\" \"Internal Storage\" \"rw\""));
}

#[test]
fn disconnect_refresh_keeps_linux_ownership_and_reconnect() {
    let mut usb = Usb::new();
    usb.ready();
    usb.cable("not attached");
    let disconnected = usb.tick();
    assert_eq!(disconnected["state"], "Disconnected");
    assert!(disconnected["refresh_generation"].as_u64().unwrap() > 0);
    assert_eq!(disconnected["filesystem_owner"], "linux");
    assert_eq!(disconnected["block_export"], false);
    usb.cable("configured");
    assert_eq!(usb.tick()["state"], "Ready");
}

#[test]
fn only_durable_generation_not_activity_requests_library_refresh() {
    let mut usb = Usb::new();
    usb.ready();
    let pid = usb.pid();
    usb.fixture.put_json(
        "/run/y2/mtp-events.json",
        &json!({"pid": pid, "active": true, "generation": 0}),
    );
    let value = usb.tick();
    assert_eq!(value["state"], "Copying");
    assert_eq!(value["refresh_generation"], 0);
    usb.fixture.put_json(
        "/run/y2/mtp-events.json",
        &json!({"pid": pid, "active": false, "generation": 5}),
    );
    let first = usb.tick()["refresh_generation"].as_u64().unwrap();
    assert!(first > 0);
    assert_eq!(first, usb.tick()["refresh_generation"].as_u64().unwrap());
}

#[test]
fn failed_daemon_and_failed_bind_have_bounded_retry() {
    let mut usb = Usb::new();
    usb.ready();
    for _ in 0..5 {
        if usb.service.child.is_some() {
            usb.responder_exits();
        }
        usb.tick();
        usb.tick();
    }
    assert!(usb.service.terminal);
    assert_eq!(usb.tick()["state"], "Failed");
}

/// Y2Linux #117: the kernel unbound the gadget while the responder ran on; the service set nothing up
/// again, so the player stayed invisible through cable changes until a restart.
#[test]
fn a_gadget_the_kernel_unbound_is_set_up_and_bound_again() {
    let mut usb = Usb::new();
    usb.ready();
    let first = usb.pid();
    usb.fixture.put(&format!("{GADGET}/UDC"), "");
    let lost = usb.tick();
    assert_eq!(lost["state"], "Failed");
    assert_eq!(lost["reason"], "gadget_unbound");
    assert!(!alive(first));
    assert!(!usb.service.terminal);
    usb.tick();
    usb.descriptors();
    let ready = usb.tick();
    assert_eq!(ready["state"], "Ready");
    assert_eq!(usb.gadget("UDC"), "musb");
    assert_ne!(usb.pid(), first);
    // The record keeps what happened, so a report shows it after the fact.
    let events: Vec<&str> = ready["changes"]
        .as_array()
        .unwrap()
        .iter()
        .map(|c| c["event"].as_str().unwrap())
        .collect();
    let lost_at = events.iter().position(|e| *e == "failed").unwrap();
    assert_eq!(ready["changes"][lost_at]["detail"], "gadget_unbound");
    assert_eq!(&events[lost_at + 1..], ["setup", "bound"]);
}

#[test]
fn the_record_keeps_only_the_last_changes() {
    let mut usb = Usb::new();
    usb.ready();
    for _ in 0..20 {
        usb.fixture.put(&format!("{GADGET}/UDC"), "");
        usb.tick();
        usb.tick();
        usb.descriptors();
        usb.tick();
    }
    let record = usb.tick();
    assert_eq!(record["changes"].as_array().unwrap().len(), CHANGES);
}

#[test]
fn failure_budget_decays_after_a_stable_responder() {
    let mut usb = Usb::new();
    usb.ready();
    usb.service.failures = 4;
    usb.service.started -= 120.0;
    usb.responder_exits();
    usb.tick();
    assert_eq!(usb.service.failures, 1);
    assert!(!usb.service.terminal);
}

#[test]
fn bind_failure_never_reports_host_ownership() {
    let mut usb = Usb::new();
    usb.tick();
    usb.descriptors();
    // The bind fails: the UDC attribute cannot be written.
    usb.fixture.mkdir(&format!("{GADGET}/UDC"));
    let value = usb.tick();
    assert_eq!(value["state"], "Failed");
    assert_eq!(value["filesystem_owner"], "linux");
    assert!(!usb.service.bound);
    assert!(usb.service.child.is_none());
}

#[test]
fn readiness_restart_unbinds_its_existing_gadget_before_setup() {
    let mut usb = Usb::new();
    usb.ready();
    // The UDC as the restarted service's setup leaves it when it starts its responder (the last
    // step before the bind).
    let seen = Rc::new(RefCell::new(Vec::new()));
    let (record, udc) = (Rc::clone(&seen), usb.fixture.path(&format!("{GADGET}/UDC")));
    let launch: Instead = Box::new(move |argv| {
        record.borrow_mut().push(fs::read_to_string(&udc).unwrap());
        responder(argv)
    });
    let mut restarted = UsbService::new(&usb.fixture.root);
    restarted.launch = stand_in(launch);
    let value = serde_json::json!(restarted.tick().unwrap());
    assert_eq!(*seen.borrow(), ["\n"]);
    assert_eq!(usb.gadget("UDC"), "musb");
    assert_eq!(value["filesystem_owner"], "linux");
    assert_eq!(
        serde_json::json!(restarted.tick().unwrap())["filesystem_owner"],
        "linux"
    );
    restarted.stop().unwrap();
}

#[test]
fn gadget_requests_validated_bus_powered_500ma_allocation() {
    // The charger grants 450 mA to a *configured* 500 mA request only; a self-powered/0 mA
    // configuration left a PC port "Not charging".
    let mut usb = Usb::new();
    usb.ready();
    assert_eq!(usb.gadget("configs/c.1/MaxPower"), "500");
    assert_eq!(usb.gadget("configs/c.1/bmAttributes"), "0x80");
}

#[test]
fn both_views_declared_in_fixed_slots_missing_sd_is_notmounted() {
    let internal = View {
        path: INTERNAL,
        name: Some("Internal Storage"),
        mount_id: 5,
        device_id: String::new(),
        uuid: None,
        filesystem: "ext4".into(),
        access: "rw",
    };
    let text = config(std::slice::from_ref(&internal)).unwrap();
    assert!(text.contains("storage \"/media/internal/music\" \"Internal Storage\" \"rw\""));
    assert!(text.contains("storage \"/media/sd\" \"SD Card\" \"rw,removable,notmounted\""));
    let mut sd = sd_view();
    sd.access = "ro";
    let text = config(&[internal, sd]).unwrap();
    assert!(text.contains("storage \"/media/sd\" \"SD Card\" \"ro,removable\""));
    assert!(text.find("Internal Storage") < text.find("SD Card"));
}

#[test]
fn sd_hotplug_changes_the_live_view_without_usb_reenumeration() {
    let mut usb = Usb::new();
    usb.ready();
    let pid = usb.pid();
    let udc = usb.fixture.path(&format!("{GADGET}/UDC"));
    let bound = fs::metadata(&udc).unwrap();
    // The responder acknowledges each IPC command by publishing the roots it pins.
    let sent = Rc::new(RefCell::new(Vec::<String>::new()));
    let (record, roots) = (Rc::clone(&sent), usb.fixture.path("/run/y2/mtp-roots.json"));
    let launch: Instead = Box::new(move |argv| {
        let message = argv.get(1)?.strip_prefix("-cmd:")?.to_owned();
        let name = message.split_once(':').unwrap().1;
        let path = if name == "Internal Storage" {
            INTERNAL
        } else {
            "/media/sd"
        };
        let current: Value = serde_json::from_str(&fs::read_to_string(&roots).unwrap()).unwrap();
        let mut current: Vec<String> = serde_json::from_value(current["roots"].clone()).unwrap();
        current.retain(|p| p != path);
        if message.starts_with("mount") {
            current.push(path.into());
        }
        current.sort();
        fs::write(&roots, json!({"pid": pid, "roots": current}).to_string()).unwrap();
        record.borrow_mut().push(message);
        Some(vec!["true".into()])
    });
    usb.fixture.put_json(
        "/run/y2/mtp-roots.json",
        &json!({"pid": pid, "roots": [INTERNAL]}),
    );
    let internal = usb.internal_view();
    let (first, second) = {
        usb.launching(launch);
        usb.service.cached_views = vec![internal.clone(), sd_view()];
        let first = usb.tick();
        assert_eq!(*sent.borrow(), ["mount:SD Card"]);
        assert_eq!(paths(&first), [INTERNAL, "/media/sd"]);
        usb.service.cached_views = vec![internal.clone()];
        (first, usb.tick())
    };
    assert!(first["refresh_generation"].as_u64().unwrap() > 0);
    assert_eq!(*sent.borrow(), ["mount:SD Card", "unmount:SD Card"]);
    assert_eq!(paths(&second), [INTERNAL]);
    // No UDC write and the same responder: the host saw no re-enumeration.
    let after = fs::metadata(&udc).unwrap();
    assert_eq!(
        (after.mtime(), after.mtime_nsec()),
        (bound.mtime(), bound.mtime_nsec())
    );
    assert_eq!(usb.pid(), pid);
    assert!(second["refresh_generation"].as_u64().unwrap() > 0);
}

#[test]
fn unacknowledged_unmount_falls_back_to_stopping_the_responder() {
    let mut usb = Usb::new();
    usb.ready();
    let old = usb.pid();
    let sd = sd_view();
    usb.service
        .mounted
        .push(("/media/sd".into(), sd.identity()));
    usb.service.views = Some(vec![usb.internal_view(), sd]);
    // The responder takes the command but never drops the root.
    let launch: Instead = Box::new(|argv| {
        argv.get(1)
            .is_some_and(|a| a.starts_with("-cmd:"))
            .then(|| vec!["true".into()])
    });
    usb.launching(launch);
    usb.tick();
    assert!(usb.service.child.as_ref().map(Child::pid) != Some(old));
    assert!(!alive(old)); // the old responder released every pin
}

#[test]
fn media_identity_change_stops_old_responder_before_new_view() {
    let mut usb = Usb::new();
    usb.ready();
    let old = usb.pid();
    let mut remounted = usb.internal_view();
    remounted.mount_id = 6;
    usb.service.cached_views = vec![remounted];
    usb.tick();
    assert!(!alive(old));
    assert!(usb.service.child.as_ref().map(Child::pid) != Some(old));
}

#[test]
fn developer_change_waits_for_disconnect() {
    let mut usb = Usb::new();
    usb.ready();
    usb.fixture.put(
        "/data/system/platform/usb-mode.json",
        "{\"mode\":\"developer\"}",
    );
    assert_eq!(usb.tick()["mode"], "mtp");
    usb.cable("not attached");
    assert_eq!(usb.tick()["mode"], "developer");
}

#[test]
fn sd_eject_refuses_connected_host_and_preserves_mount() {
    let usb = Usb::new();
    usb.fixture.put_json(
        "/run/y2/usb-transfer.json",
        &json!({"schema": SCHEMA, "boot_id": "boot-one", "cable": "configured",
                "views": [{"path": "/media/sd"}]}),
    );
    assert!(!release_sd(&usb.fixture.root, 42, false).unwrap());
    assert!(!usb.fixture.exists("/run/y2/usb-release-sd.json"));
}

/// The responder patches name the roots it pins; a stale path leaves a storage declared but never
/// mounted.
#[test]
fn responder_roots_are_exactly_the_platform_export_paths() {
    let patches: String = [
        "0001-y2-safe-media-transfers.patch",
        "0002-y2-mtp-pipeline-and-live-storage.patch",
    ]
    .iter()
    .map(|name| {
        fs::read_to_string(repository().join("buildroot/package/y2-mtp").join(name)).unwrap()
    })
    .collect();
    let added: Vec<&str> = patches
        .lines()
        .filter_map(|line| line.strip_prefix('+'))
        .collect();
    for (path, _) in NAMES {
        let pinned = format!("strcmp(root, \"{path}\")");
        assert!(added.iter().any(|line| line.contains(&pinned)), "{path}");
    }
    let first = NAMES.iter().find(|(p, _)| *p != "/media/sd").unwrap().0;
    let init = format!("y2_fs_init(has_internal ? \"{first}\" : NULL");
    assert!(added.iter().any(|line| line.contains(&init)));
    assert!(!added.concat().contains("/data/music"));
}

// ---- MediaViews ----------------------------------------------------------------------------------

/// MediaViews.setUp: Y2Media mounted with its geometry, an SD card folder but no card.
fn views_fixture() -> Fixture {
    let fixture = Fixture::new();
    fixture
        .put("/proc/sys/kernel/random/boot_id", "boot-one")
        .mkdir("/media/sd");
    media(&fixture);
    fixture
}

/// `media_views` with `blkid` answering `uuid` for Y2Media.
fn views_with(fixture: &Fixture, uuid: &str) -> Vec<View> {
    media_views(&fixture.root.clone().with_answers(answers(uuid)))
}

fn views(fixture: &Fixture) -> Vec<View> {
    views_with(fixture, UUID)
}

fn mountinfo(fixture: &Fixture) -> String {
    fixture.read("/proc/self/mountinfo")
}

#[test]
fn missing_sd_never_exposes_empty_mountpoint() {
    let fixture = views_fixture();
    let views = views(&fixture);
    let found: Vec<_> = views.iter().map(|v| v.path).collect();
    assert_eq!(found, [INTERNAL]);
}

#[test]
fn dirty_or_failed_media_and_remount_failure_are_not_exposed() {
    let fixture = views_fixture();
    // A card mounted without a verified controller, claim or check is Failed.
    let text = mountinfo(&fixture) + "\n6 1 179:9 / /media/sd rw - exfat /dev/mmcblk1p1 rw";
    fixture.put("/proc/self/mountinfo", &text);
    assert_eq!(views(&fixture).len(), 1);
    fixture.put("/proc/self/mountinfo", "");
    assert!(views(&fixture).is_empty());
}

#[test]
fn readonly_superblock_is_never_advertised_writable() {
    let fixture = views_fixture();
    fixture.put(
        "/proc/self/mountinfo",
        "5 1 179:2 / /media/internal rw - ext4 /dev/mmcblk0p8 ro",
    );
    assert_eq!(views(&fixture)[0].access, "ro");
}

#[test]
fn wrong_internal_geometry_uuid_or_nested_mount_is_excluded() {
    let fixture = views_fixture();
    fixture.put("/sys/dev/block/179:2/start", "0");
    assert!(views(&fixture).is_empty());
    fixture.put("/sys/dev/block/179:2/start", "3742720");
    assert!(views_with(&fixture, "system-root").is_empty());
    // The old Y2DATA geometry/uuid is no longer an acceptable internal export.
    fixture
        .put("/sys/dev/block/179:2/start", "2104320")
        .put("/sys/dev/block/179:2/size", "1638400");
    assert!(views_with(&fixture, "79324c69-6e75-4801-8000-000000000102").is_empty());
    fixture
        .put("/sys/dev/block/179:2/start", "3742720")
        .put("/sys/dev/block/179:2/size", "11460608");
    assert_eq!(views(&fixture).len(), 1);
    let text =
        mountinfo(&fixture) + "\n8 5 179:1 / /media/internal/music rw - ext4 /dev/mmcblk0p1 rw";
    fixture.put("/proc/self/mountinfo", &text);
    assert!(views(&fixture).is_empty());
}

/// STORAGE-SETUP case 3: the stock storage can be copied off, never written.
#[test]
fn old_storage_is_read_only_and_only_while_the_setup_waits() {
    let fixture = views_fixture();
    fixture.put(
        "/proc/self/mountinfo",
        "5 1 179:2 / /run/y2/old-storage ro - vfat /dev/mmcblk0p8 ro",
    );
    fixture
        .mkdir("/run/y2/old-storage")
        .mkdir("/sys/class/block");
    // The Y2Media partition entry (internal_media.partition): mmcblk0p8.
    link(
        fixture.path(DEVICE),
        fixture.path("/sys/class/block/mmcblk0p8"),
    )
    .unwrap();
    let setup = |state: &str| {
        fixture.put_json(
            "/run/y2/internal-media-setup.json",
            &json!({"boot_id": "boot-one", "state": state}),
        );
    };
    setup("Waiting");
    let found = views(&fixture);
    let found_views: Vec<_> = found
        .iter()
        .map(|v| (v.path, v.name.unwrap(), v.access))
        .collect();
    assert_eq!(found_views, [("/run/y2/old-storage", "Old Storage", "ro")]);
    assert!(config(&found)
        .unwrap()
        .contains("storage \"/run/y2/old-storage\" \"Old Storage\" \"ro\""));
    setup("Running"); // Set Up Now: it leaves the computer first
    assert!(views(&fixture).is_empty());
    assert!(config(&[])
        .unwrap()
        .contains("storage \"/run/y2/old-storage\" \"Old Storage\" \"rw,notmounted\""));
}

/// #39: the copy goes into Internal Storage's Firmware folder instead of Y2DATA.
#[test]
fn with_internal_storage_there_is_no_separate_firmware_drive() {
    let fixture = views_fixture();
    fixture.put(
        "/proc/self/mountinfo",
        &format!("{MOUNT}\n7 1 179:7 / /data rw - ext4 /dev/mmcblk0p7 rw"),
    );
    let paths = |fixture: &Fixture| -> Vec<String> {
        views(fixture).iter().map(|v| v.path.to_owned()).collect()
    };
    // Internal Storage not recorded Ready (internal_media.ready is false).
    assert!(paths(&fixture).contains(&"/data/firmware/inbox".to_owned()));
    fixture.put_json(
        "/run/y2/internal-media.json",
        &json!({"state": "Ready", "boot_id": "boot-one", "mount_id": 5, "device_id": "179:2"}),
    );
    let found = paths(&fixture);
    assert!(!found.contains(&"/data/firmware/inbox".to_owned()));
    assert!(found.contains(&INTERNAL.to_owned()));
    assert!(fixture.exists("/media/internal/music/Firmware/README.txt"));
}

#[test]
fn a_mode_that_is_no_name_is_refused_as_unsupported() {
    let mut usb = Usb::new();
    for mode in [json!(["mtp"]), json!({"mode": "mtp"}), json!(5)] {
        usb.fixture.put_json(
            "/data/system/platform/usb-mode.json",
            &json!({ "mode": mode }),
        );
        let value = usb.tick();
        assert_eq!(
            (&value["state"], &value["reason"]),
            (&json!("Failed"), &json!("unsupported_usb_mode")),
            "{mode}"
        );
    }
}

// ---- the SD card as a USB drive ----------------------------------------------------------------

const SD_CARD: &str =
    "/sys/devices/platform/11240000.mmc/mmc_host/mmc1/mmc1:aaaa/block/mmcblk1/mmcblk1p1";
const SD_MOUNT: &str = "51 1 179:9 / /media/sd ro - vfat /dev/mmcblk1p1 ro";
const LUN_FILE: &str = "functions/mass_storage.0/lun.0/file";

/// A FAT card the platform mounted (its claim of this boot), the switch on. No /media/sd folder: the card
/// is no MTP view here, so the responder never pins it.
fn lending_card(usb: &Usb) {
    let f = &usb.fixture;
    f.put(&format!("{SD_CARD}/dev"), "179:9")
        .put("/proc/self/mountinfo", &format!("{MOUNT}\n{SD_MOUNT}"))
        .put("/dev/mmcblk1p1", "")
        .mkdir(&format!("{GADGET}/functions/mass_storage.0/lun.0"));
    link(f.path(SD_CARD), f.path("/sys/dev/block/179:9")).unwrap();
    f.put_json(
        "/run/y2/media-mount.json",
        &json!({"mount_id": 51, "boot_id": "boot-one", "device": "/dev/mmcblk1p1",
                "device_id": "179:9"}),
    );
    f.put_json(
        "/data/system/platform/usb-sd-disk.json",
        &json!({"enabled": true}),
    );
}

fn disk(record: &Value) -> (&str, Option<&str>) {
    (
        record["sd_disk"]["state"].as_str().unwrap(),
        record["sd_disk"]["reason"].as_str(),
    )
}

#[test]
fn the_card_is_lent_once_released_and_comes_back_when_the_computer_ejects_it() {
    let mut usb = Usb::new();
    lending_card(&usb);
    let first = usb.ready();
    assert_eq!(disk(&first), ("Idle", Some("starting")));
    assert_eq!(
        first["functions"],
        json!(["ffs.mtp", "mass_storage.0", "ecm.usb0"])
    );
    assert_eq!(usb.gadget("bcdDevice"), "0x0101");
    assert_eq!(usb.gadget("functions/mass_storage.0/lun.0/removable"), "1");
    // A configured computer: the lend starts; the card is still mounted (the player lets go first).
    assert_eq!(disk(&usb.tick()), ("Lending", None));
    assert!(usb.fixture.exists("/run/y2/sd-lent.json"));
    // Still in use (umount refused): it stays mounted and is not the drive's yet.
    assert_eq!(disk(&usb.tick()), ("Lending", None));
    assert!(usb
        .fixture
        .root
        .read(&format!("{GADGET}/{LUN_FILE}"))
        .is_none());
    // Released: unmounted, the partition is the drive.
    usb.fixture.put("/proc/self/mountinfo", MOUNT);
    let lent = usb.tick();
    assert_eq!(disk(&lent), ("Lent", None));
    assert_eq!(lent["block_export"], true);
    assert_eq!(usb.gadget(LUN_FILE), "/dev/mmcblk1p1");
    // Nothing on the player touches it meanwhile.
    let refused = crate::commands::storage::media::operation(&usb.fixture.root, "mount").unwrap();
    assert_eq!(refused.reason.as_deref(), Some("sd_on_computer"));
    // The computer ejected it: the card is admitted again and not lent again this connection.
    usb.fixture.put(&format!("{GADGET}/{LUN_FILE}"), "");
    assert_eq!(disk(&usb.tick()), ("Kept", Some("computer_ejected")));
    assert!(!usb.fixture.exists("/run/y2/sd-lent.json"));
    let lifecycle = usb.fixture.root.json_object("/run/y2/media-lifecycle.json");
    assert_eq!(lifecycle.get("retry"), Some(&json!(true)));
    usb.fixture
        .put("/proc/self/mountinfo", &format!("{MOUNT}\n{SD_MOUNT}"));
    assert_eq!(disk(&usb.tick()), ("Kept", Some("computer_ejected")));
    // Unplugged: the next connection lends it again.
    usb.cable("not attached");
    assert_eq!(disk(&usb.tick()), ("Idle", Some("no_computer")));
    usb.cable("configured");
    assert_eq!(disk(&usb.tick()), ("Lending", None));
}

#[test]
fn a_card_still_in_use_after_30_s_stays_with_the_player() {
    let mut usb = Usb::new();
    lending_card(&usb);
    usb.ready();
    assert_eq!(disk(&usb.tick()), ("Lending", None));
    // The lend began long ago (the monotonic clock is far past 0 s).
    usb.fixture.put_json(
        "/run/y2/sd-lent.json",
        &json!({"stage": "Lending", "device": "/dev/mmcblk1p1", "since": 0.0}),
    );
    assert_eq!(disk(&usb.tick()), ("Kept", Some("sd_in_use")));
    assert!(!usb.fixture.exists("/run/y2/sd-lent.json"));
    // Still mounted: no admission asked for.
    assert!(!usb.fixture.exists("/run/y2/media-lifecycle.json"));
}

#[test]
fn unplugging_or_pulling_the_card_ends_the_lend() {
    for end in ["unplugged", "pulled"] {
        let mut usb = Usb::new();
        lending_card(&usb);
        usb.ready();
        usb.tick();
        usb.fixture.put("/proc/self/mountinfo", MOUNT);
        assert_eq!(disk(&usb.tick()), ("Lent", None), "{end}");
        match end {
            "unplugged" => usb.cable("not attached"),
            _ => fs::remove_file(usb.fixture.path("/dev/mmcblk1p1")).unwrap(),
        }
        let record = usb.tick();
        assert!(!usb.fixture.exists("/run/y2/sd-lent.json"), "{end}");
        assert_eq!(record["block_export"], false, "{end}");
        let lifecycle = usb.fixture.root.json_object("/run/y2/media-lifecycle.json");
        assert_eq!(lifecycle.get("retry"), Some(&json!(true)), "{end}");
    }
}

#[test]
fn the_switch_off_or_an_ext4_card_lends_nothing() {
    let mut usb = Usb::new();
    lending_card(&usb);
    usb.fixture.put_json(
        "/data/system/platform/usb-sd-disk.json",
        &json!({"enabled": false}),
    );
    let record = usb.ready();
    assert_eq!(disk(&record), ("Off", None));
    assert_eq!(record["functions"], json!(["ffs.mtp", "ecm.usb0"]));
    assert_eq!(usb.gadget("bcdDevice"), "0x0100");
    // Switched on while connected: the drive comes with the next connection.
    usb.fixture.put_json(
        "/data/system/platform/usb-sd-disk.json",
        &json!({"enabled": true}),
    );
    assert_eq!(disk(&usb.tick()), ("Idle", Some("reconnect")));
    usb.cable("not attached");
    usb.tick();
    let ext4 = SD_MOUNT.replace("vfat", "ext4");
    usb.fixture
        .put("/proc/self/mountinfo", &format!("{MOUNT}\n{ext4}"));
    usb.cable("configured");
    usb.tick();
    assert_eq!(disk(&usb.tick()), ("Idle", Some("not_fat")));
    assert!(!usb.fixture.exists("/run/y2/sd-lent.json"));
}

/// Y2Linux #225: a player started without a cable has no controller, and its switch went back to off.
#[test]
fn the_switch_shows_as_set_without_a_controller() {
    let mut usb = Usb::new();
    let setting = "/data/system/platform/usb-sd-disk.json";
    std::fs::remove_dir_all(usb.fixture.path("/sys/class/udc/musb")).unwrap();
    usb.fixture.put_json(setting, &json!({"enabled": true}));
    let on = usb.tick();
    assert_eq!(on["reason"], "no_unique_udc");
    assert_eq!(on["sd_disk"]["enabled"], true);
    assert_eq!(disk(&on), ("Idle", Some("no_computer")));
    usb.fixture.put_json(setting, &json!({"enabled": false}));
    let off = usb.tick();
    assert_eq!(off["sd_disk"]["enabled"], false);
    assert_eq!(disk(&off), ("Off", None));
}

#[test]
fn a_lend_left_by_a_previous_service_gives_the_card_back() {
    let mut usb = Usb::new();
    lending_card(&usb);
    usb.fixture.put_json(
        "/run/y2/sd-lent.json",
        &json!({"stage": "Lent", "device": "/dev/mmcblk1p1", "since": 1.0}),
    );
    usb.fixture.put("/proc/self/mountinfo", MOUNT);
    usb.tick();
    assert!(!usb.fixture.exists("/run/y2/sd-lent.json"));
    let lifecycle = usb.fixture.root.json_object("/run/y2/media-lifecycle.json");
    assert_eq!(lifecycle.get("retry"), Some(&json!(true)));
}

#[test]
fn a_lend_that_fails_gives_the_card_back_and_music_transfer_goes_on() {
    let mut usb = Usb::new();
    lending_card(&usb);
    usb.ready();
    usb.tick();
    let pid = usb.pid();
    // Another card under the mount than the lend named.
    usb.fixture.put_json(
        "/run/y2/sd-lent.json",
        &json!({"stage": "Lending", "device": "/dev/mmcblk9p1", "since": 1.0e12}),
    );
    let record = usb.tick();
    assert_eq!(disk(&record), ("Kept", Some("lend_failed")));
    assert_eq!(record["state"], "Ready");
    assert_eq!(usb.pid(), pid);
    assert!(!usb.fixture.exists("/run/y2/sd-lent.json"));
}

#[test]
fn a_drive_that_cannot_bind_falls_back_to_music_transfer() {
    let mut usb = Usb::new();
    lending_card(&usb);
    // The first gadget (with the drive) fails to bind, as on test build 289 (no endpoint left).
    let udc = usb.fixture.path(&format!("{GADGET}/UDC"));
    usb.tick();
    usb.descriptors();
    usb.cable("configured");
    fs::create_dir_all(&udc).unwrap();
    let failed = usb.tick();
    assert_eq!(failed["state"], "Failed");
    fs::remove_dir(&udc).unwrap();
    // Set up again without it: Music Transfer works, the record says why there is no drive.
    usb.tick();
    usb.descriptors();
    let record = usb.tick();
    assert_eq!(record["state"], "Ready");
    assert_eq!(record["functions"], json!(["ffs.mtp", "ecm.usb0"]));
    assert_eq!(disk(&record), ("Kept", Some("drive_unavailable")));
    assert!(!usb.fixture.exists("/run/y2/sd-lent.json"));
}

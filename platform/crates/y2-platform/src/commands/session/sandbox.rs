//! What stands between an app and the player (docs/design/app-isolation.md): a user of its own,
//! device groups by permission, closed folders around it, and nothing left of it once it ends.
//! `y2-app-run` (buildroot/package/y2-session) takes the privileges away and sets the system call filter.
// SPDX-License-Identifier: GPL-2.0-only
use super::{
    catalog::{Entry, APPS},
    input, install, Reason,
};
use crate::reply::{At, Failure};
use std::{
    fs,
    os::unix::fs::{chown, lchown, MetadataExt, PermissionsExt},
    path::Path,
    time::Duration,
};
use y2p_contract::programs::Permission;
use y2p_core::{sys, Root};

pub const STARTER: &str = "/usr/libexec/y2/y2-app-run";
/// Where an app reaches the session: a folder it may enter, unlike `/run/y2`.
pub const RUNTIME: &str = "/run/y2-app";
/// The users of apps, one each. Its data folder's owner is the record of which.
const USERS: std::ops::RangeInclusive<u32> = 20_000..=20_999;
/// The groups of device nodes: the screen with the buttons, the sound card, the motor.
pub const SCREEN: u32 = 30_001;
const SOUND: u32 = 30_002;
const VIBRATION: u32 = 30_003;

/// Who an app runs as.
#[derive(Clone, Debug, PartialEq)]
pub struct Identity {
    pub user: u32,
    pub groups: Vec<u32>,
    pub network: bool,
}

/// Whether this player can isolate an app: the starter and a kernel with system call filters.
pub fn available(root: &Root) -> bool {
    let filters = root
        .read("/proc/self/status")
        .is_some_and(|status| status.lines().any(|line| line.starts_with("Seccomp:")));
    filters && root.path(STARTER).is_file()
}

/// A fixture's files belong to who runs the test.
pub(super) fn give(
    root: &Root,
    path: &Path,
    user: Option<u32>,
    group: Option<u32>,
) -> Result<(), Failure> {
    if !root.is_real() {
        return Ok(());
    }
    chown(path, user, group).at(path)
}

pub(super) fn mode(path: &Path, mode: u32) -> Result<(), Failure> {
    fs::set_permissions(path, fs::Permissions::from_mode(mode)).at(path)
}

/// The user that speaks on the app's socket.
pub fn peer(root: &Root, user: u32) -> Option<u32> {
    if root.is_real() {
        Some(user)
    } else {
        sys::own_uid().ok()
    }
}

/// Shut what was open to every user while everything ran as root: the storages (apps ask the session
/// for files), the system bus, and each folder of `/data` but the apps' own.
fn close_doors(root: &Root) -> Result<(), Failure> {
    let mut doors = vec![root.path("/media"), root.path("/run/dbus")];
    let data = root.path("/data");
    for entry in fs::read_dir(&data).at(&data)?.flatten() {
        if entry.file_name() != "apps" {
            doors.push(entry.path());
        }
    }
    for door in doors {
        let Ok(found) = fs::symlink_metadata(&door) else {
            continue;
        };
        let open = found.permissions().mode() & 0o7777;
        if !found.is_symlink() && open & 0o007 != 0 {
            mode(&door, open & !0o007)?;
        }
    }
    // The kernel's log names networks and files.
    if root.is_real() {
        let restrict = root.path("/proc/sys/kernel/dmesg_restrict");
        fs::write(&restrict, "1\n").at(&restrict)?;
    }
    Ok(())
}

/// Give the device nodes their groups; a node that came since (a plugged headset) gets its own too.
fn share_devices(root: &Root) -> Result<(), Failure> {
    let mut nodes: Vec<(std::path::PathBuf, u32, u32)> = Vec::new();
    let screens = root.glob("/dev/dri/*").into_iter();
    nodes.extend(screens.map(|node| (node, SCREEN, 0o660)));
    let buttons = input::without_power(root).into_iter();
    nodes.extend(buttons.map(|node| (node, SCREEN, 0o640)));
    for pattern in ["/dev/snd/control*", "/dev/snd/pcm*p", "/dev/snd/timer"] {
        nodes.extend(root.glob(pattern).into_iter().map(|n| (n, SOUND, 0o660)));
    }
    let motor = fs::canonicalize(root.path("/run/y2/hardware/vibration"));
    nodes.extend(motor.ok().map(|node| (node, VIBRATION, 0o660)));
    for (node, group, bits) in nodes {
        give(root, &node, None, Some(group))?;
        mode(&node, bits)?;
    }
    Ok(())
}

fn owner(path: &Path) -> Option<u32> {
    let meta = fs::symlink_metadata(path).ok()?;
    meta.is_dir().then(|| meta.uid())
}

/// The app's user: the owner of its data folder, or the first one no app has.
fn user_of(root: &Root, entry: &Entry) -> Result<u32, Failure> {
    let own = owner(&root.path(&entry.data())).filter(|user| USERS.contains(user));
    let apps = root.path(APPS);
    let taken: Vec<u32> = fs::read_dir(&apps)
        .at(&apps)?
        .flatten()
        .filter_map(|app| owner(&app.path().join("data")))
        .collect();
    let alone = |user: &u32| taken.iter().filter(|t| *t == user).count() <= 1;
    own.filter(alone)
        .or_else(|| USERS.clone().find(|user| !taken.contains(user)))
        .ok_or_else(|| Failure::value("no_user_left"))
}

/// Everything below `folder`, then the folder: cut short, the next start does it again.
fn give_all(root: &Root, folder: &Path, user: u32) -> Result<(), Failure> {
    for entry in fs::read_dir(folder).at(folder)? {
        let path = entry.at(folder)?.path();
        if fs::symlink_metadata(&path).at(&path)?.is_dir() {
            give_all(root, &path, user)?;
        } else if root.is_real() {
            lchown(&path, Some(user), Some(user)).at(&path)?;
        }
    }
    give(root, folder, Some(user), Some(user))
}

/// Make the player ready for `entry` (its data folder is there) and say who it runs as.
pub fn prepare(root: &Root, entry: &Entry) -> Result<Identity, Failure> {
    if !available(root) {
        return Err(Failure::value("isolation_unavailable"));
    }
    close_doors(root)?;
    share_devices(root)?;
    let user = user_of(root, entry)?;
    let data = root.path(&entry.data());
    if owner(&data) != Some(user) {
        give_all(root, &data, user)?;
    }
    // It may pass through its folder and read its program, which stays root's.
    mode(&root.path(&format!("{APPS}/{}", entry.id())), 0o711)?;
    let app = root.path(&entry.directory());
    mode(&app, 0o755)?;
    for item in install::inventory(&app).map_err(Failure::value)? {
        if item.directory {
            mode(&app.join(item.name), 0o755)?;
        }
    }
    let mut groups = vec![SCREEN];
    groups.extend(entry.may(Permission::Sound).then_some(SOUND));
    groups.extend(entry.may(Permission::Vibration).then_some(VIBRATION));
    Ok(Identity {
        user,
        groups,
        network: entry.may(Permission::Network),
    })
}

/// The living processes of `user`. From `status`: `/proc/<pid>` itself belongs to root for one that
/// asked not to be dumped.
fn processes(user: u32) -> Vec<libc::pid_t> {
    let of_user = |pid: &libc::pid_t| {
        let status = fs::read_to_string(format!("/proc/{pid}/status")).unwrap_or_default();
        let field = |name: &str| {
            let line = status.lines().find_map(|line| line.strip_prefix(name))?;
            line.split_whitespace().next().map(str::to_owned)
        };
        let ended = matches!(field("State:").as_deref(), Some("Z" | "X"));
        !ended && field("Uid:").and_then(|uid| uid.parse().ok()) == Some(user)
    };
    fs::read_dir("/proc")
        .into_iter()
        .flatten()
        .flatten()
        .filter_map(|entry| entry.file_name().to_str()?.parse().ok())
        .filter(of_user)
        .collect()
}

/// Nothing of the app goes on: its processes that left its session, and what it put into memory.
pub fn end(root: &Root, user: u32) -> Result<(), Reason> {
    if !USERS.contains(&user) {
        return Ok(());
    }
    let mut left = processes(user);
    for _ in 0..50 {
        if left.is_empty() {
            break;
        }
        for pid in &left {
            let _ = sys::kill(*pid, libc::SIGKILL);
        }
        std::thread::sleep(Duration::from_millis(10));
        left = processes(user);
    }
    for folder in ["/tmp", "/dev/shm"] {
        for entry in fs::read_dir(root.path(folder))
            .into_iter()
            .flatten()
            .flatten()
        {
            let own = fs::symlink_metadata(entry.path()).is_ok_and(|meta| meta.uid() == user);
            if own {
                install::clear(&entry.path())?;
            }
        }
    }
    if left.is_empty() {
        Ok(())
    } else {
        Err(format!("{} processes of the app stay", left.len()))
    }
}

/// Whether `/data` still has what the player itself needs.
pub fn has_space(root: &Root, least: u64) -> bool {
    sys::statvfs(&root.path("/data")).is_ok_and(|space| space.available() >= least)
}

//! Which programs there are: the image's, the installed ones and those on a storage; what makes a
//! manifest acceptable; and which home starts.
// SPDX-License-Identifier: GPL-2.0-only
use std::path::{Component, Path};
use y2p_contract::programs::{
    Buttons, HomeChoice, LastFailure, Manifest, Permission, Place, PowerOwner, Program, Programs,
    Rejected, Role, StoreReceipt, API,
};
use y2p_core::Root;

const IMAGE: &str = "/usr/share/y2linux/programs";
pub const APPS: &str = "/data/apps";
pub const HOME: &str = "/data/system/platform/home.json";
/// Each program's own folder of logs, and the session's.
pub const LOGS: &str = "/data/logs/session";
pub const LAST_FAILURE: &str = "/data/system/platform/program-last.json";
/// Where a program ready to install lies.
const OFFERS: [(Place, &str); 2] = [
    // Internal Storage as a computer shows it (service/usb.rs).
    (Place::Internal, "/media/internal/music/Apps"),
    (Place::Sd, "/media/sd/Apps"),
];
const MANIFEST_LIMIT: usize = 16_384;
/// More folders than this in one place are not read.
const FOLDERS: usize = 64;

/// A program that can run: its manifest and its folder (none for one of the image).
#[derive(Clone, Debug, PartialEq)]
pub struct Entry {
    pub manifest: Manifest,
    pub place: Place,
}

impl Entry {
    pub fn id(&self) -> &str {
        &self.manifest.id
    }

    fn below(&self, name: &str) -> String {
        format!("{APPS}/{}/{name}", self.id())
    }

    /// The program's device path.
    pub fn exec(&self) -> String {
        match self.place {
            Place::Image => self.manifest.exec.clone(),
            _ => self.below(&format!("app/{}", self.manifest.exec)),
        }
    }

    /// Where it starts: its own files, or `/`.
    pub fn directory(&self) -> String {
        match self.place {
            Place::Image => "/".into(),
            _ => self.below("app"),
        }
    }

    /// Its own files, kept when the program is updated.
    pub fn data(&self) -> String {
        self.below("data")
    }

    pub fn logs(&self) -> String {
        self.manifest
            .logs
            .clone()
            .unwrap_or_else(|| format!("{LOGS}/{}", self.id()))
    }

    pub fn is_home(&self) -> bool {
        self.manifest.role == Role::Home
    }

    pub fn is_image(&self) -> bool {
        self.place == Place::Image
    }

    /// Whether the session owns Power for it.
    pub fn managed(&self) -> bool {
        self.manifest.power == PowerOwner::Platform
    }

    pub fn may(&self, permission: Permission) -> bool {
        let granted = self.manifest.granted();
        granted.contains(&permission) || granted.contains(&Permission::FullAccess)
    }

    /// Whether it runs as a user of its own (`sandbox`), not as root.
    pub fn is_isolated(&self) -> bool {
        !self.is_image() && !self.may(Permission::FullAccess)
    }

    fn shown(&self, from: Option<String>, installed: Option<String>) -> Program {
        Program {
            id: self.manifest.id.clone(),
            name: self.manifest.name.clone(),
            version: self.manifest.version.clone(),
            role: self.manifest.role,
            place: self.place,
            description: self.manifest.description.clone(),
            from,
            installed,
            permissions: match self.place {
                Place::Image => Vec::new(),
                _ => self.manifest.granted(),
            },
            icon: None,
            store_revision: None,
        }
    }
}

/// Lowercase letters, digits, `-` and `.`, starting with a letter or digit: safe as a folder name.
pub fn id_is_safe(id: &str) -> bool {
    let plain = |c: char| c.is_ascii_lowercase() || c.is_ascii_digit();
    (1..=48).contains(&id.len())
        && id.starts_with(plain)
        && id.chars().all(|c| plain(c) || c == '-' || c == '.')
}

fn text_fits(text: &str, longest: usize) -> bool {
    let length = text.chars().count();
    (1..=longest).contains(&length) && !text.chars().any(char::is_control)
}

/// Whether `path` stays below its folder (`bin/hello`).
fn stays_below(path: &str) -> bool {
    text_fits(path, 200)
        && Path::new(path)
            .components()
            .all(|part| matches!(part, Component::Normal(_)))
}

fn check(manifest: &Manifest, place: Place) -> Result<(), &'static str> {
    if manifest.schema != 1 {
        return Err("manifest_schema");
    }
    if manifest.api == 0 || manifest.api > API {
        return Err("needs_newer_player");
    }
    if !id_is_safe(&manifest.id) {
        return Err("manifest_id");
    }
    let described = manifest
        .description
        .as_ref()
        .is_none_or(|d| text_fits(d, 200));
    if !text_fits(&manifest.name, 40) || !text_fits(&manifest.version, 32) || !described {
        return Err("manifest_text");
    }
    if manifest.args.len() > 16 || manifest.args.iter().any(|a| !text_fits(a, 256)) {
        return Err("manifest_args");
    }
    if place == Place::Image {
        let controlled = manifest.power == PowerOwner::Platform || manifest.control.is_some();
        return (manifest.exec.starts_with('/') && controlled)
            .then_some(())
            .ok_or("manifest_exec");
    }
    if !stays_below(&manifest.exec) {
        return Err("manifest_exec");
    }
    let own_only = manifest.default
        || manifest.power == PowerOwner::Program
        || manifest.control.is_some()
        || manifest.splash_handoff
        || !manifest.directories.is_empty()
        || manifest.logs.is_some();
    if own_only {
        return Err("manifest_image_only_field");
    }
    // A home has no other program to go back to.
    if manifest.buttons == Buttons::Game && (manifest.api < 4 || manifest.role == Role::Home) {
        return Err("manifest_buttons");
    }
    check_permissions(manifest)
}

fn check_permissions(manifest: &Manifest) -> Result<(), &'static str> {
    let mut named = manifest.permissions.clone();
    named.sort();
    named.dedup();
    let twice = named.len() != manifest.permissions.len();
    let too_old = |permission: &Permission| manifest.api < permission.since();
    if twice || named.iter().any(too_old) {
        return Err("manifest_permissions");
    }
    // What the owner listened to stays on the player.
    if [Permission::Listening, Permission::Network]
        .iter()
        .all(|both| named.contains(both))
    {
        return Err("manifest_listening_and_network");
    }
    // It installs, opens and removes programs, which only root may.
    let full = manifest.granted().contains(&Permission::FullAccess);
    if manifest.role == Role::Home && !full {
        return Err("manifest_home_needs_full_access");
    }
    Ok(())
}

#[derive(serde::Deserialize)]
struct Interface {
    api: u32,
}

/// The manifest at a device path, accepted for `place`.
pub fn read_manifest(root: &Root, path: &str, place: Place) -> Result<Manifest, &'static str> {
    let found = std::fs::symlink_metadata(root.path(path)).map_err(|_| "no_manifest")?;
    if !found.is_file() || found.len() > MANIFEST_LIMIT as u64 {
        return Err("no_manifest");
    }
    let text = root
        .read_limited(path, MANIFEST_LIMIT)
        .ok_or("no_manifest")?;
    // First: one for a newer player may have fields and permissions this one can't read.
    let asks: Interface = serde_json::from_str(&text).map_err(|_| "manifest_unreadable")?;
    if asks.api > API {
        return Err("needs_newer_player");
    }
    let manifest: Manifest = serde_json::from_str(&text).map_err(|_| "manifest_unreadable")?;
    check(&manifest, place)?;
    Ok(manifest)
}

/// The names in a directory, sorted, hidden ones left out.
fn names(root: &Root, directory: &str) -> Vec<String> {
    let mut names: Vec<String> = std::fs::read_dir(root.path(directory))
        .into_iter()
        .flatten()
        .flatten()
        .take(FOLDERS)
        .filter_map(|entry| entry.file_name().into_string().ok())
        .filter(|name| !name.starts_with('.'))
        .collect();
    names.sort();
    names
}

/// Every program that can run: the image's first, then the installed ones.
pub fn runnable(root: &Root) -> Vec<Entry> {
    let mut found: Vec<Entry> = names(root, IMAGE)
        .iter()
        .filter(|name| name.ends_with(".json"))
        .filter_map(|name| read_manifest(root, &format!("{IMAGE}/{name}"), Place::Image).ok())
        .map(|manifest| Entry {
            manifest,
            place: Place::Image,
        })
        .collect();
    for name in names(root, APPS) {
        let path = format!("{APPS}/{name}/app/manifest.json");
        let Ok(manifest) = read_manifest(root, &path, Place::Installed) else {
            continue;
        };
        // A folder renamed by hand, or an id the image has taken since.
        if manifest.id == name && !found.iter().any(|e| e.id() == name) {
            found.push(Entry {
                manifest,
                place: Place::Installed,
            });
        }
    }
    found
}

/// The program `id`, if it can run.
pub fn find(root: &Root, id: &str) -> Option<Entry> {
    runnable(root).into_iter().find(|entry| entry.id() == id)
}

/// The image's own home: the one that says so, else its first.
pub fn default_home(entries: &[Entry]) -> Option<&Entry> {
    let mut homes = entries
        .iter()
        .filter(|e| e.place == Place::Image && e.is_home());
    let first = homes.clone().next();
    homes.find(|e| e.manifest.default).or(first)
}

/// The home the owner chose, while it is still there; else the default one.
pub fn chosen_home<'e>(root: &Root, entries: &'e [Entry]) -> Option<&'e Entry> {
    let choice: HomeChoice = root
        .json(HOME)
        .and_then(|value| serde_json::from_value(value).ok())
        .unwrap_or_default();
    entries
        .iter()
        .find(|e| e.is_home() && Some(e.id()) == choice.id.as_deref())
        .or_else(|| default_home(entries))
}

/// The bytes of an icon.
const ICON_LIMIT: u64 = 256 * 1024;

/// The store's revision in the receipt beside an installed manifest.
fn store_revision(root: &Root, entry: &Entry) -> Option<u32> {
    let receipt = root.json(&entry.below("app/store.json"))?;
    let receipt: StoreReceipt = serde_json::from_value(receipt).ok()?;
    (receipt.id == entry.id() && receipt.revision > 0).then_some(receipt.revision)
}

/// Its picture, a file of its own (the home opens it as root).
fn icon(root: &Root, entry: &Entry) -> Option<String> {
    let name = entry.below("app/icon.png");
    let file = std::fs::symlink_metadata(root.path(&name)).ok()?;
    (file.is_file() && file.len() <= ICON_LIMIT).then_some(name)
}

/// `y2-platform app list`.
pub fn list(root: &Root) -> Programs {
    let entries = runnable(root);
    let mut programs: Vec<Program> = entries
        .iter()
        .map(|entry| Program {
            icon: icon(root, entry).filter(|_| !entry.is_image()),
            store_revision: store_revision(root, entry).filter(|_| !entry.is_image()),
            ..entry.shown(None, None)
        })
        .collect();
    let mut rejected = Vec::new();
    for (place, directory) in OFFERS {
        for name in names(root, directory) {
            let from = format!("{directory}/{name}");
            if !root.path(&from).is_dir() {
                continue;
            }
            match read_manifest(root, &format!("{from}/manifest.json"), place) {
                Ok(manifest) => {
                    let installed = entries
                        .iter()
                        .find(|e| e.id() == manifest.id)
                        .map(|e| e.manifest.version.clone());
                    let offer = Entry { manifest, place };
                    programs.push(offer.shown(Some(from), installed));
                }
                Err(reason) => rejected.push(Rejected {
                    from,
                    reason: reason.into(),
                }),
            }
        }
    }
    let id = |entry: Option<&Entry>| entry.map(|e| e.id().to_owned());
    Programs {
        schema: y2p_contract::schema::PROGRAMS.into(),
        home: id(chosen_home(root, &entries)),
        default_home: id(default_home(&entries)),
        front: y2p_core::front::record(root).map(|front| front.id),
        programs,
        rejected,
        last_failure: last_failure(root),
    }
}

pub fn last_failure(root: &Root) -> Option<LastFailure> {
    serde_json::from_value(root.json(LAST_FAILURE)?).ok()
}

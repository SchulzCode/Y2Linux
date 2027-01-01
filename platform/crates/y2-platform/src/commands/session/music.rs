//! Music and videos an app with the `music` or `video` permission adds: a folder of its own for each
//! on each storage (`App Music/<id>`, `App Videos/<id>`), written here and never by the app. So a download cut short leaves no half song,
//! free space and file types are checked in one place, and the SD card is writable only meanwhile.
// SPDX-License-Identifier: GPL-2.0-only
use super::Reason;
use crate::commands::storage::media;
use serde::Serialize;
use std::{
    ffi::{CStr, CString},
    fs::File,
    io::{self, Read, Write},
    os::{
        fd::{AsFd, OwnedFd},
        unix::net::UnixStream,
    },
    sync::{
        atomic::{AtomicBool, Ordering},
        Arc,
    },
    time::{Duration, Instant},
};
use y2p_contract::programs::Permission;
use y2p_core::{sys, Root};

struct Storage {
    name: &'static str,
    place: &'static str,
    /// Protected: writable only in a window (`media::write_window`).
    card: bool,
    /// What an app leaves free on it.
    keep: u64,
}

const STORAGES: [Storage; 2] = [
    Storage {
        name: "internal",
        place: "/media/internal/music",
        card: false,
        keep: 64 << 20,
    },
    Storage {
        name: "sd",
        place: "/media/sd",
        card: true,
        keep: 16 << 20,
    },
];
/// What an app adds: where it goes, and what Reborn takes there.
#[derive(Debug, PartialEq)]
pub struct Shelf {
    permission: Permission,
    /// The folder that holds every app's folder.
    parent: &'static CStr,
    /// The kinds of files. Nothing else: no apps, skins or firmware.
    kinds: &'static [&'static str],
    /// A file of another kind.
    wrong: &'static str,
}

impl Shelf {
    fn open_to(&self, permissions: &[Permission]) -> bool {
        let fits = [self.permission, Permission::FullAccess];
        permissions.iter().any(|one| fits.contains(one))
    }
}

/// What Reborn plays, with covers, lyrics and playlists.
pub static MUSIC: Shelf = Shelf {
    permission: Permission::Music,
    parent: c"App Music",
    kinds: &[
        "flac", "mp3", "aac", "m4a", "m4b", "ogg", "oga", "opus", "wav", "aiff", "aif", "aifc",
        "ape", "wv", "jpg", "jpeg", "png", "lrc", "m3u", "m3u8",
    ],
    wrong: "not_music",
};
/// What Reborn shows in Videos, with subtitles and pictures.
pub static VIDEOS: Shelf = Shelf {
    permission: Permission::Video,
    parent: c"App Videos",
    kinds: &[
        "mp4", "m4v", "mov", "mkv", "webm", "avi", "srt", "ass", "ssa", "vtt", "jpg", "jpeg", "png",
    ],
    wrong: "not_video",
};
/// The file being received, in the app's folder; hidden, so no scan reads it.
const INCOMING: &CStr = c".incoming";
const NAME_MAX: usize = 200;
const PATH_MAX: usize = 900;
const DEPTH_MAX: usize = 6;
const ENTRIES_MAX: usize = 20_000;
/// The largest piece of a file an app sends at once.
const PIECE_MAX: usize = 1 << 20;
/// An app that sends nothing for this long gets no more time.
const STALLED: Duration = Duration::from_secs(60);
/// How long the card stays writable without a renewal, and how often it is renewed.
const WINDOW: i64 = 30;
const RENEW: Duration = Duration::from_secs(10);
const HOLDER: &str = "app";
/// Free space is looked at again after this much.
const LOOK: u64 = 4 << 20;
/// A large file goes to the storage in steps of this much. Else its end would have to wait for all
/// that is still in memory, longer than the card's window and the app's patience.
const SETTLE: u64 = 16 << 20;

/// What an app asks.
#[derive(Debug, PartialEq)]
pub enum Ask {
    Storages,
    /// A file to receive, and its size when the app knows it.
    Add(&'static Shelf, String, Option<u64>),
    List(&'static Shelf, String),
    Remove(&'static Shelf, String),
}

impl Ask {
    /// Whether an app with one of these may ask it.
    fn open_to(&self, permissions: &[Permission]) -> bool {
        match self {
            Self::Storages => true,
            Self::Add(shelf, ..) | Self::List(shelf, _) | Self::Remove(shelf, _) => {
                shelf.open_to(permissions)
            }
        }
    }
}

#[derive(Serialize)]
struct Found {
    name: &'static str,
    /// What an app may still use.
    free: u64,
    total: u64,
    /// Why nothing can be added to it.
    #[serde(skip_serializing_if = "Option::is_none")]
    problem: Option<Reason>,
}

#[derive(Serialize)]
struct Answer {
    ok: bool,
    #[serde(skip_serializing_if = "Option::is_none")]
    reason: Option<Reason>,
    #[serde(skip_serializing_if = "Option::is_none")]
    storages: Option<Vec<Found>>,
}

/// One line of a list: a file's place below the storage, and its size.
#[derive(Serialize)]
struct Listed<'a> {
    file: &'a str,
    size: i64,
}

fn why(error: &io::Error) -> Reason {
    match error.raw_os_error() {
        Some(libc::ENOSPC | libc::EDQUOT) => "no_space",
        Some(libc::EFBIG) => "too_large",
        Some(libc::EROFS) => "read_only",
        Some(libc::EIO | libc::ENODEV | libc::ENXIO | libc::ENOMEDIUM) => "storage_failed",
        Some(libc::ENOENT) => "no_such_file",
        Some(libc::EISDIR | libc::ENOTDIR | libc::ENOTEMPTY | libc::EEXIST) => "name_taken",
        _ => "storage_failed",
    }
    .into()
}

/// A name that is the same on every storage and on a computer.
fn name_fits(name: &str) -> bool {
    !name.is_empty()
        && name.len() <= NAME_MAX
        && !name.starts_with('.')
        && !name.ends_with(['.', ' '])
        && !name.starts_with(' ')
        && !name.contains(|c: char| c.is_control() || "<>:\"\\|?*/".contains(c))
}

/// `sd/Artist/Album/01.flac` as its storage, the folders, and the file's name.
fn parse(shelf: &Shelf, path: &str) -> Result<(&'static Storage, Vec<CString>, CString), Reason> {
    let (storage, rest) = path.split_once('/').ok_or("bad_name")?;
    let storage = storage_named(storage)?;
    let mut names: Vec<&str> = rest.split('/').collect();
    let fits = path.len() <= PATH_MAX && names.len() <= DEPTH_MAX;
    if !fits || !names.iter().all(|name| name_fits(name)) {
        return Err("bad_name".into());
    }
    let file = names.pop().ok_or("bad_name")?;
    let kind = file.rsplit_once('.').map(|(_, kind)| kind);
    if !kind.is_some_and(|kind| shelf.kinds.contains(&kind.to_ascii_lowercase().as_str())) {
        return Err(shelf.wrong.into());
    }
    let plain = |name: &str| CString::new(name).map_err(|_| Reason::from("bad_name"));
    let folders = names.into_iter().map(plain).collect::<Result<_, _>>()?;
    Ok((storage, folders, plain(file)?))
}

fn storage_named(name: &str) -> Result<&'static Storage, Reason> {
    let found = STORAGES.iter().find(|storage| storage.name == name);
    found.ok_or_else(|| "no_such_storage".into())
}

fn folder_in(parent: &OwnedFd, name: &CStr, make: bool) -> Result<OwnedFd, Reason> {
    if make {
        match sys::mkdirat(parent.as_fd(), name, 0o755) {
            Err(error) if error.raw_os_error() != Some(libc::EEXIST) => return Err(why(&error)),
            _ => {}
        }
    }
    let folder = sys::open_beneath(parent.as_fd(), name).map_err(|error| why(&error))?;
    let is_folder = sys::fstat(folder.as_fd()).is_ok_and(|meta| meta.is_dir());
    is_folder
        .then_some(folder)
        .ok_or_else(|| "name_taken".into())
}

/// An app's own folder on a shelf.
#[derive(Clone, Copy)]
struct Own<'a> {
    shelf: &'static Shelf,
    app: &'a CStr,
}

/// It on `storage`.
fn own_folder(root: &Root, storage: &Storage, own: Own, make: bool) -> Result<OwnedFd, Reason> {
    if storage.card && media::unwritable(root) == Some("not_mounted") {
        return Err("no_such_storage".into());
    }
    let place = File::open(root.path(storage.place)).map_err(|_| "no_such_storage")?;
    let parent = folder_in(&place.into(), own.shelf.parent, make)?;
    folder_in(&parent, own.app, make)
}

/// Let the card be written for a while; Internal Storage always can.
fn open_window(root: &Root, storage: &Storage) -> Result<(), Reason> {
    if !storage.card {
        return Ok(());
    }
    let answer = media::write_window(root, HOLDER, WINDOW, false);
    let answer = answer.map_err(|_| "storage_failed")?;
    match answer.reason {
        None if answer.writable => Ok(()),
        Some("not_mounted") => Err("no_such_storage".into()),
        reason => Err(reason.unwrap_or("read_only").into()),
    }
}

fn storages(root: &Root) -> Vec<Found> {
    let look = |storage: &Storage| {
        let space = sys::statvfs(&root.path(storage.place)).ok()?;
        let problem = match storage.card {
            true => media::unwritable(root),
            false => None,
        };
        // A mount point without its storage is a folder of the system.
        if problem == Some("not_mounted") {
            return None;
        }
        Some(Found {
            name: storage.name,
            free: space.available().saturating_sub(storage.keep),
            total: space.total(),
            problem: problem.map(Reason::from),
        })
    };
    STORAGES.iter().filter_map(look).collect()
}

/// The next piece an app sends: its length (32 bits, little endian), then the bytes. `None`: the
/// length 0, the whole file was sent.
fn piece<'b>(from: &mut UnixStream, room: &'b mut Vec<u8>) -> Result<Option<&'b [u8]>, Reason> {
    let mut length = [0u8; 4];
    let gone = |error: io::Error| match error.kind() {
        io::ErrorKind::WouldBlock | io::ErrorKind::TimedOut => "stalled",
        _ => "cancelled",
    };
    from.read_exact(&mut length).map_err(gone)?;
    let length = u32::from_le_bytes(length) as usize;
    if length > PIECE_MAX {
        return Err("bad_piece".into());
    }
    room.resize(length, 0);
    from.read_exact(room).map_err(gone)?;
    Ok((length > 0).then_some(room.as_slice()))
}

struct Space<'s> {
    storage: &'s Storage,
    /// Bytes that may come before it is looked at again.
    left: u64,
}

impl Space<'_> {
    fn take(&mut self, folder: &OwnedFd, size: u64) -> Result<(), Reason> {
        if size > self.left {
            let space = sys::fstatvfs(folder.as_fd()).map_err(|error| why(&error))?;
            let free = space.available().saturating_sub(self.storage.keep);
            if size > free {
                return Err("no_space".into());
            }
            self.left = free.min(size + LOOK);
        }
        self.left -= size;
        Ok(())
    }
}

/// Receive one file and put it in its place once it is whole.
fn receive(
    root: &Root,
    whose: Own,
    (path, size): (&str, Option<u64>),
    accept: impl FnOnce() -> io::Result<UnixStream>,
) -> Result<UnixStream, (Option<UnixStream>, Reason)> {
    let early = |reason: Reason| (None, reason);
    let (storage, folders, name) = parse(whose.shelf, path).map_err(early)?;
    open_window(root, storage).map_err(early)?;
    let own = own_folder(root, storage, whose, true).map_err(early)?;
    let mut space = Space { storage, left: 0 };
    space.take(&own, size.unwrap_or(1)).map_err(early)?;
    // One that a power cut left.
    let _ = sys::unlinkat(own.as_fd(), INCOMING, 0);
    let flags = libc::O_WRONLY | libc::O_CREAT | libc::O_EXCL | libc::O_NOFOLLOW | libc::O_CLOEXEC;
    let file = sys::openat(Some(own.as_fd()), INCOMING, flags, 0o644);
    let mut file = File::from(file.map_err(|error| early(why(&error)))?);
    let discard = |reason| {
        let _ = sys::unlinkat(own.as_fd(), INCOMING, 0);
        reason
    };
    let mut from = accept().map_err(|error| early(discard(why(&error))))?;
    let mut whole = || -> Result<(), Reason> {
        let io = |error: io::Error| why(&error);
        let (mut room, mut had, mut held, mut renewed) = (Vec::new(), 0, 0, Instant::now());
        space.left = 0;
        while let Some(part) = piece(&mut from, &mut room)? {
            space.take(&own, part.len() as u64)?;
            if renewed.elapsed() >= RENEW {
                open_window(root, storage)?;
                renewed = Instant::now();
            }
            file.write_all(part).map_err(io)?;
            had += part.len() as u64;
            held += part.len() as u64;
            if held >= SETTLE {
                file.sync_data().map_err(io)?;
                held = 0;
            }
        }
        if size.is_some_and(|size| size != had) || had == 0 {
            return Err("not_whole".into());
        }
        open_window(root, storage)?;
        file.sync_all().map_err(io)?;
        // The folders only now: a file that never came leaves none.
        let mut folder = own.try_clone().map_err(io)?;
        for next in &folders {
            folder = folder_in(&folder, next, true)?;
        }
        sys::renameat(own.as_fd(), INCOMING, folder.as_fd(), &name).map_err(io)
    };
    match whole() {
        Ok(()) => Ok(from),
        Err(reason) => Err((Some(from), discard(reason))),
    }
}

/// Every file below `folder`, one line each.
fn list(to: &mut impl Write, folder: &OwnedFd, below: &str, left: &mut usize) -> io::Result<()> {
    for name in sys::dir_names(folder.as_fd(), *left)? {
        let Some(text) = name.to_str().ok().filter(|text| !text.starts_with('.')) else {
            continue;
        };
        *left = left.saturating_sub(1);
        let meta = sys::fstatat(folder.as_fd(), &name, libc::AT_SYMLINK_NOFOLLOW)?;
        let place = format!("{below}/{text}");
        if meta.is_file() {
            let line = Listed {
                file: &place,
                size: meta.size,
            };
            serde_json::to_writer(&mut *to, &line)?;
            to.write_all(b"\n")?;
        } else if meta.is_dir() && place.matches('/').count() <= DEPTH_MAX {
            let inner = sys::open_beneath(folder.as_fd(), &name)?;
            list(to, &inner, &place, left)?;
        }
    }
    Ok(())
}

fn remove(root: &Root, own: Own, path: &str) -> Result<(), Reason> {
    let (storage, folders, name) = parse(own.shelf, path)?;
    open_window(root, storage)?;
    let mut way = vec![own_folder(root, storage, own, false)?];
    for next in &folders {
        let folder = folder_in(&way[way.len() - 1], next, false)?;
        way.push(folder);
    }
    sys::unlinkat(way[way.len() - 1].as_fd(), &name, 0).map_err(|error| why(&error))?;
    // Folders it leaves empty go too, the app's own stays.
    for (folder, name) in way.iter().zip(&folders).rev() {
        if sys::unlinkat(folder.as_fd(), name, libc::AT_REMOVEDIR).is_err() {
            break;
        }
    }
    Ok(())
}

fn say(stream: &UnixStream, result: Result<(), Reason>, storages: Option<Vec<Found>>) {
    let answer = Answer {
        ok: result.is_ok(),
        reason: result.err(),
        storages,
    };
    let sent = serde_json::to_string(&answer).map_err(io::Error::from);
    let sent = sent.and_then(|line| (&mut &*stream).write_all(format!("{line}\n").as_bytes()));
    // One that takes no answer is not listening any more.
    if sent.is_err() {
        let _ = stream.shutdown(std::net::Shutdown::Both);
    }
}

/// What to send after the answer to the question.
fn work(root: &Root, app: &CStr, ask: Ask, stream: &UnixStream) {
    match ask {
        Ask::Storages => say(stream, Ok(()), Some(storages(root))),
        Ask::Remove(shelf, path) => say(stream, remove(root, Own { shelf, app }, &path), None),
        Ask::List(shelf, name) => {
            let listed = storage_named(&name).and_then(|storage| {
                match own_folder(root, storage, Own { shelf, app }, false) {
                    // Nothing was added yet.
                    Err(reason) if reason == "no_such_file" => Ok((storage, None)),
                    folder => folder.map(|folder| (storage, Some(folder))),
                }
            });
            let (storage, folder) = match listed {
                Ok(listed) => listed,
                Err(reason) => return say(stream, Err(reason), None),
            };
            let Ok((mut to, theirs)) = UnixStream::pair() else {
                return say(stream, Err("busy".into()), None);
            };
            let _ = to.set_write_timeout(Some(STALLED));
            if sys::send_descriptor(stream.as_fd(), b"{\"ok\":true}\n", theirs.as_fd()).is_err() {
                return;
            }
            drop(theirs);
            let mut lines = io::BufWriter::new(&mut to);
            let mut left = ENTRIES_MAX;
            let done = folder.map_or(Ok(()), |f| list(&mut lines, &f, storage.name, &mut left));
            // Without its last line a list is not whole, and the app knows.
            if done.and_then(|()| lines.flush()).is_ok() && left > 0 {
                drop(lines);
                say(&to, Ok(()), None);
            }
        }
        Ask::Add(shelf, path, size) => {
            let accept = || {
                let (ours, theirs) = UnixStream::pair()?;
                ours.set_read_timeout(Some(STALLED))?;
                ours.set_write_timeout(Some(STALLED))?;
                sys::send_descriptor(stream.as_fd(), b"{\"ok\":true}\n", theirs.as_fd())?;
                Ok(ours)
            };
            match receive(root, Own { shelf, app }, (&path, size), accept) {
                Ok(from) => say(&from, Ok(()), None),
                Err((Some(from), reason)) => say(&from, Err(reason), None),
                Err((None, reason)) => say(stream, Err(reason), None),
            }
        }
    }
}

/// One thing at a time, on a thread of its own: a card that hangs must not keep Back or Power from
/// being heard.
pub struct Music {
    app: CString,
    permissions: Vec<Permission>,
    busy: Arc<AtomicBool>,
}

impl Music {
    /// None for an app that may add nothing.
    pub fn new(id: &str, permissions: Vec<Permission>) -> Option<Self> {
        let adds = [&MUSIC, &VIDEOS].iter().any(|s| s.open_to(&permissions));
        let app = CString::new(id).ok().filter(|_| adds)?;
        Some(Self {
            app,
            permissions,
            busy: Arc::default(),
        })
    }

    /// Do it and answer on `stream`; `Err`: nothing was started, the caller answers.
    pub fn start(&self, root: &Root, ask: Ask, stream: UnixStream) -> Result<(), Reason> {
        if !ask.open_to(&self.permissions) {
            return Err("not_allowed".into());
        }
        if self.busy.swap(true, Ordering::AcqRel) {
            return Err("busy".into());
        }
        let (root, app, busy) = (root.clone(), self.app.clone(), self.busy.clone());
        let started = std::thread::Builder::new()
            .name("app-music".into())
            .spawn(move || {
                let _free = Free(busy);
                work(&root, &app, ask, &stream);
            });
        started.map(drop).map_err(|_| {
            self.busy.store(false, Ordering::Release);
            "busy".into()
        })
    }

    /// The app is gone: close the card as soon as what it had begun is over. Nobody waits for it.
    pub fn end(self, root: &Root) {
        let root = root.clone();
        let _ = std::thread::Builder::new()
            .name("app-music-end".into())
            .spawn(move || {
                let until = Instant::now() + Duration::from_secs(5);
                while self.busy.load(Ordering::Acquire) && Instant::now() < until {
                    std::thread::sleep(Duration::from_millis(50));
                }
                if media::unwritable(&root) != Some("not_mounted") {
                    let _ = media::write_window(&root, HOLDER, 0, true);
                }
            });
    }
}

struct Free(Arc<AtomicBool>);

impl Drop for Free {
    fn drop(&mut self) {
        self.0.store(false, Ordering::Release);
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn only_music_with_plain_names_has_a_place() {
        let parse = |path: &str| super::parse(&MUSIC, path);
        let good = parse("sd/AC-DC/Back in Black/01 Hells Bells.FLAC").unwrap();
        assert_eq!((good.0.name, good.1.len()), ("sd", 2));
        assert_eq!(good.2.to_str().unwrap(), "01 Hells Bells.FLAC");
        assert_eq!(parse("internal/a.m3u8").unwrap().1.len(), 0);
        for (path, reason) in [
            ("sd", "bad_name"),
            ("usb/a.mp3", "no_such_storage"),
            ("sd/../a.mp3", "bad_name"),
            ("sd//a.mp3", "bad_name"),
            ("sd/a/.hidden.mp3", "bad_name"),
            ("sd/what?.mp3", "bad_name"),
            ("sd/a\n.mp3", "bad_name"),
            ("sd/a./b.mp3", "bad_name"),
            ("sd/1/2/3/4/5/6/a.mp3", "bad_name"),
            ("sd/manifest.json", "not_music"),
            ("sd/mp3", "not_music"),
            ("sd/a.mp4", "not_music"),
        ] {
            assert_eq!(parse(path).map(|_| ()).unwrap_err(), reason, "{path}");
        }
        let long = format!("sd/{}.mp3", "x".repeat(NAME_MAX));
        assert_eq!(parse(&long).map(|_| ()).unwrap_err(), "bad_name");
    }

    #[test]
    fn videos_bring_subtitles_and_pictures_and_no_songs() {
        for kind in ["mp4", "MKV", "srt", "jpg"] {
            let path = format!("sd/Home/Show/Season 1/E01.{kind}");
            assert!(parse(&VIDEOS, &path).is_ok(), "{path}");
        }
        for kind in ["mp3", "m3u8", "sh"] {
            let path = format!("sd/Home/Show/Season 1/E01.{kind}");
            assert_eq!(parse(&VIDEOS, &path).map(|_| ()).unwrap_err(), "not_video");
        }
    }
}

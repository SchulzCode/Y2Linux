//! Files for an app, by its permissions: those of the storages (`files`) and the listening history's
//! copy (`listening`). The session opens them, read only, and passes the descriptor. The app itself can't
//! enter these places, so what it gets is decided here alone.
// SPDX-License-Identifier: GPL-2.0-only
use super::Reason;
use std::{
    ffi::CString,
    fs::File,
    os::{
        fd::{AsFd, OwnedFd},
        unix::net::UnixStream,
    },
    sync::{
        atomic::{AtomicBool, Ordering},
        Arc,
    },
};
use y2p_contract::programs::LISTENING;
use y2p_core::{sys, Root};

/// The first part of a name an app asks for, and where that storage is.
const STORAGES: [(&str, &str); 2] = [("internal", "/media/internal/music"), ("sd", "/media/sd")];

/// The file or folder `name` ("sd/Books/a.txt"; "sd" alone: the card itself).
fn open(root: &Root, name: &str) -> Result<OwnedFd, Reason> {
    let (storage, rest) = name.split_once('/').unwrap_or((name, ""));
    let place = STORAGES.iter().find(|(known, _)| *known == storage);
    let (_, place) = place.ok_or("no_such_storage")?;
    let folder = File::open(root.path(place)).map_err(|_| "no_such_storage")?;
    let rest = if rest.is_empty() { "." } else { rest };
    let rest = CString::new(rest).map_err(|_| "no_such_file")?;
    let found = sys::open_beneath(folder.as_fd(), &rest).map_err(|_| "no_such_file")?;
    let kind = sys::fstat(found.as_fd()).map_err(|_| "no_such_file")?;
    if !(kind.is_dir() || kind.is_file()) {
        return Err("no_such_file".into());
    }
    Ok(found)
}

/// What an app asks to read.
pub enum Wanted {
    /// A file or folder of a storage, by its name there.
    Stored(String),
    Listening,
}

impl Wanted {
    fn open(&self, root: &Root) -> Result<OwnedFd, Reason> {
        match self {
            Self::Stored(name) => open(root, name),
            Self::Listening => history(root),
        }
    }
}

fn history(root: &Root) -> Result<OwnedFd, Reason> {
    let (folder, name) = LISTENING.rsplit_once('/').ok_or("no_history")?;
    let name = CString::new(name).map_err(|_| "no_history")?;
    let folder = File::open(root.path(folder)).map_err(|_| "no_history")?;
    let found = sys::open_beneath(folder.as_fd(), &name).map_err(|_| "no_history")?;
    let whole = sys::fstat(found.as_fd()).is_ok_and(|kind| kind.is_file());
    Ok(whole.then_some(found).ok_or("no_history")?)
}

/// Answers one request at a time on a thread of its own: a card that hangs must not keep Back or
/// Power from being heard.
#[derive(Default)]
pub struct Files {
    busy: Arc<AtomicBool>,
}

impl Files {
    /// Open what is `wanted` and answer on `stream`; `Err`: nothing was started, the caller answers.
    pub fn send(&self, root: &Root, wanted: Wanted, stream: UnixStream) -> Result<(), Reason> {
        if self.busy.swap(true, Ordering::AcqRel) {
            return Err("busy".into());
        }
        let (root, busy) = (root.clone(), self.busy.clone());
        let work = move || {
            let found = wanted.open(&root);
            // Free before the answer: the app may ask for the next file as soon as it has this one.
            // Answering can't hang, the connection doesn't block.
            busy.store(false, Ordering::Release);
            let sent = match found {
                Ok(file) => {
                    sys::send_descriptor(stream.as_fd(), b"{\"ok\":true}\n", file.as_fd()).is_ok()
                }
                Err(reason) => {
                    let line = format!("{{\"ok\":false,\"reason\":\"{reason}\"}}\n");
                    sys::write(stream.as_fd(), line.as_bytes()).is_ok()
                }
            };
            // One that takes no answer is not listening any more.
            if !sent {
                let _ = stream.shutdown(std::net::Shutdown::Both);
            }
        };
        let started = std::thread::Builder::new()
            .name("app-files".into())
            .spawn(work);
        started.map(drop).map_err(|_| {
            self.busy.store(false, Ordering::Release);
            "busy".into()
        })
    }
}

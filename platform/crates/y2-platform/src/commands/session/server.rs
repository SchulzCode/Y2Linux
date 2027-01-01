//! The session's socket (`/run/y2/session.sock`), JSON lines both ways:
//!
//! - the program in front keeps a connection and says `ready`, `screen_is_off` and `keep_awake`; it is
//!   told `screen_off` and `screen_on` (its end is SIGTERM), and `menu` when it has every button, which
//!   it answers with `menu_taken`;
//! - `y2-platform app` and any program ask `open`, `close` and `home`, answered `{"ok": …}`;
//! - an isolated app has a socket of its own (`/run/y2-app/session.sock`): the first line's requests,
//!   `close`, and `file`, `listening`, `music_…`, `sound` and `volume` by its permissions, answered;
//!   nothing about other programs or the player;
//! - sleep and the update health check ask `status`, `sleep_prepare` and `sleep_restore` in the form
//!   Reborn's control socket has (`{"version", "id", "command": {"op"}}`).
// SPDX-License-Identifier: GPL-2.0-only
use super::{music, sandbox};
use crate::{
    commands::power::{published::PowerState, unix},
    reply::{At, Failure},
};
use serde::{Deserialize, Serialize};
use serde_json::{json, Value};
use std::{
    io::{ErrorKind, Read, Write},
    os::{
        fd::{AsFd, BorrowedFd},
        unix::{
            fs::FileTypeExt,
            net::{UnixListener, UnixStream},
        },
    },
};
use y2p_core::{sys, Root};

pub const SOCKET: &str = "/run/y2/session.sock";
pub const APP_SOCKET: &str = "/run/y2-app/session.sock";
pub const LINE_LIMIT: usize = 4096;
const CLIENTS: usize = 8;
/// An app's connections, apart: it can't keep the platform's requests out.
const APP_CLIENTS: usize = 4;
/// Requests an app may have waiting at once.
const APP_WAITING: usize = 16;

/// The answer to `open`, `close` and `home`.
#[derive(Debug, Serialize, Deserialize)]
pub struct Answer {
    pub ok: bool,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub reason: Option<String>,
}

/// Percent at which the home's Battery Saver turns on by itself too.
const LOW: i64 = 15;

/// The answer to `battery`.
#[derive(Debug, Serialize)]
pub struct Battery {
    ok: bool,
    /// 0 to 100, as the home shows it; none while it isn't known.
    percent: Option<i64>,
    charging: bool,
}

impl Battery {
    /// So low that nothing but the owner keeps the screen on.
    pub fn is_low(&self) -> bool {
        !self.charging && self.percent.is_some_and(|percent| percent <= LOW)
    }

    pub fn read(root: &Root) -> Self {
        let state = PowerState::read(root);
        let reading = state.battery.reading();
        Self {
            ok: true,
            percent: reading.percent,
            charging: reading.charging,
        }
    }
}

#[derive(Debug, PartialEq)]
pub enum Request {
    Ready,
    ScreenIsOff,
    MenuTaken,
    KeepAwake(bool),
    /// It is watched without a button: the screen stays on.
    KeepLit(bool),
    Open(String),
    Close,
    /// To the home; with an id, the one the owner chose just now.
    Home(Option<String>),
    /// A file or folder of a storage, to read.
    File(String),
    /// The songs there are and what was played, to read.
    Listening,
    /// The app's own folders of music and videos.
    Music(music::Ask),
    /// The output on, at the app's volume.
    Sound,
    SoundOff,
    Volume(i32),
    /// How full the battery is.
    Battery,
    /// A platform request with its id, to answer with [`Server::result`].
    Status(Value),
    SleepPrepare(Value),
    SleepRestore {
        id: Value,
        dark: bool,
    },
    Unknown,
}

#[derive(Deserialize)]
struct Line {
    #[serde(default)]
    op: String,
    #[serde(default)]
    id: Value,
    #[serde(default)]
    on: bool,
    #[serde(default)]
    path: String,
    /// How large the file at `path` will be, when the app knows.
    size: Option<u64>,
    #[serde(default)]
    change: i32,
    command: Option<Command>,
}

#[derive(Deserialize)]
struct Command {
    op: String,
    #[serde(default)]
    dark: bool,
}

impl Request {
    fn read(line: &[u8]) -> Request {
        let Ok(line) = serde_json::from_slice::<Line>(line) else {
            return Request::Unknown;
        };
        if let Some(command) = line.command {
            return match command.op.as_str() {
                "status" => Request::Status(line.id),
                "sleep_prepare" => Request::SleepPrepare(line.id),
                "sleep_restore" => Request::SleepRestore {
                    id: line.id,
                    dark: command.dark,
                },
                _ => Request::Unknown,
            };
        }
        match (line.op.as_str(), line.id) {
            ("ready", _) => Request::Ready,
            ("screen_is_off", _) => Request::ScreenIsOff,
            ("menu_taken", _) => Request::MenuTaken,
            ("keep_awake", _) => Request::KeepAwake(line.on),
            ("keep_lit", _) => Request::KeepLit(line.on),
            ("open", Value::String(id)) => Request::Open(id),
            ("close", _) => Request::Close,
            ("home", Value::String(id)) => Request::Home(Some(id)),
            ("home", _) => Request::Home(None),
            ("file", _) => Request::File(line.path),
            ("listening", _) => Request::Listening,
            ("music_storages", _) => Request::Music(music::Ask::Storages),
            ("music_add", _) => {
                Request::Music(music::Ask::Add(&music::MUSIC, line.path, line.size))
            }
            ("music_list", _) => Request::Music(music::Ask::List(&music::MUSIC, line.path)),
            ("music_remove", _) => Request::Music(music::Ask::Remove(&music::MUSIC, line.path)),
            ("video_add", _) => {
                Request::Music(music::Ask::Add(&music::VIDEOS, line.path, line.size))
            }
            ("video_list", _) => Request::Music(music::Ask::List(&music::VIDEOS, line.path)),
            ("video_remove", _) => Request::Music(music::Ask::Remove(&music::VIDEOS, line.path)),
            ("battery", _) => Request::Battery,
            ("sound", _) => Request::Sound,
            ("sound_off", _) => Request::SoundOff,
            ("volume", _) => Request::Volume(line.change),
            _ => Request::Unknown,
        }
    }

    /// Whether only the program in front may say it.
    pub fn only_from_program(&self) -> bool {
        matches!(
            self,
            Request::Ready
                | Request::ScreenIsOff
                | Request::MenuTaken
                | Request::KeepAwake(_)
                | Request::KeepLit(_)
        )
    }

    /// Whether an isolated app may ask it at all.
    pub fn open_to_apps(&self) -> bool {
        match self {
            Request::File(_)
            | Request::Listening
            | Request::Music(_)
            | Request::Sound
            | Request::SoundOff
            | Request::Volume(_)
            | Request::Battery
            | Request::Close => true,
            Request::Open(_)
            | Request::Home(_)
            | Request::Status(_)
            | Request::SleepPrepare(_)
            | Request::SleepRestore { .. }
            | Request::Unknown => false,
            Request::Ready
            | Request::ScreenIsOff
            | Request::MenuTaken
            | Request::KeepAwake(_)
            | Request::KeepLit(_) => true,
        }
    }
}

struct Client {
    key: u64,
    stream: UnixStream,
    input: Vec<u8>,
    /// The peer's process.
    pid: i64,
    /// It came over the app's socket.
    app: bool,
}

pub struct Server {
    listener: UnixListener,
    apps: UnixListener,
    /// The user of the isolated app in front.
    app_user: Option<u32>,
    clients: Vec<Client>,
    next: u64,
}

/// A request and who made it.
pub struct Asked {
    pub client: u64,
    pub pid: i64,
    /// Asked over the app's socket, which only takes an app's requests.
    pub app: bool,
    pub request: Request,
}

fn listener(root: &Root, path: &str) -> Result<UnixListener, Failure> {
    let path = root.path(path);
    if let Ok(meta) = std::fs::symlink_metadata(&path) {
        if !meta.file_type().is_socket() {
            return Err(Failure::value("unsafe_session_socket_path"));
        }
        std::fs::remove_file(&path).at(&path)?;
    }
    unix::listen(&path)
}

impl Server {
    pub fn listen(root: &Root) -> Result<Self, Failure> {
        let runtime = root.path(sandbox::RUNTIME);
        std::fs::create_dir_all(&runtime).at(&runtime)?;
        sandbox::mode(&runtime, 0o755)?;
        let apps = listener(root, APP_SOCKET)?;
        let path = root.path(APP_SOCKET);
        sandbox::give(root, &path, None, Some(sandbox::SCREEN))?;
        sandbox::mode(&path, 0o660)?;
        Ok(Self {
            listener: listener(root, SOCKET)?,
            apps,
            app_user: None,
            clients: Vec::new(),
            next: 0,
        })
    }

    pub fn fds(&self) -> impl Iterator<Item = BorrowedFd<'_>> {
        let listeners = [self.listener.as_fd(), self.apps.as_fd()].into_iter();
        listeners.chain(self.clients.iter().map(|c| c.stream.as_fd()))
    }

    /// The isolated app that comes to the front (its user), or none any more.
    pub fn expect_app(&mut self, user: Option<u32>) {
        self.app_user = user;
        self.clients.retain(|client| !client.app);
    }

    fn accept(&mut self) {
        // Its own user only: root on the player.
        let own = sys::own_uid().ok();
        self.accept_from(false, own, CLIENTS);
        self.accept_from(true, self.app_user, APP_CLIENTS);
    }

    fn accept_from(&mut self, app: bool, user: Option<u32>, most: usize) {
        loop {
            let listener = if app { &self.apps } else { &self.listener };
            let Ok((stream, _)) = listener.accept() else {
                return;
            };
            let peer = sys::peer_credentials(stream.as_fd()).ok();
            let Some((pid, _)) = peer.filter(|(_, uid)| user == Some(*uid)) else {
                continue;
            };
            let waiting = self.clients.iter().filter(|c| c.app == app).count();
            if waiting >= most || stream.set_nonblocking(true).is_err() {
                continue;
            }
            self.next += 1;
            self.clients.push(Client {
                key: self.next,
                stream,
                input: Vec::new(),
                pid: i64::from(pid),
                app,
            });
        }
    }

    /// Everything asked since the last call. A client that closed or talks too much is dropped.
    pub fn read(&mut self) -> Vec<Asked> {
        self.accept();
        let mut asked = Vec::new();
        self.clients.retain_mut(|client| {
            let mut block = [0u8; 1024];
            let open = loop {
                match client.stream.read(&mut block) {
                    Ok(0) => break false,
                    Ok(n) => client.input.extend_from_slice(&block[..n]),
                    Err(e) if e.kind() == ErrorKind::Interrupted => {}
                    Err(e) => break e.kind() == ErrorKind::WouldBlock,
                }
                if client.input.len() > LINE_LIMIT {
                    return false;
                }
            };
            let lines = client.input.iter().filter(|b| **b == b'\n').count();
            if client.app && lines > APP_WAITING {
                return false;
            }
            while let Some(end) = client.input.iter().position(|b| *b == b'\n') {
                let line: Vec<u8> = client.input.drain(..=end).collect();
                asked.push(Asked {
                    client: client.key,
                    pid: client.pid,
                    app: client.app,
                    request: Request::read(&line),
                });
            }
            open
        });
        asked
    }

    fn send(&mut self, wanted: impl Fn(&Client) -> bool, line: &str) {
        let line = format!("{line}\n");
        // A few bytes into an empty socket buffer: one that does not take them is not listening.
        self.clients
            .retain_mut(|c| !wanted(c) || c.stream.write_all(line.as_bytes()).is_ok());
    }

    /// Tell every connection of the program `owns` accepts.
    pub fn tell(&mut self, owns: impl Fn(i64) -> bool, event: &str) {
        self.send(|c| owns(c.pid), &json!({"event": event}).to_string());
    }

    pub fn answer(&mut self, client: u64, result: Result<(), String>) {
        let answer = Answer {
            ok: result.is_ok(),
            reason: result.err(),
        };
        if let Ok(line) = serde_json::to_string(&answer) {
            self.send(|c| c.key == client, &line);
        }
    }

    /// An answer with more to say.
    pub fn say(&mut self, client: u64, answer: &impl Serialize) {
        if let Ok(line) = serde_json::to_string(answer) {
            self.send(|c| c.key == client, &line);
        }
    }

    /// A second handle on a client's connection, for an answer from another thread.
    pub fn connection(&self, client: u64) -> Option<UnixStream> {
        let client = self.clients.iter().find(|c| c.key == client)?;
        client.stream.try_clone().ok()
    }

    /// The answer to a platform request.
    pub fn result(&mut self, client: u64, id: &Value, result: Result<Value, &str>) {
        let line = match result {
            Ok(result) => json!({"version": 1, "id": id, "ok": true, "result": result}),
            Err(error) => json!({"version": 1, "id": id, "ok": false, "error": error}),
        };
        self.send(|c| c.key == client, &line.to_string());
    }

    /// Drop the connections of a program that ended.
    pub fn forget(&mut self, owns: impl Fn(i64) -> bool) {
        self.clients.retain(|c| !owns(c.pid));
    }
}

use std::{
    env,
    fs::File,
    io::{self, BufRead, BufReader, Read, Write},
    net::Shutdown,
    os::unix::net::UnixStream,
    path::PathBuf,
    thread,
    time::{Duration, Instant},
};
use y2p_contract::media_sdk::{
    valid_id, Command, Error, Outcome, Request, Response, State, MAX_HEADER, VERSION,
};

type Result<T> = std::result::Result<T, Box<dyn std::error::Error>>;
const DEFAULT_SOCKET: &str = "/run/y2-media-sdk/media.sock";

pub fn run() -> Result<()> {
    let args: Vec<_> = env::args_os().skip(1).collect();
    let [file, id] = args.as_slice() else {
        return Err("usage: y2-media-import-example FILE.mp4 IMPORT_ID".into());
    };
    let id = id
        .to_str()
        .filter(|id| valid_id(id))
        .ok_or("invalid import ID")?;
    let socket =
        env::var_os("Y2_MEDIA_SOCKET").map_or_else(|| DEFAULT_SOCKET.into(), PathBuf::from);
    let mut file = File::open(file)?;
    let metadata = file.metadata()?;
    if !metadata.is_file() {
        return Err("an ordinary completed MP4 file is required".into());
    }
    let bytes = metadata.len();
    let Outcome::Formats { max_bytes, .. } = call(&socket, Command::Formats {}, None)? else {
        return Err("media service did not report formats".into());
    };
    if !(1..=max_bytes).contains(&bytes) {
        return Err(format!("input must be 1 to {max_bytes} bytes").into());
    }
    let command = Command::Import {
        id: id.into(),
        bytes,
    };
    let outcome = call(&socket, command, Some((&mut file, bytes)))?;
    if outcome != Outcome::Imported {
        return Err(format!("import failed: {outcome:?}").into());
    }
    println!("Imported {id}. Waiting for Reborn to index it.");
    wait_for_index(&socket, id)?;
    println!("{id} is available on Reborn's Videos shelf.");
    Ok(())
}

fn call(
    path: &std::path::Path,
    command: Command,
    file: Option<(&mut File, u64)>,
) -> Result<Outcome> {
    let mut socket = UnixStream::connect(path)?;
    let timeout = Duration::from_secs(if file.is_some() { 70 } else { 5 });
    socket.set_read_timeout(Some(timeout))?;
    socket.set_write_timeout(Some(timeout))?;
    serde_json::to_writer(
        &socket,
        &Request {
            version: VERSION,
            command,
        },
    )?;
    socket.write_all(b"\n")?;
    if let Some((file, length)) = file {
        if io::copy(&mut file.take(length), &mut socket)? != length {
            return Err("input shrank during import".into());
        }
    }
    socket.shutdown(Shutdown::Write)?;
    let mut header = Vec::new();
    BufReader::new(&socket)
        .take(MAX_HEADER + 1)
        .read_until(b'\n', &mut header)?;
    if header.len() as u64 > MAX_HEADER || header.last() != Some(&b'\n') {
        return Err("invalid media SDK response framing".into());
    }
    let response: Response = serde_json::from_slice(&header)?;
    if response.version != VERSION {
        return Err("unsupported media SDK response version".into());
    }
    Ok(response.result)
}

fn wait_for_index(socket: &std::path::Path, id: &str) -> Result<()> {
    let until = Instant::now() + Duration::from_secs(60);
    let mut scan_queued = false;
    while Instant::now() < until {
        if !scan_queued {
            match call(socket, Command::Rescan {}, None)? {
                Outcome::RescanQueued => scan_queued = true,
                Outcome::Error { code: Error::Busy } => (),
                outcome => return Err(format!("scan failed: {outcome:?}").into()),
            }
        }
        match call(socket, Command::Status { id: id.into() }, None)? {
            Outcome::ImportStatus {
                state: State::Indexed,
            } => return Ok(()),
            Outcome::ImportStatus {
                state: State::Pending,
            } => (),
            outcome => return Err(format!("indexing failed: {outcome:?}").into()),
        }
        thread::sleep(Duration::from_secs(1));
    }
    Err("library indexing did not finish in 60 seconds; the import still exists".into())
}

//! Wire contract for the optional, local media import service.
// SPDX-License-Identifier: MIT
use serde::{Deserialize, Serialize};

pub const VERSION: u8 = 1;
pub const MAX_HEADER: u64 = 1024;
pub const MAX_FILE_BYTES: u64 = 64 * 1024 * 1024;
pub const MAX_ID_BYTES: usize = 48;

#[derive(Debug, Serialize, Deserialize)]
#[serde(deny_unknown_fields)]
pub struct Request {
    pub version: u8,
    pub command: Command,
}

#[derive(Debug, Serialize, Deserialize)]
#[serde(tag = "op", rename_all = "snake_case", deny_unknown_fields)]
pub enum Command {
    Formats {},
    Import { id: String, bytes: u64 },
    Rescan {},
    Status { id: String },
}

/// IDs are scoped to the caller's effective Unix UID. They are not file paths.
pub fn valid_id(id: &str) -> bool {
    let mut bytes = id.bytes();
    id.len() <= MAX_ID_BYTES
        && bytes
            .next()
            .is_some_and(|b| b.is_ascii_lowercase() || b.is_ascii_digit())
        && bytes.all(|b| b.is_ascii_lowercase() || b.is_ascii_digit() || b"-_".contains(&b))
}

#[derive(Clone, Copy, Debug, Eq, PartialEq, Serialize, Deserialize)]
#[serde(rename_all = "snake_case")]
pub enum State {
    Missing,
    Pending,
    Indexed,
}

#[derive(Clone, Copy, Debug, Eq, PartialEq, Serialize, Deserialize)]
#[serde(rename_all = "snake_case")]
pub enum Error {
    UnsupportedVersion,
    InvalidRequest,
    InvalidId,
    InvalidLength,
    Incomplete,
    UnsupportedMedia,
    Exists,
    StorageUnavailable,
    StorageFull,
    Busy,
    PlayerUnavailable,
    Io,
}

#[derive(Debug, Eq, PartialEq, Serialize, Deserialize)]
pub struct Response {
    pub version: u8,
    pub result: Outcome,
}

#[derive(Debug, Eq, PartialEq, Serialize, Deserialize)]
#[serde(tag = "status", rename_all = "snake_case")]
pub enum Outcome {
    Formats {
        formats: Vec<Format>,
        max_bytes: u64,
    },
    Imported,
    RescanQueued,
    ImportStatus {
        state: State,
    },
    Error {
        code: Error,
    },
}

#[derive(Debug, Eq, PartialEq, Serialize, Deserialize)]
#[serde(rename_all = "snake_case")]
pub enum Format {
    Mp4H264Aac,
}

impl Response {
    pub fn new(result: Result<Outcome, Error>) -> Self {
        Self {
            version: VERSION,
            result: result.unwrap_or_else(|code| Outcome::Error { code }),
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn public_requests_are_strict_and_responses_are_versioned() {
        let req = br#"{"version":1,"command":{"op":"import","id":"intro","bytes":17}}"#;
        let request: Request = serde_json::from_slice(req).unwrap();
        assert_eq!(request.version, VERSION);
        assert!(matches!(request.command, Command::Import { id, bytes: 17 } if id == "intro"));
        let invalid = br#"{"version":1,"command":{"op":"status","id":"intro","path":"/"}} "#;
        assert!(serde_json::from_slice::<Request>(invalid).is_err());
        for op in ["formats", "rescan"] {
            let input = format!(r#"{{"version":1,"command":{{"op":"{op}","path":"/"}}}}"#);
            assert!(serde_json::from_str::<Request>(&input).is_err());
        }
        let response = Response::new(Ok(Outcome::ImportStatus {
            state: State::Indexed,
        }));
        let encoded = serde_json::to_string(&response).unwrap();
        assert_eq!(
            encoded,
            r#"{"version":1,"result":{"status":"import_status","state":"indexed"}}"#
        );
    }

    #[test]
    fn identifiers_are_single_ascii_components() {
        for id in ["intro", "0", "mine-2_x"] {
            assert!(valid_id(id));
        }
        for id in ["", ".", "..", "a/b", "a\\b", "-a", "A", "a.mp4", "a\n"] {
            assert!(!valid_id(id));
        }
        assert!(!valid_id(&"a".repeat(MAX_ID_BYTES + 1)));
    }
}

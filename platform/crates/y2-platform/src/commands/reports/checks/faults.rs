//! The triggers that read the player's own fault records: programs and services that ended badly, a
//! start that failed, the home's incidents, headsets that drop out and Wi-Fi that does not come back.
// SPDX-License-Identifier: GPL-2.0-only
use super::{changed, read_as, release, Failure, Fired, Reports};
use crate::commands::journal;
use regex::Regex;
use serde::{de::DeserializeOwned, Deserialize};
use std::sync::OnceLock;
use y2p_contract::reports::Incident;
use y2p_core::{lenient, Root};

const INCIDENT: &str = "/data/logs/session/incident-last.json";
const BLUETOOTH: &str = "/data/system/platform/bluetooth-journal.jsonl";
const WIFI: &str = "/data/system/platform/wifi-journal.jsonl";
/// Links lost to the radio in one start before it is a fault: one or two are a walk out of range.
const LINKS_LOST: usize = 4;
/// Tries at a network that is in range, or that refuses the player, before it is a fault.
const WIFI_TRIES: usize = 3;

/// A journal's rows as `T`, oldest first (a line that does not read is left out).
fn rows<T: DeserializeOwned>(root: &Root, name: &str) -> Vec<T> {
    root.read_limited(name, 1 << 20)
        .unwrap_or_default()
        .lines()
        .filter_map(|line| serde_json::from_str(line).ok())
        .collect()
}

/// A bad end of a program (`journal::EXITS`) or of a service (platform-supervise).
#[derive(Deserialize, Default, Clone)]
#[serde(default)]
struct Exit {
    #[serde(deserialize_with = "lenient::text")]
    boot_id: Option<String>,
    #[serde(deserialize_with = "lenient::text")]
    program: Option<String>,
    #[serde(deserialize_with = "lenient::text")]
    service: Option<String>,
    #[serde(deserialize_with = "lenient::text")]
    reason: Option<String>,
    #[serde(deserialize_with = "lenient::or_none")]
    status: Option<i64>,
}

impl Exit {
    fn told(&self) -> String {
        let name = match (&self.program, &self.service) {
            (Some(program), _) => program.clone(),
            (_, Some(service)) => format!("service {service}"),
            _ => "unknown".into(),
        };
        let reason = self.reason.as_deref().unwrap_or("exited");
        match self.status {
            Some(status) => format!("{name} {reason} {status}"),
            None => format!("{name} {reason}"),
        }
    }
}

/// A program or a service that ended badly: once for each way of ending in a release.
pub(super) fn program_failure(root: &Root, value: &mut Reports) -> Result<Fired, Failure> {
    let mut told = Vec::new();
    let services = root
        .glob("/data/logs/session/service-*-exits.jsonl")
        .iter()
        .map(|path| super::rel(root, path))
        .collect::<Vec<_>>();
    for name in std::iter::once(journal::EXITS).chain(services.iter().map(String::as_str)) {
        let Some(exit) = rows::<Exit>(root, name).pop() else {
            continue;
        };
        let what = exit.told();
        // One mark a file: a program that alternates between two ends is not news at each.
        if changed(
            value,
            &format!("exit:{name}"),
            format!("{}:{what}", release(root)),
        )? {
            let earlier = exit.boot_id != root.boot_id();
            told.push(if earlier {
                format!("{what} (previous start)")
            } else {
                what
            });
        }
    }
    Ok((!told.is_empty()).then(|| ("program_failure".into(), told.join(", "))))
}

/// The start before this one ended in the rescue (its code, as the start screen showed it): only the
/// line it left in the retained memory tells.
pub(super) fn start_failure(
    root: &Root,
    value: &mut Reports,
    boot: &str,
) -> Result<Fired, Failure> {
    static RESCUE: OnceLock<Regex> = OnceLock::new();
    let rescue = super::lazy(&RESCUE, r"(?m)\brescue ([a-z][0-9]) ([^\r\n]{0,120})");
    for path in root.glob("/sys/fs/pstore/pmsg*") {
        let text = root
            .read_limited(&super::rel(root, &path), 1 << 20)
            .unwrap_or_default();
        let Some(found) = rescue.captures_iter(&text).last() else {
            continue;
        };
        if changed(value, "rescue", boot.to_owned())? {
            return Ok(Some((
                "start_failure".into(),
                format!("{} {}", &found[1], found[2].trim()),
            )));
        }
    }
    Ok(None)
}

/// An incident the home wrote down with what surrounded it (sound that broke off).
pub(super) fn incident(root: &Root, value: &mut Reports, boot: &str) -> Result<Fired, Failure> {
    let incident: Incident = read_as(super::json_dict(root, INCIDENT));
    if incident.kind != "audio_dropout" || incident.boot_id != boot {
        return Ok(None);
    }
    if !changed(value, "audio_dropout", release(root))? {
        return Ok(None);
    }
    Ok(Some(("audio_dropout".into(), incident.detail)))
}

/// The Bluetooth journal's fields the trigger reads.
#[derive(Deserialize, Default)]
#[serde(default)]
struct Link {
    event: String,
    monotonic_s: f64,
    #[serde(deserialize_with = "lenient::text")]
    bluez_reason: Option<String>,
}

/// A headset whose link the radio lost again and again in this start.
pub(super) fn bluetooth_failure(root: &Root, value: &mut Reports) -> Result<Fired, Failure> {
    // The rows carry no boot: this start's are the last ones whose clock only rises.
    let mut later = root.clock().monotonic();
    let lost = rows::<Link>(root, BLUETOOTH)
        .iter()
        .rev()
        .take_while(|row| {
            let ours = row.monotonic_s <= later;
            later = row.monotonic_s;
            ours
        })
        .filter(|row| {
            row.event == "peer_disconnected"
                && row
                    .bluez_reason
                    .as_deref()
                    .is_some_and(|reason| reason.ends_with(".Timeout"))
        })
        .count();
    if lost < LINKS_LOST || !changed(value, "bluetooth_lost", release(root))? {
        return Ok(None);
    }
    Ok(Some((
        "bluetooth_failure".into(),
        format!("link lost {lost} times in this start"),
    )))
}

/// The Wi-Fi journal's fields the trigger reads.
#[derive(Deserialize, Default)]
#[serde(default)]
struct Try {
    event: String,
    #[serde(deserialize_with = "lenient::text")]
    boot_id: Option<String>,
    #[serde(deserialize_with = "lenient::or_default")]
    in_range: i64,
    #[serde(deserialize_with = "lenient::or_default")]
    events: Counted,
}

#[derive(Deserialize, Default)]
#[serde(default)]
struct Counted {
    #[serde(deserialize_with = "lenient::entries")]
    counts: std::collections::BTreeMap<String, i64>,
}

/// Wi-Fi that does not come back although its network is there: the platform's own repairs since the
/// last one that worked. A network out of range is no fault.
pub(super) fn wifi_failure(root: &Root, value: &mut Reports, boot: &str) -> Result<Fired, Failure> {
    let tries = rows::<Try>(root, WIFI)
        .iter()
        .rev()
        .take_while(|row| row.boot_id.as_deref() == Some(boot) && row.event != "wifi_recovered")
        .filter(|row| {
            row.in_range > 0
                || row
                    .events
                    .counts
                    .get("ASSOC-REJECT")
                    .is_some_and(|rejects| *rejects > 0)
        })
        .count();
    if boot.is_empty() || tries < WIFI_TRIES || !changed(value, "wifi_stuck", release(root))? {
        return Ok(None);
    }
    Ok(Some((
        "wifi_failure".into(),
        format!("{tries} repairs without a connection"),
    )))
}

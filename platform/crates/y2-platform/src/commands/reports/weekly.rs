//! The weekly health summary (docs/design/error-reports.md): a few numbers from players that said yes to
//! it, so a release can be compared with the one before on players where nothing failed too. Its own
//! switch, off until the owner turns it on; no log line, no name, not even an app's.
// SPDX-License-Identifier: GPL-2.0-only
use super::{
    checks,
    state::{self, Reports},
    upload,
};
use crate::commands::journal;
use crate::reply::Failure;
use serde::{Deserialize, Serialize};
use std::collections::BTreeMap;
use y2p_core::root::Root;

const WEEK_S: f64 = 7.0 * 86400.0;
/// After an answer that was not a yes, the next try.
const RETRY_S: f64 = 86400.0;
const ENERGY: &str = "/data/system/platform/energy.json";
const WIFI: &str = "/data/system/platform/wifi-journal.jsonl";

/// What the power daemon counted: hours and charge per state.
#[derive(Serialize, Deserialize, Clone, Debug, Default, PartialEq)]
#[serde(default)]
struct Energy {
    since: f64,
    seconds: BTreeMap<String, f64>,
    gauge_mah: BTreeMap<String, f64>,
}

/// The summary as sent. Counts and codes only.
#[derive(Serialize, Clone, Debug, Default, PartialEq)]
pub struct Summary {
    schema: u8,
    release: String,
    energy: Energy,
    /// Bad ends of programs in the week, by reason.
    program_exits: BTreeMap<String, u64>,
    /// USB failures and Wi-Fi repairs in the week, by event.
    usb: BTreeMap<String, u64>,
    wifi: BTreeMap<String, u64>,
    /// Evidence that never became a report, by reason.
    lost: BTreeMap<String, u64>,
}

/// A journal row, as far as it counts.
#[derive(Deserialize, Default)]
#[serde(default)]
struct Row {
    event: String,
    reason: Option<String>,
    wall_time: f64,
}

/// A journal's rows since `from`, counted by `key`; a word only, whatever a row says.
fn counted(root: &Root, name: &str, from: f64, key: fn(Row) -> String) -> BTreeMap<String, u64> {
    let mut counts = BTreeMap::new();
    for line in root.read_limited(name, 1 << 20).unwrap_or_default().lines() {
        let row: Row = serde_json::from_str(line).unwrap_or_default();
        if row.wall_time < from {
            continue;
        }
        let word = key(row);
        let plain = word.bytes().all(|b| b.is_ascii_lowercase() || b == b'_');
        if plain && !word.is_empty() && word.len() <= 40 {
            *counts.entry(word).or_insert(0) += 1;
        }
    }
    counts
}

fn summary(root: &Root, reports: &Reports, now: f64) -> Summary {
    let from = now - WEEK_S;
    let energy = root.read_limited(ENERGY, 1 << 20).unwrap_or_default();
    Summary {
        schema: 1,
        release: checks::release(root),
        energy: serde_json::from_str(&energy).unwrap_or_default(),
        program_exits: counted(root, journal::EXITS, from, |r| r.reason.unwrap_or_default()),
        usb: counted(root, journal::USB, from, |r| r.event),
        wifi: counted(root, WIFI, from, |r| r.event),
        lost: reports.lost.clone(),
    }
}

/// `report weekly-on|weekly-off`.
pub fn set(root: &Root, on: bool) -> Result<serde_json::Value, Failure> {
    let mut reports = Reports::load(root);
    if on && !reports.enabled() {
        return Err(Failure::value("not_enabled"));
    }
    reports.weekly = Some(on);
    reports.weekly_next = 0.0;
    reports.save(root)?;
    state::status(root)
}

/// Send the summary when a week has passed; what became of it, or None when it was not its time.
pub fn send_due(root: &Root, now: f64) -> Result<Option<&'static str>, Failure> {
    let reports = Reports::load(root);
    // A clock set back must not put the next one off for years.
    let waits = reports.weekly_next > now && reports.weekly_next - now <= WEEK_S;
    if reports.weekly != Some(true) || !reports.enabled() || waits {
        return Ok(None);
    }
    if upload::blocked(root)?.is_some() {
        return Ok(None);
    }
    let (Some(key), Some(install)) = (state::upload_key(root), reports.install_id.clone()) else {
        return Ok(None);
    };
    let body = serde_json::to_vec(&summary(root, &reports, now)).unwrap_or_default();
    let status = upload::post_weekly(root, &body, &install, &key);
    let (after, became) = match status {
        Some(200 | 201) => (WEEK_S, "sent"),
        // A receiver from before the summary: nothing to try again soon.
        Some(404) => (WEEK_S, "not_known"),
        _ => (RETRY_S, "failed"),
    };
    let mut reports = Reports::load(root);
    reports.weekly_next = now + after;
    reports.save(root)?;
    Ok(Some(became))
}

#[cfg(test)]
#[path = "weekly_tests.rs"]
mod tests;

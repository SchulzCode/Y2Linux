//! The durable Wi-Fi journal (F52/F53): one compact row per self-heal try, recovery or interface
//! renewal, written only where /data is the platform's own verified mount.
// SPDX-License-Identifier: GPL-2.0-only
use serde::Serialize;
use y2p_core::Root;

/// Durable Wi-Fi self-heal rows (F52/F53); never a network name or address.
pub const JOURNAL: &str = "/data/system/platform/wifi-journal.jsonl";
pub const JOURNAL_LIMIT: u64 = 262_144;
/// One decimal, rounded from the exact binary value (`round(x, 1)`), so the rows' ages and dwell times
/// read as the report analyses have always parsed them.
pub fn round1(x: f64) -> f64 {
    format!("{x:.1}").parse().unwrap_or(x)
}

/// Append one durable row (bounded, rotated once); false when /data
/// is not ours or the row could not be written.
pub fn journal<T: Serialize>(root: &Root, event: &str, fields: &T) -> bool {
    crate::commands::journal::append(root, JOURNAL, JOURNAL_LIMIT, event, fields)
}

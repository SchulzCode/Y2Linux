//! The durable journals of what went wrong, one compact row per event (F52/F53: a fault whose only
//! record was in /run is gone with the restart that follows it). Written only where /data is the
//! platform's own verified mount; bounded, rotated once.
// SPDX-License-Identifier: GPL-2.0-only
use serde::Serialize;
use y2p_core::clock::wall;
use y2p_core::{json::dumps, mounts::data_ready, power_journal::append_bounded, Root};

/// How a program or service ended when it should not have.
pub const EXITS: &str = "/data/system/platform/program-exits.jsonl";
/// Failed USB copies and what undid the connection.
pub const USB: &str = "/data/system/platform/usb-journal.jsonl";
/// Bound of each of the two.
pub const LIMIT: u64 = 65_536;
/// Every state an update went through: state.json holds only the last one.
pub const UPDATES: &str = "/data/system/platform/update-journal.jsonl";

/// Append one durable row; false when /data is not ours or the row could not be written.
pub fn append<T: Serialize>(root: &Root, name: &str, limit: u64, event: &str, fields: &T) -> bool {
    if !data_ready(root) {
        return false;
    }
    let row = Row {
        schema: 1,
        event,
        wall_time: wall(),
        monotonic_s: root.clock().monotonic(),
        boot_id: root.boot_id(),
        fields,
    };
    let Ok(text) = dumps(&row) else {
        return false;
    };
    append_bounded(root, name, format!("{text}\n").as_bytes(), limit, true).is_ok()
}

/// One row: these fields first, then the event's own, in their order (the rows are read as written,
/// never sorted).
#[derive(Serialize)]
struct Row<'a, T> {
    schema: u8,
    event: &'a str,
    wall_time: f64,
    monotonic_s: f64,
    boot_id: Option<String>,
    #[serde(flatten)]
    fields: &'a T,
}

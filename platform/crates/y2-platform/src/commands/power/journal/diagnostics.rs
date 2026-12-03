//! The parts of `sleep_diagnostics` the power sample drives: a row around each USB state change
//! (POWER-FINAL-14), with the USB, network and sleep-parity state; `sleep-diagnostics.jsonl`.
// SPDX-License-Identifier: GPL-2.0-only
use super::state::{features, kernel_tail, Features};
use super::usb::UsbNet;
use super::{glob_name, Dropped};
use crate::commands::time::wall;
use serde::Serialize;
use y2p_core::{json::dumps, mounts::data_ready, power_journal::append_bounded, root::read, Root};

const DIAGNOSTICS: &str = "/data/system/platform/sleep-diagnostics.jsonl";
pub(crate) const DIAGNOSTICS_LIMIT: u64 = 2097152;
const DIAGNOSTICS_ROW: usize = 65536;
pub(crate) const FOLLOW_UP_S: f64 = 30.0;
const MIN_INTERVAL_S: f64 = 10.0;

/// `sleep_diagnostics.Diagnostics`: rows on suspend stages and around USB state changes.
#[derive(Debug, Default)]
pub struct Diagnostics {
    pub failures: u64,
    usb_signature: Option<Vec<(String, Option<String>)>>,
    follow_up: Option<f64>,
    last_row: Option<f64>,
}

impl Diagnostics {
    pub fn record(
        &mut self,
        root: &Root,
        stage: &str,
        now: f64,
        golden: bool,
        usb_reason: Option<&str>,
    ) -> bool {
        match self.row(root, stage, now, golden, usb_reason) {
            Ok(written) => {
                if written {
                    self.last_row = Some(now);
                }
                written
            }
            Err(Dropped) => {
                self.failures += 1;
                false
            }
        }
    }

    fn row(
        &self,
        root: &Root,
        stage: &str,
        now: f64,
        golden: bool,
        usb_reason: Option<&str>,
    ) -> Result<bool, Dropped> {
        if !data_ready(root) {
            return Ok(false);
        }
        write_row(root, stage, usb_reason, now, golden)?;
        Ok(true)
    }

    /// Called on the existing one-second power sample; cheap when nothing changed.
    pub fn observe_usb(&mut self, root: &Root, now: f64) -> bool {
        let mut signature: Vec<(String, Option<String>)> = root
            .glob("/sys/class/udc/*")
            .iter()
            .map(|p| (glob_name(p), read(&p.join("state"), 64)))
            .collect();
        signature.sort();
        let mut reason = None;
        if self.usb_signature.as_ref().is_some_and(|s| *s != signature) {
            reason = Some("udc_change");
            self.follow_up = Some(now + FOLLOW_UP_S);
        } else if self.follow_up.is_some_and(|f| now >= f) {
            reason = Some("udc_follow_up");
            self.follow_up = None;
        }
        self.usb_signature = Some(signature);
        let Some(reason) = reason else {
            return false;
        };
        if let Some(last) = self.last_row.filter(|last| now - last < MIN_INTERVAL_S) {
            // Rate-limited: a change still gets its follow-up, a follow-up is postponed.
            self.follow_up = Some(if reason == "udc_change" {
                now + FOLLOW_UP_S
            } else {
                last + MIN_INTERVAL_S
            });
            return false;
        }
        self.record(root, "usb", now, false, Some(reason))
    }
}

/// One `sleep-diagnostics.jsonl` row (a suspend stage's or a USB change's), compact JSON in this
/// order.
#[derive(Serialize)]
struct Row<'a> {
    schema: u8,
    stage: &'a str,
    usb_reason: Option<&'a str>,
    wall_time: f64,
    monotonic_s: f64,
    boottime_s: f64,
    boot_id: Option<String>,
    build_id: Option<String>,
    features: Features,
    usb_net: UsbNet,
    kernel_pm: Option<String>,
    kernel_tail: Option<Vec<String>>,
}

/// Write one row (on a verified data mount: the caller checks). An oversized row loses the oldest
/// quarter of its kernel tail at a time, never the row; one still too large is dropped.
pub(crate) fn write_row(
    root: &Root,
    stage: &str,
    usb_reason: Option<&str>,
    now: f64,
    golden: bool,
) -> Result<(), Dropped> {
    let mut row = Row {
        schema: 1,
        stage,
        usb_reason,
        wall_time: wall(),
        monotonic_s: now,
        boottime_s: root.clock().boottime_ns() as f64 / 1e9,
        boot_id: root.boot_id(),
        build_id: crate::commands::versions(root).and_then(|v| v.build_id),
        features: features(root, golden, stage == "kernel_suspend"),
        usb_net: super::usb::usb_net(root).map_err(|_| Dropped)?,
        kernel_pm: root.read_limited("/sys/firmware/y2_pm/state", 8192),
        kernel_tail: kernel_tail(root, 80, 240),
    };
    let encode = |row: &Row| dumps(row).map(|t| t + "\n").map_err(|_| Dropped);
    let mut encoded = encode(&row)?;
    while encoded.len() > DIAGNOSTICS_ROW {
        let Some(tail) = row.kernel_tail.as_mut().filter(|t| !t.is_empty()) else {
            return Err(Dropped); // sleep_diagnostics_row_too_large
        };
        let cut = (tail.len() / 4).max(1);
        tail.drain(..cut);
        encoded = encode(&row)?;
    }
    append_bounded(
        root,
        DIAGNOSTICS,
        encoded.as_bytes(),
        DIAGNOSTICS_LIMIT,
        true,
    )
    .map_err(|_| Dropped)
}

#[cfg(test)]
mod tests {
    use super::*;
    use serde_json::Value;
    use std::fs;
    use y2p_core::json::ObjectExt;
    use y2p_core::py::PyValue;

    /// POWER-FINAL-14: a UDC state change gives a durable row, then one follow-up 30 s later; rows
    /// closer than 10 s are postponed.
    #[test]
    fn usb_changes_leave_rows_and_one_follow_up() {
        let dir = std::env::temp_dir().join(format!("y2-usb-rows-{}", std::process::id()));
        let put = |name: &str, text: &str| {
            let path = dir.join(name);
            fs::create_dir_all(path.parent().unwrap()).unwrap();
            fs::write(path, text).unwrap();
        };
        put(
            "proc/self/mountinfo",
            "30 22 179:9 / /data rw - ext4 /dev/mmcblk0p9 rw\n",
        );
        put("run/y2-data-device", "/dev/mmcblk0p9\n");
        put("data/.y2data-schema", "1\n");
        put("sys/class/udc/11200000.usb/state", "configured\n");
        let root = Root::new(&dir);
        let rows = || {
            fs::read_to_string(dir.join("data/system/platform/sleep-diagnostics.jsonl"))
                .unwrap_or_default()
                .lines()
                .map(
                    |l| match serde_json::from_slice::<Value>(l.as_bytes()).unwrap() {
                        Value::Object(o) => o.value("usb_reason").py_str(),
                        _ => unreachable!(),
                    },
                )
                .collect::<Vec<_>>()
        };
        let mut diagnostics = Diagnostics::default();
        assert!(!diagnostics.observe_usb(&root, 100.0));
        put("sys/class/udc/11200000.usb/state", "not attached\n");
        assert!(diagnostics.observe_usb(&root, 101.0));
        put("sys/class/udc/11200000.usb/state", "configured\n");
        assert!(!diagnostics.observe_usb(&root, 105.0), "rate-limited");
        assert!(!diagnostics.observe_usb(&root, 120.0));
        assert!(
            diagnostics.observe_usb(&root, 135.0),
            "the follow-up of the postponed change"
        );
        assert!(!diagnostics.observe_usb(&root, 200.0));
        assert_eq!(rows(), ["udc_change", "udc_follow_up"]);
        fs::remove_dir_all(&dir).unwrap();
    }

    /// Power plan 2026-12, phase 1c: the sleep-entry row records the board beyond the SoC and PMIC
    /// fields (GPIO lines, rails, the radio chip, pin fingerprints); other stages do not.
    #[test]
    fn the_sleep_entry_row_records_gpio_rails_and_pin_fingerprints() {
        let dir = std::env::temp_dir().join(format!("y2-entry-rows-{}", std::process::id()));
        let put = |name: &str, text: &str| {
            let path = dir.join(name);
            fs::create_dir_all(path.parent().unwrap()).unwrap();
            fs::write(path, text).unwrap();
        };
        put(
            "proc/self/mountinfo",
            "30 22 179:9 / /data rw - ext4 /dev/mmcblk0p9 rw\n",
        );
        put("run/y2-data-device", "/dev/mmcblk0p9\n");
        put("data/.y2data-schema", "1\n");
        put(
            "sys/kernel/debug/gpio",
            " gpio-8   (                    |enable              ) out lo\n",
        );
        put(
            "sys/kernel/debug/regulator/regulator_summary",
            " vgp2 0 0 0 unknown\n",
        );
        put(
            "sys/kernel/debug/pinctrl/10005000.pinctrl/pinconf-pins",
            "pin 0: pull up\n",
        );
        put("sys/class/backlight/y2-backlight/actual_brightness", "0\n");
        let root = Root::new(&dir);
        write_row(&root, "kernel_suspend", None, 1.0, false).unwrap();
        write_row(&root, "kernel_resumed", None, 2.0, false).unwrap();
        let text =
            fs::read_to_string(dir.join("data/system/platform/sleep-diagnostics.jsonl")).unwrap();
        let rows: Vec<Value> = text
            .lines()
            .map(|l| serde_json::from_str(l).unwrap())
            .collect();
        let entry = &rows[0]["features"]["entry_state"];
        assert!(entry["gpio"].as_str().unwrap().contains("gpio-8"));
        assert!(entry["regulators"].as_str().unwrap().contains("vgp2"));
        assert_eq!(entry["pinconf_sha"].as_str().unwrap().len(), 16);
        assert!(entry["pinmux_sha"].is_null());
        assert_eq!(entry["backlight"]["y2-backlight"], "0");
        assert!(rows[1]["features"].get("entry_state").is_none());
        fs::remove_dir_all(&dir).unwrap();
    }
}

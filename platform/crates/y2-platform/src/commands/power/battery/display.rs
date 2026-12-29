//! The displayed percentage (stock UI_SOC), separate from the curve estimate: restored at the first
//! sample, then stock mt_battery_update_status (follow down on battery and, a point at a time,
//! while charging is stopped with the cable in; up to 99 on a charger, one point per tick at Full,
//! the Full anchor).
// SPDX-License-Identifier: GPL-2.0-only
use super::soc::{py_max, py_min, round2, round_int, Soc};

// Stock dod_init reuses the saved value only within 40 points of the boot estimate.
const UI_RESTORE_POINTS: f64 = 40.0;
// F81 (Y2Linux #113): a cold start whose power-on OCV reads this far above the saved value was
// charged while off. A battery gains nothing by resting: rest recovery is a few points.
const UI_CHARGED_OFF_POINTS: f64 = 10.0;
// Stock mt_battery_update_status: at Full the display counts up one point per
// 10-s battery-thread tick to 100 (100Percent tracking).
const FULL_STEP_SECONDS: f64 = 10.0;
// Stock mt_battery_update_status (0xc039ff3c) steps the display down to the estimate, one point
// per seven 10-s ticks, in every charger state. Here only while charging is stopped: the estimate
// under charge is the loaded voltage, which falls in the 70 mA finish stage.
const STOPPED_STEP_SECONDS: f64 = 70.0;
// Stock holds 100 until the cable is pulled. Here a port can stop giving current after Full (a
// computer going to sleep) and the pack drains, so a lasting "Not charging" releases it. The
// kernel also says so before every Full (the completion hold, about a minute).
const FULL_RELEASE_SECONDS: f64 = 120.0;

impl Soc {
    /// What survives a restart (stock RTC spare register), or `None`: (ui_percent, anchor_percent).
    pub fn state(&self) -> Option<(i64, Option<f64>)> {
        Some((self.ui?, self.anchor.map(round2)))
    }

    pub(super) fn display(&self, estimate: f64) -> f64 {
        match self.anchor {
            Some(anchor) if anchor != 0.0 => py_max(0., py_min(100., estimate * 100. / anchor)),
            _ => estimate,
        }
    }

    /// First sample: reuse the saved display value within 40 points, or after a warm restart unless
    /// the live estimate is 40+ points above it; a charger, LK's charging screen or a cold start's
    /// power-on OCV 10+ points above it let the live estimate win. The estimate and the display value it starts from.
    pub(super) fn restore(
        &mut self,
        estimate: f64,
        charging: bool,
        boot: Option<&str>,
    ) -> (f64, i64) {
        let saved = self.saved.take().unwrap_or_default();
        if let Some(anchor) = saved.anchor_percent.filter(|a| (80.0..=100.0).contains(a)) {
            self.anchor = Some(anchor);
        }
        let mut ui = saved.ui_percent;
        let shown = self.display(estimate);
        // F36 (97f11bb1): a player that turned off at 5 % and charged while off
        // started at 5 % again and turned off at once, on the charger, for 13 h.
        // A charger only adds charge: a lower saved value gives way to the live one.
        // A warm restart had no time off to charge in; its first sample on a
        // charger reads high (F54, c0a4f35d: 28 % shown as 42 %).
        if ((charging && boot != Some("warm")) || boot == Some("charged"))
            && ui.is_some_and(|u| (u as f64) < shown)
        {
            ui = None;
        }
        // F81 (a204f45a, 9.3.23): switched off at 63 %, charged on LK's charging screen, cable
        // pulled, started the next day at an OCV of 4.114 V: 63 % again, and on battery the
        // display only follows down. The fresh power-on OCV of a cold start (start "ocv": no
        // load yet, within range of the live sample) is a measurement, the saved value is not.
        if boot == Some("cold")
            && self.start.as_deref() == Some("ocv")
            && ui.is_some_and(|u| shown - u as f64 >= UI_CHARGED_OFF_POINTS)
        {
            ui = None;
        }
        let restored = ui.filter(|u| {
            (1..=100).contains(u)
                && if boot == Some("warm") {
                    shown - *u as f64
                } else {
                    (*u as f64 - shown).abs()
                } < UI_RESTORE_POINTS
        });
        let start = match restored {
            // The estimate restarts there too (stock dod_init sets the gauge).
            Some(ui) => {
                let anchor = self.anchor.filter(|a| *a != 0.0).unwrap_or(100.);
                (py_min(100., ui as f64 * anchor / 100.), ui)
            }
            None => (estimate, round_int(shown)),
        };
        self.start = Some(format!(
            "{}/{}",
            boot.unwrap_or("unknown"),
            if restored.is_some() {
                "saved"
            } else {
                self.start.as_deref().unwrap_or("None")
            }
        ));
        start
    }

    /// Stock mt_battery_update_status, on the display value only: the estimate and the display
    /// value after this sample.
    pub(super) fn track(
        &mut self,
        now: f64,
        status: Option<&str>,
        full: bool,
        target: f64,
        (percent, ui): (f64, i64),
    ) -> (f64, i64) {
        let shown = self.display(percent);
        // When the display last kept up with the estimate: the start of the next step down.
        let level = self.level_at.replace(now).unwrap_or(now);
        self.not_charging_since =
            (status == Some("Not charging")).then(|| self.not_charging_since.unwrap_or(now));
        if self
            .not_charging_since
            .is_some_and(|since| now - since >= FULL_RELEASE_SECONDS)
        {
            self.full_latched = false;
        }
        if status == Some("Discharging") {
            // Charger gone: the display only follows the estimate down.
            self.full_latched = false;
            self.full_step_at = None;
            return (percent, ui.min(round_int(shown)));
        }
        if full && !self.full_latched {
            // Count up one point per tick, then re-anchor at this Full.
            let mut ui = ui;
            if ui < 100 {
                if self
                    .full_step_at
                    .is_none_or(|at| now >= at + FULL_STEP_SECONDS)
                {
                    ui += 1;
                    self.full_step_at = Some(now);
                }
                if ui < 100 {
                    return (percent, ui);
                }
            }
            self.full_latched = true;
            self.full_step_at = None;
            // The kernel says Full only after a rest: anchor on that voltage,
            // not on the rate-limited estimate that may still be catching up.
            let anchor = py_max(80., py_min(100., target));
            self.anchor = Some(anchor);
            return (anchor, ui);
        }
        if self.full_latched {
            // Maintenance holds and recharges after Full stay at 100 until the
            // charger is removed (stock bat_in_recharging_state); the estimate
            // stays at the Full anchor as stock's gauge does after its reset.
            // Unplugged, it falls from there at the normal rate (stock Sync).
            // (The anchor is set whenever the Full is latched.)
            return (self.anchor.unwrap_or(percent), 100);
        }
        // Charging or holding, not yet Full: follow the estimate up, at most 99.
        let shown = round_int(shown);
        if shown >= ui || status != Some("Not charging") {
            return (percent, 99.min(ui.max(shown)));
        }
        // Stopped, and the pack is below the display: the load is on it. Time asleep counts.
        let steps = ((now - level) / STOPPED_STEP_SECONDS) as i64;
        self.level_at = Some(level + steps as f64 * STOPPED_STEP_SECONDS);
        (percent, 99.min(shown.max(ui - steps)))
    }
}

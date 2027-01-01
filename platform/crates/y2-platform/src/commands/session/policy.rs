//! What the buttons and the clock mean while the session owns Power: a state machine without I/O.
//! Times are seconds on the monotonic clock.
// SPDX-License-Identifier: GPL-2.0-only

/// The screen goes dark after this long without a button or the wheel, when the home told no time
/// of the owner's; on a low battery at the latest.
const IDLE: f64 = 60.0;
/// A program that is watched says so again within this time (the SDK does, every 30 s); one that
/// hangs doesn't.
const WATCHED_FOR: f64 = 90.0;
/// Nobody watches for longer than this without touching the player.
const WATCHED_AT_MOST: f64 = 3.0 * 3600.0;
const HOLD_POWER: f64 = 3.0;
const HOLD_BACK: f64 = 0.8;
/// Power held in an app that has every button: its menu.
const HOLD_MENU: f64 = 1.0;
/// An app that has not taken the wish for its menu by then hangs: it is left.
const MENU_ANSWER: f64 = 1.5;
/// From a dark screen (or a program that no longer needs the player awake) to asking for sleep.
const SETTLE: f64 = 3.0;
/// Between two sleep requests while the player stays dark (the platform refused, or woke briefly).
const RETRY: f64 = 60.0;
/// The Power press that woke the player arrives as a key too.
const WAKE_PRESS: f64 = 1.0;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Key {
    Power,
    Back,
    /// Any other button, or the wheel.
    Other,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Act {
    ScreenOff,
    ScreenOn,
    Sleep,
    PowerOff,
    /// To the home, with its apps open.
    Leave,
    /// The app shows its menu.
    Menu,
}

#[derive(Debug)]
pub struct Policy {
    app: bool,
    /// Every button is the app's, also Back held.
    game: bool,
    lit: bool,
    last_use: f64,
    /// The owner's screen timeout; infinite for never.
    timeout: f64,
    /// The program is watched without a button until then: the timeout counts from there.
    watched_until: f64,
    battery_low: bool,
    power_since: Option<f64>,
    back_since: Option<f64>,
    /// This hold of Power asked for the menu.
    menu_asked: bool,
    /// The app is left then, unless it takes the wish.
    menu_due: Option<f64>,
    /// Power presses before this belong to the wake.
    awake_press_until: f64,
    /// The program said its screen is off (nothing sleeps before).
    screen_confirmed: bool,
    /// The program needs the player awake (it plays sound, it copies).
    keep_awake: bool,
    sleep_at: Option<f64>,
}

impl Policy {
    pub fn new(app: bool, now: f64) -> Self {
        Self {
            app,
            game: false,
            lit: true,
            last_use: now,
            timeout: IDLE,
            watched_until: now,
            battery_low: false,
            power_since: None,
            back_since: None,
            menu_asked: false,
            menu_due: None,
            awake_press_until: now,
            screen_confirmed: false,
            keep_awake: false,
            sleep_at: None,
        }
    }

    /// For an app that has every button.
    pub fn for_game(mut self, game: bool) -> Self {
        self.game = game;
        self
    }

    /// With the owner's screen timeout in seconds, 0 for never; none when the home told none.
    pub fn with_timeout(mut self, seconds: Option<u32>) -> Self {
        self.timeout = match seconds {
            None => IDLE,
            Some(0) => f64::INFINITY,
            Some(seconds) => seconds.into(),
        };
        self
    }

    /// The program is watched without a button (a film, a score), or no longer.
    pub fn keep_lit(&mut self, on: bool, now: f64) {
        if !on {
            self.watched_until = self.watched_until.min(now);
        } else if !self.battery_low {
            self.watched_until = now + WATCHED_FOR;
        }
    }

    /// On a low battery nothing holds the screen on.
    pub fn battery(&mut self, low: bool, now: f64) {
        self.battery_low = low;
        if low {
            self.keep_lit(false, now);
        }
    }

    /// When the lit screen goes dark by itself; infinite for never.
    fn dark_at(&self) -> f64 {
        let watched = self.watched_until.min(self.last_use + WATCHED_AT_MOST);
        let timeout = match self.battery_low {
            true => self.timeout.min(IDLE),
            false => self.timeout,
        };
        self.last_use.max(watched) + timeout
    }

    /// The app took the wish for its menu.
    pub fn menu_taken(&mut self) {
        self.menu_due = None;
    }

    pub fn lit(&self) -> bool {
        self.lit
    }

    /// Whether the player may sleep now: dark, and the program confirmed it.
    pub fn dark_confirmed(&self) -> bool {
        !self.lit && self.screen_confirmed
    }

    fn darken(&mut self) -> Act {
        self.lit = false;
        self.screen_confirmed = false;
        self.sleep_at = None;
        Act::ScreenOff
    }

    fn light(&mut self, now: f64) -> Act {
        self.lit = true;
        self.last_use = now;
        self.sleep_at = None;
        Act::ScreenOn
    }

    pub fn key(&mut self, key: Key, down: bool, now: f64) -> Option<Act> {
        if self.lit {
            self.last_use = now;
        }
        match (key, down) {
            (Key::Power, true) => {
                if !self.lit {
                    return Some(self.light(now));
                }
                if now >= self.awake_press_until {
                    self.power_since = Some(now);
                    self.menu_asked = false;
                }
                None
            }
            (Key::Power, false) => {
                let pressed = self.power_since.take()?;
                let short = now - pressed < HOLD_POWER && !self.menu_asked;
                (self.lit && short).then(|| self.darken())
            }
            (Key::Back, true) => {
                self.back_since = (self.app && !self.game && self.lit).then_some(now);
                None
            }
            (Key::Back, false) => {
                self.back_since = None;
                None
            }
            // A button pressed in a pocket never lights the screen.
            (Key::Other, _) => None,
        }
    }

    /// The program's screen is off.
    pub fn screen_is_off(&mut self, now: f64) {
        if !self.lit {
            self.screen_confirmed = true;
            self.settle(now);
        }
    }

    pub fn keep_awake(&mut self, on: bool, now: f64) {
        self.keep_awake = on;
        self.settle(now);
    }

    fn settle(&mut self, now: f64) {
        let may = self.dark_confirmed() && !self.keep_awake;
        self.sleep_at = may.then_some(now + SETTLE);
    }

    /// The player is back from sleep; `dark`: only for the platform's own upkeep.
    pub fn woke(&mut self, dark: bool, now: f64) -> Option<Act> {
        if dark || self.lit {
            return None;
        }
        self.awake_press_until = now + WAKE_PRESS;
        Some(self.light(now))
    }

    /// What falls due at `now`.
    pub fn due(&mut self, now: f64) -> Option<Act> {
        if self.power_since.is_some_and(|at| now - at >= HOLD_POWER) {
            self.power_since = None;
            return Some(Act::PowerOff);
        }
        let menu = self.game && self.lit && !self.menu_asked;
        if menu && self.power_since.is_some_and(|at| now - at >= HOLD_MENU) {
            self.menu_asked = true;
            self.menu_due = Some(now + MENU_ANSWER);
            return Some(Act::Menu);
        }
        if self.menu_due.is_some_and(|at| now >= at) {
            self.menu_due = None;
            return Some(Act::Leave);
        }
        if self.back_since.is_some_and(|at| now - at >= HOLD_BACK) {
            self.back_since = None;
            return Some(Act::Leave);
        }
        if self.sleep_at.is_some_and(|at| now >= at) {
            self.sleep_at = Some(now + RETRY);
            return Some(Act::Sleep);
        }
        let idle = self.lit && self.power_since.is_none() && now >= self.dark_at();
        idle.then(|| self.darken())
    }

    /// When [`Policy::due`] is to be asked next.
    pub fn deadline(&self) -> Option<f64> {
        [
            self.power_since.map(|at| at + HOLD_POWER),
            self.power_since
                .filter(|_| self.game && self.lit && !self.menu_asked)
                .map(|at| at + HOLD_MENU),
            self.menu_due,
            self.back_since.map(|at| at + HOLD_BACK),
            self.sleep_at,
            Some(self.dark_at()).filter(|at| self.lit && at.is_finite()),
        ]
        .into_iter()
        .flatten()
        .min_by(f64::total_cmp)
    }
}

#[cfg(test)]
#[path = "policy_tests.rs"]
mod policy_tests;

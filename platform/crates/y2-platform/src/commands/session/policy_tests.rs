use super::*;

fn press(p: &mut Policy, key: Key, from: f64, to: f64) -> Vec<Act> {
    let mut acts: Vec<Act> = p.key(key, true, from).into_iter().collect();
    acts.extend(p.due(to));
    acts.extend(p.key(key, false, to));
    acts
}

#[test]
fn power_darkens_lights_and_turns_off() {
    let mut p = Policy::new(false, 0.0);
    assert_eq!(press(&mut p, Key::Power, 1.0, 1.2), [Act::ScreenOff]);
    assert_eq!(press(&mut p, Key::Power, 2.0, 2.2), [Act::ScreenOn]);
    assert_eq!(press(&mut p, Key::Power, 4.0, 7.0), [Act::PowerOff]);
}

#[test]
fn back_leaves_an_app_only_when_held_and_never_a_home() {
    let mut app = Policy::new(true, 0.0);
    assert_eq!(press(&mut app, Key::Back, 1.0, 1.5), []);
    assert_eq!(press(&mut app, Key::Back, 3.0, 3.9), [Act::Leave]);
    let mut home = Policy::new(false, 0.0);
    assert_eq!(press(&mut home, Key::Back, 1.0, 9.0), []);
}

#[test]
fn a_game_has_back_to_itself_and_power_held_asks_for_its_menu() {
    let mut p = Policy::new(true, 0.0).for_game(true);
    assert_eq!(press(&mut p, Key::Back, 1.0, 9.0), []);
    assert_eq!(press(&mut p, Key::Power, 10.0, 10.5), [Act::ScreenOff]);
    assert_eq!(press(&mut p, Key::Power, 11.0, 11.1), [Act::ScreenOn]);
    p.key(Key::Power, true, 20.0);
    assert_eq!(p.deadline(), Some(21.0));
    assert_eq!(p.due(21.0), Some(Act::Menu));
    p.menu_taken();
    assert_eq!(p.key(Key::Power, false, 21.5), None, "the screen stays on");
    assert_eq!(p.due(30.0), None);
    p.key(Key::Power, true, 40.0);
    assert_eq!(p.due(41.0), Some(Act::Menu));
    p.menu_taken();
    assert_eq!(p.due(43.0), Some(Act::PowerOff), "held on");
}

#[test]
fn a_game_that_does_not_answer_is_left() {
    let mut p = Policy::new(true, 0.0).for_game(true);
    p.key(Key::Power, true, 1.0);
    assert_eq!(p.due(2.0), Some(Act::Menu));
    p.key(Key::Power, false, 2.1);
    assert_eq!(p.deadline(), Some(3.5));
    assert_eq!(p.due(3.5), Some(Act::Leave));
}

#[test]
fn sleep_waits_for_the_program_and_is_asked_again() {
    let mut p = Policy::new(false, 0.0);
    p.key(Key::Other, true, 10.0);
    assert_eq!(p.due(69.0), None);
    assert_eq!(p.due(70.0), Some(Act::ScreenOff));
    assert_eq!(p.deadline(), None, "nothing to wait for: no wakeups");
    p.screen_is_off(70.1);
    assert!(p.dark_confirmed());
    assert_eq!(p.due(73.2), Some(Act::Sleep));
    assert_eq!(p.due(100.0), None);
    assert_eq!(p.due(134.0), Some(Act::Sleep));
}

#[test]
fn a_program_that_plays_keeps_the_player_awake_in_the_dark() {
    let mut p = Policy::new(false, 0.0);
    p.keep_awake(true, 1.0);
    press(&mut p, Key::Power, 2.0, 2.1);
    p.screen_is_off(2.2);
    assert_eq!(p.due(500.0), None);
    p.keep_awake(false, 500.0);
    assert_eq!(p.due(503.0), Some(Act::Sleep));
}

#[test]
fn the_press_that_woke_the_player_does_not_darken_it_again() {
    let mut p = Policy::new(false, 0.0);
    press(&mut p, Key::Power, 1.0, 1.1);
    p.screen_is_off(1.2);
    assert_eq!(p.woke(true, 5.0), None, "upkeep stays dark");
    assert_eq!(p.woke(false, 9.0), Some(Act::ScreenOn));
    assert_eq!(press(&mut p, Key::Power, 9.1, 9.3), []);
    assert_eq!(press(&mut p, Key::Power, 11.0, 11.1), [Act::ScreenOff]);
}

#[test]
fn a_button_in_a_pocket_leaves_the_screen_dark() {
    let mut p = Policy::new(true, 0.0);
    press(&mut p, Key::Power, 1.0, 1.1);
    assert_eq!(press(&mut p, Key::Back, 2.0, 9.0), []);
    assert_eq!(press(&mut p, Key::Other, 2.0, 9.0), []);
    assert!(!p.lit());
}

#[test]
fn the_screen_goes_dark_after_the_owners_time() {
    let app = |seconds| Policy::new(true, 0.0).with_timeout(seconds);
    for (seconds, dark) in [(None, 60.0), (Some(15), 15.0), (Some(300), 300.0)] {
        let mut p = app(seconds);
        assert_eq!(p.deadline(), Some(dark));
        assert_eq!(p.due(dark - 1.0), None);
        assert_eq!(p.due(dark), Some(Act::ScreenOff));
    }
    let mut never = app(Some(0));
    assert_eq!((never.deadline(), never.due(1e6)), (None, None));
    never.battery(true, 1e6);
    assert_eq!(never.due(1e6), Some(Act::ScreenOff), "not on a low battery");
}

#[test]
fn a_watched_program_keeps_the_screen_on_while_it_says_so() {
    let mut p = Policy::new(true, 0.0);
    for now in (0..600).step_by(30) {
        p.keep_lit(true, now.into());
        assert_eq!(p.due(now.into()), None);
    }
    // It ends: the usual time from then on. Said twice, it gives no more.
    p.keep_lit(false, 600.0);
    p.keep_lit(false, 650.0);
    assert_eq!(p.deadline(), Some(660.0));
    assert_eq!(p.due(660.0), Some(Act::ScreenOff));
}

#[test]
fn a_program_that_hangs_or_is_left_lying_goes_dark() {
    let mut hangs = Policy::new(true, 0.0);
    hangs.keep_lit(true, 10.0);
    assert_eq!(hangs.deadline(), Some(160.0));
    let mut left = Policy::new(true, 0.0);
    let dark = (0..20_000).step_by(30).map(f64::from).find(|&now| {
        left.keep_lit(true, now);
        left.due(now).is_some()
    });
    assert_eq!(dark, Some(10_860.0), "3 hours and the usual minute");
    // Lit again with Power, it is watched again.
    left.key(Key::Power, true, 11_000.0);
    left.keep_lit(true, 11_001.0);
    assert_eq!(left.deadline(), Some(11_151.0));
}

#[test]
fn power_and_a_low_battery_win_over_a_watched_program() {
    let mut p = Policy::new(true, 0.0);
    p.keep_lit(true, 0.0);
    assert_eq!(press(&mut p, Key::Power, 1.0, 1.2), [Act::ScreenOff]);
    p.keep_lit(true, 5.0);
    assert!(!p.lit());
    let mut p = Policy::new(true, 0.0);
    p.keep_lit(true, 50.0);
    p.battery(true, 70.0);
    p.keep_lit(true, 80.0);
    assert_eq!(p.deadline(), Some(130.0));
    // Charging, it may again.
    p.battery(false, 90.0);
    p.keep_lit(true, 90.0);
    assert_eq!(p.deadline(), Some(240.0));
}

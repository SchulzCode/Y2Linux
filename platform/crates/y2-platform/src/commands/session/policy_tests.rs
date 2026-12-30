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

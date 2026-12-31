//! The weekly health summary: only after its own yes, once a week, numbers without a name.
// SPDX-License-Identifier: GPL-2.0-only
use super::*;
use crate::commands::reports::test_player as player;
use crate::testing::{ok, Fixture};
use serde_json::json;

const NOW: f64 = 1_793_275_200.0;

fn setup() -> Fixture {
    let fixture = Fixture::new();
    player::player(fixture.base());
    fixture.put_json(state::UPLOAD_KEY, &json!({"upload_key": "k".repeat(43)}));
    player::online(fixture.base(), "Online", "boot-1");
    player::battery(fixture.base(), 80, false);
    player::clock_ready(fixture.base());
    fixture
}

/// The requests to the summary's address made since the calls were counted last.
fn requests(root: &Root) -> usize {
    let calls = root.calls();
    calls
        .iter()
        .filter(|(argv, _)| argv.last().is_some_and(|url| url.ends_with("/v1/weekly")))
        .count()
}

#[test]
fn nothing_is_sent_without_its_own_yes() {
    let fixture = setup();
    let root = &fixture.root;
    assert!(set(root, true).is_err(), "error reports are off");
    state::set_enabled(root, true).unwrap();
    assert_eq!(send_due(root, NOW).unwrap(), None);
    assert_eq!(requests(root), 0);
    // Turning error reports off takes this yes back too.
    set(root, true).unwrap();
    state::set_enabled(root, false).unwrap();
    state::set_enabled(root, true).unwrap();
    assert_eq!(Reports::load(root).weekly, None);
}

#[test]
fn it_is_tried_once_until_its_next_time() {
    let fixture = setup();
    let root = &fixture.root;
    state::set_enabled(root, true).unwrap();
    set(root, true).unwrap();
    // No answer below a fixture root: the next try a day later, not at the next check.
    let root = &root.clone().with_answers(vec![]);
    assert_eq!(send_due(root, NOW).unwrap(), Some("failed"));
    assert_eq!(send_due(root, NOW + 3600.0).unwrap(), None);
    assert_eq!(requests(root), 1);
    assert_eq!(send_due(root, NOW + RETRY_S).unwrap(), Some("failed"));
    // A clock that was years ahead does not hold it back.
    assert_eq!(
        send_due(root, NOW - 90.0 * 86400.0).unwrap(),
        Some("failed")
    );
}

#[test]
fn a_stored_summary_is_followed_by_the_next_a_week_later() {
    let fixture = setup();
    let root = &fixture.root;
    state::set_enabled(root, true).unwrap();
    set(root, true).unwrap();
    let reports = Reports::load(root);
    let body = serde_json::to_vec(&summary(root, &reports, NOW)).unwrap();
    let argv = upload::weekly_argv(&body, &reports.install_id.unwrap(), &"k".repeat(43));
    let refs: Vec<&str> = argv.iter().map(String::as_str).collect();
    let root = &root
        .clone()
        .with_answers(vec![ok(&refs, "{\"status\":\"stored\"}\n201 0 ")]);
    assert_eq!(send_due(root, NOW).unwrap(), Some("sent"));
    assert_eq!(send_due(root, NOW + 6.9 * 86400.0).unwrap(), None);
    assert_eq!(requests(root), 1);
}

#[test]
fn it_counts_the_week_and_names_nothing() {
    let fixture = setup();
    let root = &fixture.root;
    let row = |wall: f64, reason: &str| {
        json!({"event":"ended","program":"my-secret-app","reason":reason,"wall_time":wall})
            .to_string()
    };
    let rows = [
        row(NOW - 8.0 * 86400.0, "exited"),
        row(NOW - 60.0, "signalled"),
        row(NOW - 50.0, "signalled"),
        row(NOW - 40.0, "A Song.mp3"),
        "torn".into(),
    ];
    fixture.put(journal::EXITS, &rows.join("\n"));
    fixture.put_json(
        ENERGY,
        &json!({"seconds":{"asleep":100.0},"gauge_mah":{"asleep":1.5}}),
    );
    let made = summary(root, &Reports::load(root), NOW);
    assert_eq!(
        made.program_exits,
        BTreeMap::from([("signalled".into(), 2)])
    );
    assert_eq!(
        made.energy.gauge_mah,
        BTreeMap::from([("asleep".into(), 1.5)])
    );
    let text = serde_json::to_string(&made).unwrap();
    assert!(!text.contains("secret") && !text.contains("Song"));
    assert!(text.len() < 4096);
}

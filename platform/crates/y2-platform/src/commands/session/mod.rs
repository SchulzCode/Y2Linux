//! The session group: `session-daemon` (starts the program in front, watches it and owns Power for
//! it) and `app` (list, install, remove, open and choose programs). docs/planning/PROGRAMS-PLAN.md.
// SPDX-License-Identifier: GPL-2.0-only
pub mod catalog;
pub mod client;
mod curtain;
pub mod daemon;
mod failed;
mod front;
mod hardware;
pub mod input;
pub mod install;
mod music;
pub mod policy;
mod running;
mod sandbox;
mod server;
mod sound;
mod storage;

use super::Command;
use crate::reply::{Outcome, Reply};
use y2p_contract::{programs::Done, schema};
use y2p_core::Root;

/// Why an `app` command did not do it, as a short code.
pub type Reason = String;

/// The Rust implementation of these exact arguments, if this group has one.
pub fn route(args: &[&str]) -> Option<Command> {
    match args {
        ["session-daemon"] => Some(Box::new(daemon::serve)),
        ["app", action, options @ ..] => {
            let option = |name: &str| {
                let mut pairs = options.as_chunks::<2>().0.iter();
                pairs.find_map(|[key, value]| (*key == name).then(|| value.to_string()))
            };
            let (action, id, from) = (action.to_string(), option("--id"), option("--from"));
            Some(Box::new(move |root| app(root, &action, id, from)))
        }
        _ => None,
    }
}

/// `y2-platform app <action>`.
fn app(root: &Root, action: &str, id: Option<String>, from: Option<String>) -> Outcome {
    if action == "list" {
        return Reply::sorted(&catalog::list(root), 0);
    }
    if action == "install" {
        let Some(from) = from else {
            return done(None, Err("from_required".into()));
        };
        return match install::install(root, &from) {
            Ok(name) => done(Some(name), Ok(())),
            Err(reason) => done(None, Err(reason)),
        };
    }
    if action == "close" {
        return done(None, client::ask(root, "close", None));
    }
    let Some(id) = id else {
        return done(None, Err("id_required".into()));
    };
    let result = match action {
        "open" => client::ask(root, "open", Some(&id)),
        "remove" => install::remove(root, &id),
        _ => choose(root, &id),
    };
    done(Some(id), result)
}

/// `app home`: keep the choice, then change to it now (without a session, at the next start).
fn choose(root: &Root, id: &str) -> Result<(), Reason> {
    install::choose_home(root, id)?;
    match client::ask(root, "home", Some(id)) {
        Err(reason) if reason == client::NO_SESSION => Ok(()),
        answer => answer,
    }
}

fn done(id: Option<String>, result: Result<(), Reason>) -> Outcome {
    let reason = result.err();
    let answer = Done {
        schema: schema::PROGRAMS.into(),
        ok: reason.is_none(),
        id,
        reason,
    };
    Reply::sorted(&answer, u8::from(!answer.ok))
}

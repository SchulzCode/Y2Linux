#!/bin/sh
# Every check a platform commit needs, in one run; prints "GATE OK" only when all pass:
# cargo fmt, clippy (no warning), the armv7 type check, the code-quality ratchet over the platform and
# Y2Reborn (tools/development/code-quality.py), cargo test (no failure) and the byte comparison of
# every golden case's stdout and files against a baseline (tools/development/platform-raw-goldens.py).
# Y2Reborn beside it gets the same: cargo fmt, clippy and all its tests.
#
#   tools/development/platform-gate.sh                         # gate a change (semantic, the default)
#   tools/development/platform-gate.sh <baseline dir>          # gate a change byte for byte (critical code)
#   tools/development/platform-gate.sh --baseline <new dir>    # record the byte baseline from the current tree
#   Y2_GATE_REBORN=contract tools/development/platform-gate.sh # of Y2Reborn only the contract test (GitHub checks
#                                                              # the rest in a job of its own; needs no FFmpeg)
#
# Everything that waits for nothing else runs side by side; the slowest part, a golden case that waits 45 s
# for the clock, sets the length. A new check goes in as a `part`.
#
# The default (docs/design/platform-rust.md): the golden suite (parsed JSON; text exactly), the /data
# record compatibility check against the last release (tools/development/record-compat.py) and Reborn's
# contract test (tools/development/reborn-contract.py, then `cargo test` in ../Y2Reborn) replace the byte
# comparison. A deliberate output change re-records its goldens (Y2_RECORD_GOLDENS=1) and is reviewed with
# tools/development/golden-diff.py before the commit.
#
# Record the baseline once from the commit you start from (outputs of HEAD), then gate every change against
# it. A deliberate change of recorded calls or files (re-recorded with Y2_RECORD_GOLDENS=1) moves the
# baseline for exactly those cases: copy them from <baseline>.now/ into the baseline and note why.
# SPDX-License-Identifier: GPL-2.0-only
set -u
cd "$(dirname "$0")/../.." || exit 1
project=$PWD
if [ "${1:-}" = "--baseline" ]; then
    [ -n "${2:-}" ] && [ ! -e "$2" ] || { echo "usage: $0 --baseline <new directory>" >&2; exit 2; }
    (cd platform && cargo build --offline --locked -q) || exit 1
    # The suites run with raw outputs kept: their own shape assertions fail by design (stderr).
    python3 tools/development/platform-raw-goldens.py platform/target/debug/y2-platform "$2" >/dev/null 2>&1 || exit 1
    echo "baseline recorded in $2 from $(git rev-parse --short HEAD)"
    exit 0
fi
baseline=${1:-}
[ -z "$baseline" ] || [ -d "$baseline" ] || { echo "no baseline at $baseline" >&2; exit 2; }
# Cargo never deletes the output of an earlier version, flag set or test binary: Y2Reborn's target/debug had
# reached 197 GB (2026-11-28). Past Y2_TARGET_LIMIT_GB (default 20) a host build folder starts over.
limit_gb=${Y2_TARGET_LIMIT_GB:-20}
for debug in "$project/platform/target/debug" "$project/../Y2Reborn/target/debug"; do
    [ -d "$debug" ] || continue
    size_gb=$(( $(du -sk "$debug" | cut -f1) / 1048576 ))
    if [ "$size_gb" -ge "$limit_gb" ]; then
        echo "note: $debug is $size_gb GB (limit $limit_gb GB): removed, this run rebuilds it"
        rm -rf "$debug"
    fi
done
# Checks that do not need each other run at the same time, each with its own log; every one is waited for
# and the first failure (in the order below) is printed.
logs=$(mktemp -d) || exit 1
trap 'rm -rf "$logs"' EXIT
part() { # part NAME COMMAND…: in the background; its log and its exit status are kept
    name=$1; shift
    ( "$@" >"$logs/$name" 2>&1; echo $? >"$logs/$name.status" ) &
}
passed() { [ "$(cat "$logs/$1.status" 2>/dev/null)" = 0 ]; }
# failed NAME [PATTERN]: the log's lines that say why, then the verdict.
failed() {
    wait
    if [ -n "${2:-}" ]; then grep -E "$2" -A6 "$logs/$1" | head -40; else head -40 "$logs/$1"; fi
    echo "GATE FAIL $1"
    exit 1
}
clean_build() { # no warning and no error in what cargo prints
    out=$("$@" 2>&1); result=$?
    echo "$out"
    [ "$result" = 0 ] && ! echo "$out" | grep -qE '^(warning|error)'
}
cd platform || exit 1
reborn="$project/../Y2Reborn"
[ -d "$reborn" ] || reborn=
# rustfmt rewrites; say so, or the commit misses it.
formatted() { # formatted FOLDER CARGO-FMT-OPTIONS…
    folder=$1; shift
    (cd "$folder" && cargo fmt "$@" -- --check -l 2>/dev/null | grep '^/' | sort -u && cargo fmt "$@") |
        sed 's/^/note: formatted, stage it again: /'
}
formatted . --all
[ -z "$reborn" ] || formatted "$reborn" --all
# Y2Reborn builds in its own folder, so it runs beside the platform.
reborn_checks() {
    cd "$reborn" || return 1
    if [ "${Y2_GATE_REBORN:-all}" = contract ]; then
        cargo test --offline -q -p reborn-platform reborn_reads_the_platform
        return
    fi
    cargo clippy --offline --workspace --all-targets -q -- -D warnings && cargo test --offline --workspace -q --no-fail-fast
}
part quality python3 "$project/tools/development/code-quality.py"
part couplings python3 "$project/tools/development/reborn-couplings.py"
clean_build cargo clippy --offline --locked --all-targets -q >"$logs/clippy" 2>&1 || failed clippy '^(warning|error)'
# A type check links nothing: libdbus-sys (y2-radiod) only needs pkg-config to answer for the target.
PKG_CONFIG_ALLOW_CROSS=1 clean_build cargo check --offline --locked -q --target armv7-unknown-linux-gnueabihf \
    >"$logs/armv7" 2>&1 || failed armv7 '^(warning|error)'
# The binary first: the golden suites below run it beside cargo's own tests.
cargo build --offline --locked -q || { echo "GATE FAIL build"; exit 1; }
part tests cargo test --offline --locked -q
if [ -z "$baseline" ]; then
    cd "$project" || exit 1
    suites="differential devices reports observation suspend power_rpc argparse"
    for suite in $suites; do
        part "goldens-$suite" env Y2_PLATFORM_RUST="$project/platform/target/debug/y2-platform" PYTHONPATH=.:tests \
            python3 -m unittest "tests.test_platform_$suite"
    done
    part records python3 tools/development/record-compat.py
    # The contract file first: Y2Reborn's tests read it.
    if [ -n "$reborn" ]; then
        python3 tools/development/reborn-contract.py "$reborn" >"$logs/contract" 2>&1 || failed contract
        part reborn reborn_checks
    fi
fi
wait
passed quality || { head -30 "$logs/quality"
    echo "GATE FAIL code quality (docs/CODING-STANDARD.md; an improvement is recorded with --update)"; exit 1; }
passed couplings || failed couplings
passed tests || failed tests 'FAILED|panicked|^error'
if [ -z "$baseline" ]; then
    for suite in $suites; do
        passed "goldens-$suite" && tail -1 "$logs/goldens-$suite" | grep -q '^OK' ||
            failed "goldens-$suite" '^(FAIL|ERROR)'
    done
    cat "$logs/records"
    passed records || { echo "GATE FAIL /data records"; exit 1; }
    if [ -n "$reborn" ]; then
        # The contract test by name, so a filter that matches nothing cannot pass for it.
        (cd "$reborn" && cargo test --offline -q -p reborn-platform reborn_reads_the_platform) >"$logs/contract" 2>&1
        grep -q 'test result: ok. 1 passed' "$logs/contract" || failed contract 'differences:|^error'
        passed reborn || failed reborn 'FAILED|panicked|differences:|^(warning|error)'
    fi
    echo "GATE OK"
    exit 0
fi
cd "$project/platform" || exit 1
now="$baseline.now"
rm -rf "$now"
python3 "$project/tools/development/platform-raw-goldens.py" target/debug/y2-platform "$now" >/dev/null 2>&1 || {
    echo "GATE FAIL raw goldens did not run"
    exit 1
}
differences=$(diff -rq "$baseline" "$now")
if [ -n "$differences" ]; then
    echo "$differences" | head -20
    echo "GATE FAIL raw ($(echo "$differences" | wc -l) cases differ from the baseline)"
    exit 1
fi
echo "GATE OK"

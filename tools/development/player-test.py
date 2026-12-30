#!/usr/bin/env python3
"""The standard test on a real player before a release: start, play, sleep and wake, update; with --restart also a
restart. The player is connected by USB and nobody uses it. Prints a table for the release report's "How it was
tested" and exits 1 when a line failed.

  player-test.py --version 1.0.0-beta.10.3 --restart

It changes nothing that stays: the paused song is put back where it was, charging and USB come back by themselves,
nothing is installed. The song must be chosen before (play one, pause it).
"""
# SPDX-License-Identifier: GPL-2.0-only
import argparse
import json
from pathlib import Path
import re
import subprocess
import sys
import time

sys.path.insert(0, str(Path(__file__).resolve().parent))
from device_lease import open_lease  # noqa: E402  (sibling module)

SSH = ['ssh', '-F', '/dev/null', '-o', 'BatchMode=yes', '-o', 'ConnectTimeout=3', '-o', 'HostKeyAlias=y2linux-production-v1',
       '-i', str(Path.home() / '.ssh/y2linux_ed25519'), 'root@10.42.0.1']
PLAY_S = 8
# Gaps and errors a listener notices. (`decoder_stalls` and `audio_sink_fallbacks` also count in good playback.)
TROUBLE = ('audio_xruns', 'audio_recoveries', 'playback_errors', 'ffmpeg_decode_errors')
SLEEP_S = 20
SLEEP_TRIES = 4
BACK_S = 120
# What the kernel must not have said since the start.
KERNEL_FAULTS = re.compile(r'WARNING: .* at |hard LOCKUP|soft lockup|Oops|Kernel panic|flip_done timed out|EXT4-fs error')
# On the player: a connected computer keeps it awake, so charging and USB go away for the sleep and come back even when
# a step fails. The clock wakes it. A sleep is refused while the player still finishes something, so ask again.
SLEEP = r'''
gadget=$(ls -d /sys/kernel/config/usb_gadget/*/ | head -1); port=$(cat "${gadget}UDC")
charge=/sys/class/power_supply/BAT0/charge_behaviour
back() { y2-platform rtc-alarm 0; echo auto > $charge; [ -n "$(cat "${gadget}UDC")" ] || echo "$port" > "${gadget}UDC"; }
trap back EXIT
echo inhibit-charge > $charge
for second in $(seq 20); do
    case $(cat /sys/class/power_supply/BAT0/status) in Full|"Not charging"|Discharging) break;; esac; sleep 1
done
slept=/sys/power/suspend_stats/success; before=$(cat $slept)
for try in $(seq %d); do
    # The platform connects USB again by itself after a refusal.
    echo "" > "${gadget}UDC"; sleep 1
    y2-platform rtc-alarm %d; y2-platform sleep request > /dev/null 2>&1; sleep 6
    y2-platform sleep status > /run/y2-player-test.log 2>&1
    [ "$(cat $slept)" = "$before" ] || break
done
''' % (SLEEP_TRIES, SLEEP_S)


class Failed(Exception):
    """A line of the table that did not pass, with what was seen."""


class Player:
    def run(self, command, timeout=60):
        result = subprocess.run([*SSH, command], capture_output=True, text=True, errors='replace', timeout=timeout)
        if result.returncode:
            raise Failed(f'`{command[:60]}` failed: {(result.stderr or result.stdout).strip()[-200:]}')
        return result.stdout

    def json(self, command):
        try:
            return json.loads(self.run(command))
        except ValueError as error:
            raise Failed(f'`{command}` gave no answer to read') from error

    def wait(self, seconds=BACK_S):
        """Until it answers over USB again."""
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            try:
                return self.run('cat /proc/sys/kernel/random/boot_id', timeout=10).strip()
            except (Failed, subprocess.TimeoutExpired):
                time.sleep(1)
        raise Failed(f'not back over USB after {seconds} s')


def start(player, version):
    """The expected version runs, every health check is well and the kernel reported nothing."""
    # Y2LINUX-1.0.0-BETA-10.3 is 1.0.0-beta.10.3.
    release = player.json('y2-platform status system')['record']['build_id'].removeprefix('Y2LINUX-').lower()
    release = release.replace('-beta-', '-beta.')
    if version and release != version:
        raise Failed(f'{release} is installed, not {version}')
    bad = [check['name'] for check in player.json('y2-platform health')['checks'] if check['state'] not in ('OK', 'UNAVAILABLE')]
    if bad:
        raise Failed('not well: ' + ', '.join(bad))
    said = KERNEL_FAULTS.search(player.run('dmesg'))
    if said:
        raise Failed(f'the kernel says "{said[0]}"')
    player.json('rebornctl status --json')
    return f'{release}, every health check is well, no kernel warning'


def playback(player):
    status = player.json('rebornctl status --json')
    metrics = status['audio']['metrics']
    trouble = sum(metrics[name] for name in TROUBLE)
    return status['playback'], trouble


def play(player):
    """The paused song goes on in real time without a gap, then stands where it was."""
    before, trouble = playback(player)
    if not before.get('track_id') or before['duration_ms'] - before['position_ms'] < (PLAY_S + 10) * 1000:
        raise Failed('choose a song first: play one that is longer than half a minute and pause it at its start')
    try:
        player.run('rebornctl resume')
        time.sleep(2)
        first, began = playback(player)[0], time.monotonic()
        time.sleep(PLAY_S)
        last, now = playback(player)
        passed = time.monotonic() - began
    finally:
        player.run('rebornctl pause')
    if last['track_id'] == before['track_id']:
        player.run(f'rebornctl seek {before["position_ms"]}')
    moved = (last['position_ms'] - first['position_ms']) / 1000
    if last['track_id'] != first['track_id'] or abs(moved - passed) > 1.5:
        raise Failed(f'{moved:.1f} s of the song in {passed:.1f} s')
    if now > trouble:
        raise Failed(f'{now - trouble:.0f} gaps or errors')
    return f'{moved:.0f} s of a song, no gap, no error'


def sleeps(player):
    return int(player.run('cat /sys/power/suspend_stats/success'))


def sleep(player):
    """One real sleep, woken by the clock; the player and USB are back afterwards."""
    before, boot = sleeps(player), player.wait()
    player.run("cat > /run/y2-player-test.sh <<'END'\n" + SLEEP + '\nEND\n'
               'setsid sh /run/y2-player-test.sh >/dev/null 2>&1 </dev/null &')
    time.sleep(SLEEP_S // 2)
    if player.wait() != boot:
        raise Failed('it restarted instead of waking up')
    # The script ends after USB is back.
    player.run('while pgrep -f y2-player-test.s[h] >/dev/null; do sleep 1; done; sleep 2')
    if '[auto]' not in player.run('cat /sys/class/power_supply/BAT0/charge_behaviour'):
        raise Failed('charging did not come back')
    count = sleeps(player) - before
    if count < 1:
        raise Failed('it did not sleep: ' + player.run('tail -c 300 /run/y2-player-test.log').strip())
    player.run('rm -f /run/y2-player-test.sh /run/y2-player-test.log')
    player.json('rebornctl status --json')
    return f'slept with the kernel suspended ({count}x), woke up, USB and charging are back'


def update(player):
    """The last update is confirmed, and the player can read the signed index."""
    state = player.json('y2-platform update status')['state']
    if state in ('RolledBack', 'Failed'):
        raise Failed(f'the last update ended with {state}')
    player.run('y2-platform update check', timeout=90)
    return f'the last update is {state}, looking for updates works'


def restart(player, version):
    before = player.wait()
    try:
        player.run('reboot', timeout=10)
    except (Failed, subprocess.TimeoutExpired):
        pass  # the connection goes away with it
    began = time.monotonic()
    time.sleep(10)
    while player.wait() == before:
        if time.monotonic() - began > BACK_S:
            raise Failed('it did not restart')
        time.sleep(2)
    took = time.monotonic() - began
    time.sleep(15)  # Reborn and the radios come up
    return f'back after {took:.0f} s; {start(player, version)}'


def table(rows):
    return '\n'.join(['| Step | Result | What was seen |', '| --- | --- | --- |',
                      *(f'| {name} | {"passed" if good else "**FAILED**"} | {seen} |' for name, good, seen in rows)])


def run(player, version=None, with_restart=False):
    steps = [('Start', lambda: start(player, version)), ('Play', lambda: play(player)),
             ('Sleep and wake', lambda: sleep(player)), ('Update', lambda: update(player))]
    if with_restart:
        steps.append(('Restart', lambda: restart(player, version)))
    rows = []
    for name, step in steps:
        try:
            rows.append((name, True, step()))
        except (Failed, KeyError, TypeError, subprocess.TimeoutExpired) as error:
            rows.append((name, False, str(error) if isinstance(error, Failed) else f'no usable answer ({error!r})'))
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    parser.add_argument('--version', help='the release that must be installed')
    parser.add_argument('--restart', action='store_true')
    args = parser.parse_args()
    try:
        lease = open_lease()
    except BlockingIOError:
        raise SystemExit('another tool is using the player') from None
    with lease:
        player = Player()
        try:
            if playback(player)[0]['state'] == 'playing':
                raise SystemExit('the player is playing: someone uses it')
        except (Failed, subprocess.TimeoutExpired) as error:
            raise SystemExit(f'no player: {error}') from None
        rows = run(player, args.version, args.restart)
    print(table(rows))
    return 0 if all(good for _, good, _ in rows) else 1


if __name__ == '__main__':
    sys.exit(main())

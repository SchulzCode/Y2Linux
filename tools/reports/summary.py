#!/usr/bin/env python3
"""The facts a first look at an error report needs, a few lines per report.

Answers what reporters are otherwise asked: which release, whether the radio
firmware is installed, whether Wi-Fi and Bluetooth run (and are switched on),
the battery and sleep, Internal Storage and the SD card, and why Reborn last
failed to start; and which known fault it looks like (faults.py), with a draft of its
ledger row. Reads the .tar.gz in place (nothing is extracted).

  summary.py REPORT.tar.gz ...      the named reports
  summary.py --pending [--into DIR]  every report REVIEWED.md does not name yet
  summary.py --groups ...            the same reports as one table: a line per fault and trigger, with how
                                     many reports, players and releases, the newest first
"""
# SPDX-License-Identifier: GPL-2.0-only
import argparse
import json
import re
import sys
import tarfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import faults  # noqa: E402  (sibling modules)
import fetch  # noqa: E402  (pending() and the default folder)

STATUS = 'commands/platform_status.txt'
STARTUP_LOG = 'files/data/reborn/logs/startup-last.jsonl'
SYSTEM_LOG = 'files/data/logs/system.log'
# BlueALSA's line for each radio stall it bounds (patch 0009, from Beta 9.3.34).
STALL = re.compile(r'Y2 stall: stream (\d+) ms behind')
# Time and charge per state (power plan 2026-11, phase 2), this boot.
ENERGY = 'files/data/system/platform/energy.json'
# F47: the preloader's UART-over-USB switch (boot on an Apple or nonstandard
# charger): the PHY byte the kernel inherited, and from the fix on what it undid.
USB_STATUS = 'files/sys/devices/platform/11200000.usb/status'
UART_SWITCH = 'files/sys/devices/platform/11200000.usb/uart_switch'
SETTINGS = {'wifi': 'files/data/network/enabled', 'bluetooth': 'files/data/bluetooth/enabled'}
# What the kernel said in this start and kept from the one before: the traces faults.py knows.
KERNEL_LOGS = ('commands/dmesg.txt', SYSTEM_LOG, SYSTEM_LOG + '.0')
PSTORE = 'files/sys/fs/pstore/'
MEMBER_LIMIT = 4 * 1024 * 1024


def members(path):
    """Name → text of the members a summary reads; missing ones are absent."""
    wanted = {'report.json', *KERNEL_LOGS, STATUS, USB_STATUS, UART_SWITCH, STARTUP_LOG, ENERGY, *SETTINGS.values()}
    found = {}
    with tarfile.open(path, 'r:gz') as archive:
        for info in archive:
            if (info.name in wanted or info.name.startswith(PSTORE)) and info.isfile() and info.size <= MEMBER_LIMIT:
                found[info.name] = archive.extractfile(info).read().decode('utf-8', 'replace')
    return found


def fault_lines(report, texts):
    """The known fault this report looks like, and the row for the ledger with that suggestion."""
    version = str(get(report, 'release', 'release_version'))
    triggers = report.get('triggers') or [str(report.get('trigger'))]
    look, verdict = faults.describe(faults.Facts(
        triggers, str(report.get('detail') or ''), faults.beta(version),
        ''.join(texts.get(name, '') for name in KERNEL_LOGS),
        ''.join(text for name, text in texts.items() if name.startswith(PSTORE))))
    row = '| %s | %s | %s | %s | %s | %s |' % (
        str(report.get('report_id'))[:8], str(report.get('install_id'))[:8], version.partition('-beta.')[2] or version,
        ', '.join(triggers), str(report.get('created_utc'))[:10], verdict)
    return ['  looks like: ' + look, '  ledger row: ' + row]


def json_or_empty(text):
    try:
        value = json.loads(text) if text else {}
    except ValueError:
        return {}
    return value if isinstance(value, dict) else {}


def get(value, *keys):
    """value[k1][k2]…, or None where a level is missing or not a mapping."""
    for key in keys:
        if not isinstance(value, dict):
            return None
        value = value.get(key)
    return value


def readiness(status, name):
    state = get(status, 'readiness', name, 'state')
    reason = get(status, 'readiness', name, 'reason')
    return '%s (%s)' % (state, reason) if reason else str(state)


def switched(texts, name):
    value = texts.get(SETTINGS[name], '').strip()
    return {'1': 'on', '0': 'off'}.get(value, 'unknown')


def startup_failure(text):
    """The last fatal startup line Reborn wrote, or None."""
    fatal = None
    for line in (text or '').splitlines():
        record = json_or_empty(line)
        if record.get('event') == 'fatal' or record.get('level') == 'ERROR':
            fatal = record.get('message') or line
    return fatal


def stalls(text):
    """How many Bluetooth stalls the system log names, and the longest in ms (None without any)."""
    lengths = [int(m.group(1)) for m in STALL.finditer(text or '')]
    return (len(lengths), max(lengths)) if lengths else None


# The SPM state line: kernel suspends, F47 UART refusals and the UART clock-off
# handshake of DORMANT idle (ACK latency from the #169 fix on).
SPM_SUSPENDS = re.compile(r'mode=SPM_\S+ broken=\d+ entries=(\d+) resumes=(\d+)')
# The status is JSON: the state's line breaks arrive as a backslash and an n.
SPM_FIELDS = re.compile(r'(?:\\n|[\s"])(suspend_uart_busy|uart_sleep_attempts|uart_sleep_successes|'
                        r'uart_sleep_timeouts|uart_ack_us_max|uart_slow_acks|uart_pauses)=(\d+)')


def kernel_sleep(text):
    """Kernel suspends and the UART handshake counts from the SPM state (None without them)."""
    suspends = SPM_SUSPENDS.search(text or '')
    if not suspends:
        return None
    fields = {}
    for name, value in SPM_FIELDS.findall(text):
        fields.setdefault(name, value)
    line = '  kernel sleep: %s of %s suspends' % (suspends.group(2), suspends.group(1))
    if fields.get('suspend_uart_busy', '0') != '0':
        line += ', %s refused UART busy' % fields['suspend_uart_busy']
    if 'uart_sleep_attempts' in fields:
        line += '; idle UART ACK %s of %s' % (fields.get('uart_sleep_successes'), fields['uart_sleep_attempts'])
    if 'uart_ack_us_max' in fields:
        line += ', slowest %s us, %s over 100 us, %s pauses' % (
            fields['uart_ack_us_max'], fields.get('uart_slow_acks'), fields.get('uart_pauses'))
    return line


def uart_over_usb(usb_status, uart_switch):
    """A line when the boot started in the preloader's UART-over-USB mode (None otherwise)."""
    inherited = re.search(r'initial_1121086b=([0-9a-f]+)', usb_status or '')
    if not inherited or int(inherited.group(1), 16) & 0x5c != 0x5c:
        return None
    line = '  boot started in UART-over-USB mode (PHY 0x6b=%s, F47)' % inherited.group(1)
    if uart_switch:
        line += ', undone: ' + uart_switch.strip()
    return line


def energy(text):
    """One line from energy.json: hours per state and the gauge's mAh per state (None without one)."""
    record = json_or_empty(text)
    seconds = record.get('seconds')
    if not isinstance(seconds, dict) or not seconds:
        return None
    gauge = record.get('gauge_mah') if isinstance(record.get('gauge_mah'), dict) else {}
    parts = []
    for state, value in sorted(seconds.items(), key=lambda item: -float(item[1] or 0)):
        part = '%s %.1f h' % (state, float(value or 0) / 3600)
        if state in gauge:
            part += ' %.0f mAh' % float(gauge[state] or 0)
        parts.append(part)
    return '  energy (gauge estimate): ' + ', '.join(parts)


def energy_detail(text):
    """The lines energy.json adds since power plan 2026-12: why the dark player stayed awake, dark
    playback per output, dark time per cores online, and the sleep runs with their drain."""
    record = json_or_empty(text)
    lines = []

    def hours(name, title):
        values = record.get(name)
        if isinstance(values, dict) and values:
            parts = ['%s %.1f h' % (key, float(value or 0) / 3600)
                     for key, value in sorted(values.items(), key=lambda item: -float(item[1] or 0))]
            lines.append('  %s: %s' % (title, ', '.join(parts)))

    hours('awake_seconds', 'dark awake because')
    hours('output_seconds', 'dark playing to')
    hours('cores_seconds', 'dark cores online')
    runs = [run for run in record.get('sleep_runs') or [] if isinstance(run, dict)]
    if runs:
        parts = []
        for run in runs:
            total = (float(run.get('asleep_seconds') or 0) + float(run.get('awake_seconds') or 0)) / 3600
            parts.append('%.1f h %.1f mA%s' % (total, float(run.get('ma') or 0),
                                              ' (open)' if run.get('open') else ''))
        lines.append('  sleep runs: ' + ', '.join(parts))
    return lines


def summarize(path):
    texts = members(path)
    report = json_or_empty(texts.get('report.json'))
    status = json_or_empty(texts.get(STATUS))
    wifi = get(status, 'wifi') or {}
    power = get(status, 'power') or {}
    lines = [
        '%s  install %s  %s  %s  %s  uptime %ss' % (
            str(report.get('report_id'))[:8], str(report.get('install_id'))[:8],
            get(report, 'release', 'release_version'), ','.join(report.get('triggers') or []),
            report.get('created_utc'), report.get('uptime_seconds')),
        '  radio firmware: %s; core: %s' % (
            get(status, 'system', 'radio_firmware', 'state'), get(status, 'system', 'radio_core')),
        '  Wi-Fi: switched %s, %s, %s, %s dBm' % (
            switched(texts, 'wifi'), readiness(status, 'wifi'), wifi.get('association'), wifi.get('rssi_dbm')),
        '  Bluetooth: switched %s, %s' % (switched(texts, 'bluetooth'), readiness(status, 'bluetooth')),
        '  battery: %s %% %s, sleep %s' % (
            power.get('soc_percent'), get(power, 'battery', 'status'), get(power, 'sleep', 'state')),
        '  storage: %s, internal setup %s, SD %s' % (
            readiness(status, 'storage'), get(status, 'storage', 'internal_setup', 'state'),
            get(status, 'storage', 'media', 'lifecycle', 'reason')
            or get(status, 'storage', 'media', 'lifecycle', 'state')),
    ]
    asleep = kernel_sleep(texts.get(STATUS))
    if asleep:
        lines.append(asleep)
    switched_uart = uart_over_usb(texts.get(USB_STATUS), texts.get(UART_SWITCH))
    if switched_uart:
        lines.append(switched_uart)
    spent = energy(texts.get(ENERGY))
    if spent:
        lines.append(spent)
    lines.extend(energy_detail(texts.get(ENERGY)))
    stalled = stalls(texts.get(SYSTEM_LOG))
    if stalled:
        lines.append('  Bluetooth stalls in the system log: %d, longest %d ms' % stalled)
    failure = startup_failure(texts.get(STARTUP_LOG))
    if failure:
        lines.append('  Reborn startup failure: %s' % failure)
    if not status:
        lines.append('  (no readable %s)' % STATUS)
    lines.extend(fault_lines(report, texts))
    return '\n'.join(lines)


def group_key(path):
    """What a report is about, for one line of the table: the known fault, else trigger and detail."""
    texts = members(path)
    report = json_or_empty(texts.get('report.json'))
    look = fault_lines(report, texts)[0].partition(': ')[2]
    triggers = ','.join(report.get('triggers') or [str(report.get('trigger'))])
    detail = re.sub(r'\d+', '#', str(report.get('detail') or ''))[:80]
    return (look, triggers, detail), report


def groups(paths):
    """One line per kind of report, newest first; and the reports that could not be read."""
    found, unreadable = {}, []
    for path in paths:
        try:
            key, report = group_key(path)
        except (OSError, tarfile.TarError) as error:
            unreadable.append('%s: unreadable (%s)' % (path, error))
            continue
        entry = found.setdefault(key, {'reports': 0, 'players': set(), 'releases': set(), 'newest': '', 'code': ''})
        entry['reports'] += 1
        entry['players'].add(report.get('install_id'))
        entry['releases'].add(str(get(report, 'release', 'release_version')).partition('-beta.')[2] or '?')
        created = str(report.get('created_utc') or '')
        if created >= entry['newest']:
            entry['newest'], entry['code'] = created, str(report.get('report_id'))[:8]
    lines = []
    for (look, triggers, detail), entry in sorted(found.items(), key=lambda item: item[1]['newest'], reverse=True):
        lines.append('%s  %3d reports  %3d players  %-10s  %s | %s%s' % (
            entry['newest'][:10], entry['reports'], len(entry['players']),
            ' '.join(sorted(entry['releases'])[-3:]), look, triggers, ' | ' + detail if detail else '')
            + '  (newest %s)' % entry['code'])
    return lines, unreadable


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    parser.add_argument('reports', nargs='*', type=Path)
    parser.add_argument('--pending', action='store_true', help='every report %s does not name' % fetch.LEDGER)
    parser.add_argument('--groups', action='store_true', help='one line per kind of report, newest first')
    parser.add_argument('--into', type=Path, default=Path(__file__).resolve().parents[2] / 'out/reports')
    args = parser.parse_args(argv)
    paths = list(args.reports) + (fetch.pending(args.into) if args.pending else [])
    if not paths:
        parser.error('name reports or use --pending')
    if args.groups:
        lines, unreadable = groups(paths)
        print('\n'.join(lines))
        print('\n'.join(unreadable), file=sys.stderr, end='\n' if unreadable else '')
        return 1 if unreadable else 0
    failed, returned = 0, []
    for path in paths:
        try:
            text = summarize(path)
            print(text)
            if faults.RETURNED in text:
                returned.append(path.name)
        except (OSError, tarfile.TarError) as error:
            failed += 1
            print('%s: unreadable (%s)' % (path, error), file=sys.stderr)
    if returned:
        print('\n%d report(s) with a fault that was fixed before:\n  %s' % (len(returned), '\n  '.join(returned)))
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())

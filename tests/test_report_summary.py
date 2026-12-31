"""tools/reports/summary.py: the first-look facts of an error report, read from the archive in place."""
import importlib.util
import io
import json
import tarfile
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
_spec = importlib.util.spec_from_file_location('report_summary', ROOT / 'tools/reports/summary.py')
summary = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(summary)

REPORT = {'report_id': '7aca0cf2-0000-4000-8000-000000000000', 'install_id': 'fa7dcd8e-0000-4000-8000-000000000000',
          'release': {'release_version': '1.0.0-beta.9.3.20'}, 'triggers': ['manual'],
          'created_utc': '2026-11-10T10:01:50+00:00', 'uptime_seconds': 928.48}
STATUS = {
    'readiness': {'wifi': {'state': 'Ready', 'reason': None},
                  'bluetooth': {'state': 'Unavailable', 'reason': 'radio_off'},
                  'storage': {'state': 'Ready', 'reason': None}},
    'system': {'radio_firmware': {'state': 'Ready'}, 'radio_core': 'activated=1 calibrated=1'},
    'wifi': {'association': 'COMPLETED', 'rssi_dbm': -94},
    'power': {'soc_percent': 95, 'battery': {'status': 'Discharging'}, 'sleep': {'state': 'refused'}},
    'storage': {'internal_setup': {'state': 'NotNeeded'}, 'media': {'lifecycle': {'reason': 'no_card'}}},
}


def archive(directory, files):
    path = Path(directory, 'report.tar.gz')
    with tarfile.open(path, 'w:gz') as out:
        for name, text in files.items():
            data = text.encode()
            info = tarfile.TarInfo(name)
            info.size = len(data)
            out.addfile(info, io.BytesIO(data))
    return path


class Groups(unittest.TestCase):
    def test_equal_reports_are_one_line_with_players_and_the_newest_first(self):
        def report(directory, number, day, detail, player):
            folder = Path(directory, str(number))
            folder.mkdir()
            return archive(folder, {'report.json': json.dumps(dict(
                REPORT, report_id='%08d-0000' % number, install_id=player, detail=detail,
                triggers=['wifi_failure'], created_utc='2026-12-%02dT10:00:00+00:00' % day))})
        with tempfile.TemporaryDirectory() as directory:
            paths = [report(directory, 1, 3, '4 repairs', 'a'), report(directory, 2, 9, '7 repairs', 'b'),
                     report(directory, 3, 12, 'no network', 'a')]
            broken = Path(directory, 'broken.tar.gz')
            broken.write_bytes(b'x')
            lines, unreadable = summary.groups([*paths, broken])
        self.assertEqual(len(lines), 2)
        self.assertIn('no network', lines[0])
        self.assertIn('2 reports', lines[1])
        self.assertIn('2 players', lines[1])
        self.assertIn('newest 00000002', lines[1])
        self.assertEqual(len(unreadable), 1)


class KnownFaults(unittest.TestCase):
    """The suggestion for the ledger: which known fault a report looks like."""

    def look(self, detail='', triggers=('manual',), version='1.0.0-beta.9.3.71', **files):
        report = dict(REPORT, detail=detail, triggers=list(triggers), release={'release_version': version})
        names = {'kernel': 'commands/dmesg.txt', 'crash': 'files/sys/fs/pstore/dmesg-ramoops-0'}
        with tempfile.TemporaryDirectory() as directory:
            path = archive(directory, {'report.json': json.dumps(report),
                                       **{names[name]: text for name, text in files.items()}})
            return summary.summarize(path)

    def test_each_fault_by_the_trace_it_leaves(self):
        lost = 'y2-dsi: sample=0 con=00000000 inten=00000000\nstock power-down cmd 0xf0 failed: -62\n'
        wake = 'WARNING: at drivers/gpu/drm/drm_vblank.c:1320\n'
        end = 'rgu_status_none_reported last stage %s loader %s pmic no_long_press_record'
        restart = {'triggers': ['unclean_restart']}
        cases = {
            'F96': dict(crash='watchdog: CPU0: hard LOCKUP'),
            'F97': dict(kernel=lost + wake, triggers=['display_failure']),
            'F17': dict(kernel=wake, triggers=['kernel_warning', 'display_failure']),
            'F87': dict(detail='suspend_stats fail 1 resume 0 freeze 0 errno -34 step ? dev ?', triggers=['sleep_failure']),
            'F89': dict(detail=end % ('application_ready', 'warm(4)'), version='1.0.0-beta.9.3.66',
                        kernel='reading every DSI register twice', **restart),
            'F92': dict(detail=end % ('platform_start', 'cold(1)'), **restart),
            'F39': dict(detail=end % ('shutdown_pending', 'cold(1)'), **restart),
            'F56': dict(detail=end % ('application_ready', 'cold(0)'), **restart),
            'F93': dict(detail='sleep drain 33.0 mA over 5.5 h (40 s awake)', triggers=['sleep_failure']),
            'F85': dict(detail='sleep drain 33.0 mA over 5.5 h (40 s awake)', version='1.0.0-beta.9.3.55'),
        }
        for number, case in cases.items():
            with self.subTest(number):
                self.assertIn(f'  looks like: {number} ', self.look(**case))

    def test_a_fault_after_its_fix_stands_out(self):
        refused = dict(detail='suspend_stats fail 1 errno -34 step ? dev ?', triggers=['sleep_failure'])
        self.assertNotIn('AFTER ITS FIX', self.look(**refused))
        self.assertIn('AFTER ITS FIX in 9.3.72', self.look(version='1.0.0-beta.10.2.1', **refused))

    def test_a_report_without_a_trace_gets_no_number_but_a_row(self):
        text = self.look()
        self.assertIn('no known fault', text)
        self.assertIn('| 7aca0cf2 | fa7dcd8e | 9.3.71 | manual | 2026-11-10 |', text)
        # A little drain is no fault.
        self.assertIn('| sleep drain 12.0 mA | mild |', self.look(detail='sleep drain 12.0 mA over 4 h'))


class Summary(unittest.TestCase):
    def test_radios_settings_battery_and_storage(self):
        with tempfile.TemporaryDirectory() as directory:
            text = summary.summarize(archive(directory, {
                'report.json': json.dumps(REPORT), summary.STATUS: json.dumps(STATUS),
                summary.SETTINGS['wifi']: '1\n', summary.SETTINGS['bluetooth']: '0\n'}))
        self.assertIn('7aca0cf2  install fa7dcd8e  1.0.0-beta.9.3.20  manual', text)
        self.assertIn('radio firmware: Ready', text)
        self.assertIn('Wi-Fi: switched on, Ready, COMPLETED, -94 dBm', text)
        self.assertIn('Bluetooth: switched off, Unavailable (radio_off)', text)
        self.assertIn('battery: 95 % Discharging, sleep refused', text)
        self.assertIn('SD no_card', text)
        self.assertNotIn('startup failure', text)

    def test_startup_failure_is_the_last_fatal_line(self):
        log = '\n'.join([
            json.dumps({'level': 'INFO', 'event': 'phase'}),
            json.dumps({'level': 'ERROR', 'subsystem': 'startup', 'event': 'fatal', 'message': 'Read-only file system'}),
            'not json'])
        with tempfile.TemporaryDirectory() as directory:
            text = summary.summarize(archive(directory, {
                'report.json': json.dumps(REPORT), summary.STARTUP_LOG: log}))
        self.assertIn('Reborn startup failure: Read-only file system', text)
        self.assertIn('(no readable commands/platform_status.txt)', text)
        self.assertIn('switched unknown', text)

    def test_bluetooth_stalls_are_counted_from_the_system_log(self):
        log = '\n'.join([
            'Nov 19 09:47:12 y2linux daemon.warn bluealsad[401]: Y2 stall: stream 1840 ms behind real time',
            'Nov 19 09:47:30 y2linux daemon.info bluetoothd[393]: fd(19) ready',
            'Nov 19 09:48:02 y2linux daemon.warn bluealsad[401]: Y2 stall: stream 620 ms behind real time'])
        with tempfile.TemporaryDirectory() as directory:
            text = summary.summarize(archive(directory, {
                'report.json': json.dumps(REPORT), summary.SYSTEM_LOG: log}))
            quiet = summary.summarize(archive(directory, {'report.json': json.dumps(REPORT)}))
        self.assertIn('Bluetooth stalls in the system log: 2, longest 1840 ms', text)
        self.assertNotIn('Bluetooth stalls', quiet)

    def test_kernel_sleep_counts_uart_refusals_and_ack_latency(self):
        spm = {'spm': 'mode=SPM_CPU_SHUTDOWN_INFRA_PDN broken=0 entries=20 resumes=0 aborts=20\n'
                      'suspend_uart_busy=20 suspend_uart_recoveries=0 golden_entries=20\n'
                      'uart_sleep_request=1 uart_sleep_ack=0 uart_sleep_attempts=900 uart_sleep_successes=880 '
                      'uart_sleep_timeouts=20 uart_ack_us=40 uart_ack_us_max=310 uart_slow_acks=7 uart_pauses=1'}
        with tempfile.TemporaryDirectory() as directory:
            text = summary.summarize(archive(directory, {
                'report.json': json.dumps(REPORT), summary.STATUS: json.dumps(spm)}))
            quiet = summary.summarize(archive(directory, {'report.json': json.dumps(REPORT)}))
        self.assertIn('kernel sleep: 0 of 20 suspends, 20 refused UART busy; idle UART ACK 880 of 900, '
                      'slowest 310 us, 7 over 100 us, 1 pauses', text)
        self.assertNotIn('kernel sleep', quiet)

    def test_boot_in_uart_over_usb_mode_is_named(self):
        switched = 'stage=2\ninitial_1121086b=5e valid=1\ninitial_1121086e=6 valid=1\n'
        normal = 'stage=6\ninitial_1121086b=2 valid=1\n'
        undone = 'inherited_select=0x1 phy_6b=0x5e phy_6e=0x6 result=0x3 select=0\n'
        self.assertEqual(summary.uart_over_usb(switched, None),
                         '  boot started in UART-over-USB mode (PHY 0x6b=5e, F47)')
        self.assertTrue(summary.uart_over_usb(switched, undone).endswith('undone: ' + undone.strip()))
        self.assertIsNone(summary.uart_over_usb(normal, undone))
        self.assertIsNone(summary.uart_over_usb(None, None))


if __name__ == '__main__':
    unittest.main()


class EnergyLine(unittest.TestCase):
    def test_states_by_time_with_the_gauge_figures(self):
        text = json.dumps({'seconds': {'asleep': 72000, 'screen_on': 1800},
                           'gauge_mah': {'asleep': 180.4}})
        self.assertEqual(summary.energy(text),
                         '  energy (gauge estimate): asleep 20.0 h 180 mAh, screen_on 0.5 h')

    def test_no_record_no_line(self):
        self.assertIsNone(summary.energy(None))
        self.assertIsNone(summary.energy('{"seconds": {}}'))

    def test_energy_detail_names_reasons_outputs_cores_and_sleep_runs(self):
        text = json.dumps({'awake_seconds': {'playing': 7200, 'headset_pause': 900},
                           'output_seconds': {'wired': 7200}, 'cores_seconds': {'0': 5400, '0-3': 2700},
                           'sleep_runs': [{'asleep_seconds': 21600, 'awake_seconds': 0, 'ma': 27.5},
                                          {'asleep_seconds': 3600, 'awake_seconds': 0, 'ma': 2.0, 'open': True}]})
        self.assertEqual(summary.energy_detail(text), [
            '  dark awake because: playing 2.0 h, headset_pause 0.2 h',
            '  dark playing to: wired 2.0 h',
            '  dark cores online: 0 1.5 h, 0-3 0.8 h',
            '  sleep runs: 6.0 h 27.5 mA, 1.0 h 2.0 mA (open)'])
        self.assertEqual(summary.energy_detail(None), [])

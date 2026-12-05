"""Dark playback and the core-parking coordinator. Synthetic evidence, never a device receipt."""
from pathlib import Path
import re
import unittest
from test_audio import function
from test_cpu_fix02 import COORDINATOR
from test_power import run_c

ROOT = Path(__file__).resolve().parents[1]
PLATFORM = ROOT / 'kernel/platform'


class PlaybackParking(unittest.TestCase):
    def test_dark_playback_parks_with_the_measured_load_and_frequency_mix(self):
        """9.3.35 on the device: ~0.24 cores busy, schedutil above 598 MHz about 58% of the time."""
        run_c(COORDINATOR + r'''
/* 6% of four cores (240 milli-cores), a raise above 598 MHz in 58% of the samples. */
static void music(unsigned seconds)
{
	for (unsigned i = 0; i < seconds * 4; i++) step(60, i % 100 < 58 ? 1040000 : 598000);
}
int main(void){
 y2_idle_init(&st, 0);
 /* Without the playback class the high-frequency proxy keeps all four cores (the old behaviour). */
 lease = Y2_LEASE_NONE; music(300);
 assert(!nparks && online == 4);
 /* With ordinary playback live, the same load parks one core per step, highest first. */
 y2_idle_init(&st, t); lease = Y2_LEASE_PLAYBACK;
 music(300);
 assert(nparks == 3 && online == 1 && parks[0] == 3 && parks[1] == 2 && parks[2] == 1);
 /* The sample after parking is still the same music on one core: it stays parked. */
 music(120);
 assert(online == 1 && !restores);
}
''')

    def test_playback_still_obeys_the_load_and_saturation_guards(self):
        run_c(COORDINATOR + r'''
int main(void){
 y2_idle_init(&st, 0);
 lease = Y2_LEASE_PLAYBACK;
 /* 15% of four cores (600 milli-cores, e.g. a heavy stream): above the 400 limit, never parks. */
 for (unsigned i = 0; i < 4 * 600; i++) step(150, 1040000);
 assert(!nparks && online == 4);
 /* A light load parks; then one second of saturation restores, as with any other parked state. */
 y2_idle_init(&st, t);
 for (unsigned i = 0; i < 4 * 300; i++) step(50, 598000);
 assert(online == 1);
 enum y2_idle_action a = Y2_IDLE_WAIT;
 for (unsigned i = 0; i < 4 && a != Y2_IDLE_RESTORE; i++) a = step(1000, 1300000);
 assert(a == Y2_IDLE_RESTORE && online == 4 && pressure_restores_seen == 1);
 /* The restore doubles the hold, so parking does not come straight back. */
 unsigned before = nparks;
 for (unsigned i = 0; i < 4 * 100; i++) step(50, 598000);
 assert(nparks == before && online == 4);
}
''')

    def test_a_hard_lease_still_blocks_and_undoes_parking_even_during_playback(self):
        run_c(COORDINATOR + r'''
int main(void){
 y2_idle_init(&st, 0);
 lease = Y2_LEASE_PLAYBACK;
 for (unsigned i = 0; i < 4 * 300; i++) step(50, 598000);
 assert(online == 1);
 /* A scan, a transfer, input-driven Interactive or heavy playback is a hard lease. */
 lease = Y2_LEASE_HARD;
 assert(step(50, 598000) == Y2_IDLE_RESTORE && online == 4);
 unsigned before = nparks;
 for (unsigned i = 0; i < 4 * 600; i++) step(50, 598000);
 assert(nparks == before);
 /* The screen lit also ends it, playback or not. */
 lease = Y2_LEASE_PLAYBACK; dark = 1; y2_idle_init(&st, t);
 for (unsigned i = 0; i < 4 * 300; i++) step(50, 598000);
 assert(online == 1);
 dark = 0; assert(step(50, 598000) == Y2_IDLE_RESTORE && online == 4);
}
''')

    def test_wiring_the_coordinator_and_the_dormant_gate(self):
        idle = (PLATFORM / 'system-idle.c').read_text()
        workload = (PLATFORM / 'workload.c').read_text()
        spm = (PLATFORM / 'spm.c').read_text()
        sample = function(idle, 'sample_work_fn')
        # The sampler classifies leases; the old any-lease question is gone.
        self.assertIn('y2_workload_parking_blocked() ? Y2_LEASE_HARD', sample)
        self.assertIn('y2_workload_playing() ? Y2_LEASE_PLAYBACK', sample)
        self.assertNotIn('y2_workload_active', idle + workload)
        # Clock reclaim stays limited to the no-lease idle (nothing new runs during playback).
        self.assertRegex(sample, r'in\.lease == Y2_LEASE_NONE && in\.online == 1')
        # DORMANT: ordinary playback still counts as an idle blocker unless dormant_playback (default off).
        self.assertIn('y2_workload_idle_blocker(hint, y2_lease_blocks_idle(name))', function(workload, 'y2_workload_write'))
        self.assertRegex(workload, r'static bool dormant_playback;\s*module_param\(dormant_playback, bool, 0644\);')
        self.assertIn('y2_workload_idle_blocked()', spm)
        # The run-time switch exists and defaults to on.
        self.assertRegex(workload, r'static bool soft_playback = true;\s*module_param\(soft_playback, bool, 0644\);')
        # A renewal skips the restore only for the soft class while dark.
        write = function(workload, 'y2_workload_write')
        self.assertIn('y2_playback_is_soft(name) && y2_backlight_dark()', write)
        self.assertLess(write.index('renewal'), write.index('y2_system_idle_restore()'))
        self.assertTrue(re.search(r'y2_workload_live\(false\)', workload) and re.search(r'y2_workload_live\(true\)', workload))

    def test_a_parked_system_keeps_its_clock_at_the_1_15_v_opps(self):
        """F83 (Y2Reborn #262): one parked core sat at 1196/1300 MHz for ~27 % of dark playback."""
        idle = (PLATFORM / 'system-idle.c').read_text()
        dts = (ROOT / 'kernel/dts/innioasis-y2.dts').read_text()
        self.assertRegex(dts, r'opp-1040000000 \{[^}]*opp-microvolt = <1150000>')
        self.assertRegex(idle, r'static unsigned parked_max_khz = 1040000;\s*module_param\(parked_max_khz, uint, 0644\);')
        # Both ways out of and into parking set the cap.
        self.assertIn('parked_cap_locked();', function(idle, 'restore_locked'))
        park = function(idle, 'sample_work_fn')
        self.assertLess(park.index('parked_mask |= BIT(cpu);'), park.index('parked_cap_locked();'))
        run_c(r'''
#include <assert.h>
#include <stddef.h>
#define READ_ONCE(x) (x)
#define min(a, b) ((a) < (b) ? (a) : (b))
#define FREQ_QOS_MAX 1
#define FREQ_QOS_MAX_DEFAULT_VALUE 0x7fffffff
typedef int s32;
struct freq_qos_request { s32 value; int added; };
struct cpufreq_policy { int constraints; int refs; };
static struct cpufreq_policy cpu0; static int cpufreq_up, add_fails;
static struct cpufreq_policy *cpufreq_cpu_get(unsigned c) { if (!cpufreq_up) return NULL; cpu0.refs++; return &cpu0; }
static void cpufreq_cpu_put(struct cpufreq_policy *p) { p->refs--; }
static int freq_qos_add_request(int *c, struct freq_qos_request *r, int type, s32 v)
{ if (add_fails) return -22; r->added = 1; r->value = v; return 0; }
static int freq_qos_update_request(struct freq_qos_request *r, s32 v) { r->value = v; return 1; }
static unsigned parked_mask, parked_max_khz = 1040000;
static struct cpufreq_policy *cap_policy;
static struct freq_qos_request parked_cap;
''' + function(idle, 'parked_cap_locked') + r'''
int main(void){
 /* Nothing parked: no request is made at all. */
 cpufreq_up = 1; parked_cap_locked(); assert(!cap_policy && !parked_cap.added);
 /* No cpufreq yet at the first park: the clock stays uncapped, nothing is held. */
 cpufreq_up = 0; parked_mask = 8; parked_cap_locked(); assert(!cap_policy);
 /* A refused request releases the policy again. */
 cpufreq_up = 1; add_fails = 1; parked_cap_locked(); assert(!cap_policy && cpu0.refs == 0);
 add_fails = 0;
 /* Parked: capped at 1040 MHz. Restored: back to the policy's own maximum. */
 parked_cap_locked(); assert(cap_policy && parked_cap.value == 1040000 && cpu0.refs == 1);
 parked_mask = 0; parked_cap_locked(); assert(parked_cap.value == 0x7fffffff);
 /* 0 turns the cap off while parked. */
 parked_mask = 14; parked_max_khz = 0; parked_cap_locked(); assert(parked_cap.value == 0x7fffffff);
 parked_max_khz = 1040000; parked_cap_locked(); assert(parked_cap.value == 1040000 && cpu0.refs == 1);
}
''')


if __name__ == '__main__':
    unittest.main()

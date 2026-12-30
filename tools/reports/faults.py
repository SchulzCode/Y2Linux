"""Known faults a report looks like. summary.py prints them; this is a suggestion for the ledger
(UserReports/REVIEWED.md), where the numbers are explained. A person decides.

A new fault with a clear trace gets a line in FAULTS. `fixed` is the first beta with the fix: a match on that beta
or later means the fault is back, or was never this one, and is marked so.
"""
# SPDX-License-Identifier: GPL-2.0-only
import re
from typing import Callable, NamedTuple, Optional


class Facts(NamedTuple):
    """What the rules look at."""
    triggers: list
    detail: str
    beta: tuple
    kernel: str  # the kernel log and the system log of the reported start
    crash: str  # what the kernel kept from the start before


class Fault(NamedTuple):
    number: str
    title: str
    fixed: Optional[tuple]
    looks_like: Callable[[Facts], bool]


DISPLAY = re.compile(r'flip_done timed out|drm_vblank\.c:1320|drm_atomic_helper\.c:1919')
DRAIN = re.compile(r'sleep drain ([\d.]+) mA')
SETUP_LOST = 'con=00000000 inten=00000000'
READS_LAG = 'reading every DSI register twice'


def setup_lost(facts):
    return SETUP_LOST in facts.kernel and 'cmd 0xf0 failed: -62' in facts.kernel


def drain(facts):
    found = DRAIN.search(facts.detail)
    return float(found[1]) if found else 0.0


def died(facts, stage, loader=''):
    return 'unclean_restart' in facts.triggers and f'last stage {stage}' in facts.detail and loader in facts.detail


def froze_at_screen_off(facts):
    """Before 9.3.63 the first screen-off sent nothing to the panel, so it could not freeze there."""
    return died(facts, 'application_ready', 'loader warm(4)') and facts.beta >= (9, 3, 63) and READS_LAG in facts.kernel


# The most telling trace first; the first match is the suggestion.
FAULTS = [
    Fault('F96', 'a processor core locks up', (10, 2, 1), lambda f: 'hard LOCKUP' in f.crash),
    Fault('F97', 'display setup lost at the start, the first screen-off fails', (10, 2, 1), setup_lost),
    Fault('F87', 'the first sleep is refused (-34)', (9, 3, 72), lambda f: 'errno -34' in f.detail),
    Fault('F17', 'the screen stays dark after waking', None,
          lambda f: 'display_failure' in f.triggers and bool(DISPLAY.search(f.kernel))),
    Fault('F89', 'freeze at the first screen-off', (9, 3, 69), froze_at_screen_off),
    Fault('F92', 'Power Off turns into restarts', (9, 3, 72), lambda f: died(f, 'platform_start', 'loader cold')),
    Fault('F39', 'the restart for an update leaves no end mark', None, lambda f: died(f, 'shutdown_pending')),
    Fault('F56', 'the player goes dead without a trace', None, lambda f: died(f, 'application_ready', 'loader cold')),
    Fault('F85', 'sleep drain counted wrong, or the panel lit in the first sleep (F86)', (9, 3, 63),
          lambda f: drain(f) > 0 and f.beta < (9, 3, 63)),
    Fault('F93', 'high drain in real sleep', None, lambda f: drain(f) >= 20),
]


# In the line of a fault that was fixed before.
RETURNED = 'AFTER ITS FIX'


def beta(version):
    """(9, 3, 71) of `1.0.0-beta.9.3.71`; () when it is no beta."""
    found = re.search(r'-beta\.([\d.]+)$', version or '')
    return tuple(int(part) for part in found[1].split('.')) if found else ()


def match(facts):
    """(the fault this report looks like, whether it came after the fix), or None."""
    for fault in FAULTS:
        if fault.looks_like(facts):
            return fault, bool(fault.fixed and facts.beta >= fault.fixed)
    return None


def dotted(numbers):
    return '.'.join(str(number) for number in numbers)


def describe(facts):
    """The line summary.py prints, and the last two columns of a ledger row."""
    found = match(facts)
    if not found:
        small = drain(facts)
        if small:
            return 'no known fault', f'sleep drain {small} mA | mild'
        return 'no known fault: look at it', '… | …'
    fault, returned = found
    if returned:
        note = f'{RETURNED} in {dotted(fault.fixed)}: look at it'
        return f'{fault.number} {fault.title}, {note}', f'{fault.title} | **{fault.number}** after its fix, open'
    state = f'FIXED {dotted(fault.fixed)}' if fault.fixed else 'open'
    return f'{fault.number} {fault.title} ({state})', f'{fault.title} | **{fault.number}** {state}'

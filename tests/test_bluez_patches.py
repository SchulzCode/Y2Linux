"""The BlueZ patches must be ones a resumed build can take out of Buildroot again."""
import unittest
from pathlib import Path

PATCHES = Path(__file__).resolve().parents[1] / 'buildroot/patches/bluez5_utils'


class BlueZPatches(unittest.TestCase):
    def test_every_patch_can_be_removed_from_a_cached_tree(self):
        # modernize_buildroot.py deletes only `*-y2-*.patch`; another name would stay applied.
        names = [patch.name for patch in PATCHES.glob('*.patch')]
        self.assertTrue(names)
        self.assertEqual([name for name in names if '-y2-' not in name], [])


if __name__ == '__main__':
    unittest.main()

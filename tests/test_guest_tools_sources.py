"""Check source rules for the guest tools that the compiler cannot see."""
from pathlib import Path
import re
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from guest_tools import PROGRAMS

SOURCE = ROOT / "guest-tools"


class Sources(unittest.TestCase):
    def test_every_program_is_built_bundled_and_inlines_its_own_icon(self):
        built = re.findall(r"^add_guest_tool\((\w+)\n    (\w+)\.c\n    (\w+)\.r\)",
                           (SOURCE / "CMakeLists.txt").read_text(), re.M)
        self.assertEqual({name: (stem, stem) for name, stem, _ in PROGRAMS.values()},
                         {name: (c, r) for name, c, r in built})
        stems = {stem for _, stem, _ in PROGRAMS.values()}
        self.assertEqual({path.stem for path in SOURCE.glob("*.[cr]")}, stems)
        self.assertEqual({path.name for path in (SOURCE / "icons").iterdir()},
                         {f"{stem}_icon.r" for stem in stems})
        for stem in stems:
            self.assertEqual(re.findall(r'#include "(icons/[^"]+)"', (SOURCE / f"{stem}.r").read_text()),
                             [f"icons/{stem}_icon.r"])

    def test_set_time_zone_reports_only_through_the_guarded_host_call(self):
        self.assertIn("gt_emit_guest_tools_installed(", (SOURCE / "set_time_zone.c").read_text())
        common = (ROOT / "kit/GuestTools/guest_tools_common.h").read_text()
        body = common[common.index("Boolean gt_emit_guest_tools_installed("):]
        self.assertLess(body.index("if (!gt_host_present())"), body.index("CallUniversalProc("))
    def test_dock_keeps_its_clean_room_notice(self):
        self.assertIn("Zero code, resources, or structure from dadanobel/ptolemy-dock",
                      (SOURCE / "sheepstation_dock.c").read_text())

if __name__ == "__main__":
    unittest.main()

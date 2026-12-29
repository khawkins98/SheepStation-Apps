"""Run the Dock's placement from its real source on the host."""
from pathlib import Path
import subprocess
import tempfile
import unittest

SOURCE = Path(__file__).resolve().parents[1] / "guest-tools"
COMMON = r'''
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define CHECK(c) do { if (!(c)) { puts("FAIL " #c); return 1; } } while (0)
typedef int Boolean; typedef int32_t SInt32, Fract; typedef uint32_t UInt32;
enum { false, true };
'''
DOCK = r'''
typedef struct { short top, left, bottom, right; } Rect;
enum { kDockWidth = 564, kDockHeight = 44 };
/*BODY*/
static int at(short w, short h, short x, short y) {
    Rect r = dock_bounds((Rect){0, 0, h, w});
    return r.left == x && r.top == y && r.right == x + 564 && r.bottom == y + 44;
}
int main(void) {
    CHECK(at(640, 480, 38, 421));
    CHECK(at(800, 600, 118, 541));
    CHECK(at(1024, 768, 230, 709));
    CHECK(at(1920, 1080, 678, 1021));
    CHECK(at(512, 384, 8, 325));   /* narrower than the Dock: keep its left end reachable */
    CHECK(at(640, 80, 38, 44));    /* never under the menu bar */
    return 0;
}
'''

def function(text, name):
    start = text.rindex("\nstatic ", 0, text.index(f" {name}(")) + 1
    return text[start:text.index("\n}\n", start) + 3]


class Fixes(unittest.TestCase):
    def run_c(self, harness, body):
        with tempfile.TemporaryDirectory(prefix="guest-tool-fixes-") as temp:
            source = Path(temp) / "test.c"
            source.write_text(COMMON + harness.replace("/*BODY*/", body))
            subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", source, "-o", f"{temp}/test"],
                           check=True, timeout=30)
            done = subprocess.run([f"{temp}/test"], capture_output=True, text=True, timeout=10)
            self.assertEqual(done.returncode, 0, done.stdout)

    def test_dock_opens_at_the_bottom_centre(self):
        text = (SOURCE / "sheepstation_dock.c").read_text()
        self.run_c(DOCK, function(text, "dock_bounds"))
        # Before InitGraf, screenBits is empty and the Dock lands under the menu bar.
        main = text[text.index("\nint main(void)"):]
        self.assertLess(main.index("gt_init_toolbox();"), main.index("qd.screenBits"))


if __name__ == "__main__":
    unittest.main()

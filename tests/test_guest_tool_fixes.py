"""Run the Dock's placement and Set Time Zone's store from the real sources on the host."""
from pathlib import Path
import re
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
typedef struct { short v, h; } Point;
enum { kDockWidth = 564, kDockHeight = 44 };
/*BODY*/
/*POPUP*/
static int at(short w, short h, short x, short y) {
    Rect r = dock_bounds((Rect){0, 0, h, w});
    return r.left == x && r.top == y && r.right == x + 564 && r.bottom == y + 44;
}
static int pops(Rect button, short width, short height, short w, short h, short x, short y) {
    Point p = popup_origin(button, width, height, (Rect){0, 0, h, w});
    return p.h == x && p.v == y;
}
int main(void) {
    CHECK(at(640, 480, 38, 421));
    CHECK(at(800, 600, 118, 541));
    CHECK(at(1024, 768, 230, 709));
    CHECK(at(1920, 1080, 678, 1021));
    CHECK(at(512, 384, 8, 325));   /* narrower than the Dock: keep its left end reachable */
    CHECK(at(640, 80, 38, 44));    /* never under the menu bar */
    /* The bottom Dock: above the button, or beside it when the menu is too tall. */
    CHECK(pops((Rect){432, 122, 454, 230}, 200, 408, 640, 480, 122, 22));
    CHECK(pops((Rect){432, 122, 454, 230}, 200, 424, 640, 480, 234, 22));
    CHECK(pops((Rect){432, 420, 454, 518}, 160, 900, 640, 480, 256, 22));
    CHECK(pops((Rect){720, 314, 742, 422}, 200, 424, 1024, 768, 314, 294));
    CHECK(pops((Rect){60, 314, 82, 422}, 200, 424, 1024, 768, 314, 84));   /* room below */
    return 0;
}
'''
ZONE = r'''
typedef struct { Fract latitude, longitude; union { signed char dlsDelta; SInt32 gmtDelta; } u; } MachineLocation;
typedef struct { SInt32 gmt_offset_seconds; Boolean dst; char tz_name[64];
    Boolean has_city; SInt32 latitude_seconds, longitude_seconds; } HostTimezone;
enum { kMaxGmtOffsetSeconds = 86400, kMaxLatitudeSeconds = 324000, kMaxLongitudeSeconds = 648000 };
static MachineLocation pram; static int keeps, reads;
static void WriteLocation(const MachineLocation *l) { if (keeps) pram = *l; }
static void ReadLocation(MachineLocation *l) { if (reads) *l = pram; }
/*BODY*/
static Boolean store(SInt32 offset, Boolean dst, int keep, int read) {
    HostTimezone tz = {offset, dst, "X", true, 175920, 8400}; /* Paris */
    pram = (MachineLocation){0x11111111, 0x22222222, {.gmtDelta = 0}}; keeps = keep; reads = read;
    return store_time_zone(pram, &tz);
}
static Boolean store_city(Fract lat, Fract lon, Boolean has_city) {
    HostTimezone tz = {3600, false, "CET", has_city, 189060, 48240}; /* Berlin */
    pram = (MachineLocation){lat, lon, {.gmtDelta = 0}}; keeps = reads = 1;
    return store_time_zone(pram, &tz);
}
static HostTimezone got;
static Boolean parse(const char *city) {
    char text[512];
    snprintf(text, sizeof text, "SHEEPSTATION-TIMEZONE/1\rGMT_OFFSET_SECONDS=3600\rDST=0\rTZ_NAME=CET\r%s", city);
    return parse_host_timezone(text, strlen(text), &got);
}
static UInt32 fract(SInt32 seconds) { return (UInt32)fract_from_arc_seconds(seconds); }
int main(void) {
    CHECK(store(37800, true, 1, 1) && (UInt32)pram.u.gmtDelta == 0x800093A8u);
    CHECK(pram.latitude == 0x11111111 && pram.longitude == 0x22222222);
    CHECK(store(-12600, false, 1, 1) && (UInt32)pram.u.gmtDelta == 0x00FFCEC8u);
    CHECK(!store(-12600, false, 0, 1));  /* the write was dropped */
    CHECK(!store(0, true, 0, 1));        /* only daylight saving differs */
    CHECK(!store(3600, false, 1, 0));    /* the read returned nothing */
    CHECK(store(0, false, 0, 1));        /* already set: nothing was lost */

    /* Apple's own values for Berlin and Zurich, from Date & Time's city list. */
    CHECK(fract(189060) == 0x25585E0E && fract(48240) == 0x09876543);
    CHECK(fract(170580) == 0x21B1DF62 && fract(30780) == 0x06147AE1);
    CHECK(fract(0) == 0 && fract(1) == 3314 && fract(-1) == (UInt32)-3314);
    CHECK(fract(324000) == 0x40000000 && fract(-324000) == 0xC0000000);   /* poles */
    CHECK(fract(-648000) == 0x80000000 && fract(648000) == 0x80000000);   /* one meridian */
    CHECK(fract(647999) == 0x7FFFF30E && fract(-647999) == 0x80000CF2);

    CHECK(store_city(0, 0, true) && pram.latitude == 0x25585E0E && pram.longitude == 0x09876543);
    CHECK(store_city(0, 0, false) && pram.latitude == 0 && pram.longitude == 0);
    CHECK(store_city(5, 0, true) && pram.latitude == 5 && pram.longitude == 0);  /* never replaced */
    CHECK(store_city(0, 5, true) && pram.latitude == 0 && pram.longitude == 5);

    CHECK(parse("") && !got.has_city);
    CHECK(parse("LATITUDE_SECONDS=175920\rLONGITUDE_SECONDS=-8400\r") && got.has_city &&
          got.latitude_seconds == 175920 && got.longitude_seconds == -8400);
    CHECK(parse("LATITUDE_SECONDS=-324000\rLONGITUDE_SECONDS=648000\r"));
    CHECK(!parse("LATITUDE_SECONDS=1\r") && !parse("LONGITUDE_SECONDS=1\r"));
    CHECK(!parse("LATITUDE_SECONDS=1\rLATITUDE_SECONDS=1\rLONGITUDE_SECONDS=1\r"));
    CHECK(!parse("LATITUDE_SECONDS=1\rLONGITUDE_SECONDS=1\rLONGITUDE_SECONDS=1\r"));
    CHECK(!parse("LATITUDE_SECONDS=324001\rLONGITUDE_SECONDS=0\r"));
    CHECK(!parse("LATITUDE_SECONDS=-324001\rLONGITUDE_SECONDS=0\r"));
    CHECK(!parse("LATITUDE_SECONDS=0\rLONGITUDE_SECONDS=648001\r"));
    CHECK(!parse("LATITUDE_SECONDS=0\rLONGITUDE_SECONDS=-648001\r"));
    CHECK(!parse("LATITUDE_SECONDS=99999999999999999999\rLONGITUDE_SECONDS=0\r"));
    CHECK(!parse("LATITUDE_SECONDS=\rLONGITUDE_SECONDS=0\r") && !parse("LATITUDE_SECONDS=1.5\rLONGITUDE_SECONDS=0\r"));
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
        self.run_c(DOCK.replace("/*POPUP*/", function(text, "popup_origin")), function(text, "dock_bounds"))
        # Before InitGraf, screenBits is empty and the Dock lands under the menu bar.
        main = text[text.index("\nint main(void)"):]
        self.assertLess(main.index("gt_init_toolbox();"), main.index("qd.screenBits"))
        # A menu opened after TrackControl, on mouse-up, closes by itself.
        self.assertLess(main.index("!open_button_menu(&ui, ctrl)"), main.index("TrackControl(ctrl"))

    def test_dock_folder_menus_are_submenus_with_their_own_ids(self):
        text = (SOURCE / "sheepstation_dock.c").read_text()
        number = lambda name: int(re.search(rf"{name} = (\d+)", text).group(1))
        base, count = number("kFolderMenuBaseID"), number("kFolderMenuCount")
        self.assertLessEqual(base + count - 1, 235)
        self.assertTrue({128, number("kFileMenuID"), number("kDockMenuID")}.isdisjoint(range(base, base + count)))
        # The menu bar must not open a pop-up: the mouse is already up by then.
        choice = function(text, "handle_menu_choice")
        self.assertNotIn("PopUpMenuSelect", choice)
        self.assertNotIn("open_button_menu", choice)

    def test_dock_quits_when_the_finder_asks(self):
        text = (SOURCE / "sheepstation_dock.c").read_text()
        # Each event loop must pass on the Quit event, or Shut Down and Restart wait for ever.
        loops = text.split("WaitNextEvent(everyEvent")[1:]
        self.assertEqual(len(loops), 2)
        for loop in loops:
            self.assertRegex(loop, r"case kHighLevelEvent:\s+AEProcessAppleEvent\(&ev\);")
        self.assertIn("while (!done && !ui->done)", text)
        self.assertRegex(text, r"AEInstallEventHandler\(kCoreEventClass, kAEQuitApplication, "
                               r"quit_handler, \(long\)&ui\.done, false\)")

    def test_set_time_zone_reports_only_a_stored_zone(self):
        text = (SOURCE / "set_time_zone.c").read_text()
        self.run_c(ZONE, "".join(function(text, name) for name in (
            "parse_signed_int32", "parse_host_timezone", "fract_from_arc_seconds", "store_time_zone")))
        main = text[text.index("\nint main(void)"):]
        failure = main[main.index("if (!store_time_zone("):main.index("gt_emit_guest_tools_installed(")]
        self.assertIn("return 0;", failure)


if __name__ == "__main__":
    unittest.main()

"""Run the Dock's own functions and the whole of Set Time Zone on the host."""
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
#define main tool_main
#define pascal
#define ReadLocation host_ReadLocation   /* the C library may have either name */
#define WriteLocation host_WriteLocation
typedef signed char SInt8; typedef uint8_t UInt8; typedef uint16_t UInt16; typedef short OSErr;
typedef unsigned char Str255[256]; typedef const unsigned char *ConstStr255Param;
typedef void *UniversalProcPtr;
typedef struct { int unused; } FSSpec;
enum { noErr = 0, fnfErr = -43, kAlertStopAlert, kAlertNoteAlert, kGtHostCallOpcode = 0xfe67, kGtHandshakeProcInfo = 0x3f1 };
static char document[512], last_confirm_expl[256], host_tz_name[64];
static int writes, installed, stops, confirm = 1, doc_err = noErr;
static unsigned char writable = 1, host_present = 0, host_tz_valid = 0, host_tz_dst = 0;
static SInt32 host_tz_offset = 0;
static uint32_t host_tz_magic = 0x53040000u, host_tzname_magic = 0x53050000u;
static void gt_init_toolbox(void) {}
static Boolean gt_boot_volume_is_writable(void) { return writable; }
static unsigned char gt_host_present(void) { return host_present; }
static void MakeDataExecutable(void *p, size_t n) { (void)p; (void)n; }
static OSErr gt_document_beside_me(ConstStr255Param n, FSSpec *s) { (void)n; (void)s; return doc_err; }
static OSErr gt_read_file_text(FSSpec *s, char *buf, size_t cap, size_t *len) {
    (void)s; snprintf(buf, cap, "%s", document); *len = strlen(buf); return noErr; }
static void gt_alert(int kind, ConstStr255Param a, ConstStr255Param b) {
    (void)a; (void)b; stops += kind == kAlertStopAlert; }
static Boolean gt_confirm(ConstStr255Param a, ConstStr255Param b, ConstStr255Param c, ConstStr255Param d) {
    size_t n = b ? b[0] : 0; (void)a; (void)c; (void)d;
    if (n >= sizeof last_confirm_expl) n = sizeof last_confirm_expl - 1;
    if (b) memcpy(last_confirm_expl, b + 1, n);
    last_confirm_expl[n] = '\0';
    return confirm; }
static void gt_cstr_to_pstr(const char *c, unsigned char *p) {
    size_t n = c ? strlen(c) : 0; if (n > 255) n = 255;
    if (n > 0) memcpy(p + 1, c, n); p[0] = (unsigned char)n; }
static void gt_emit_guest_tools_installed(unsigned long a, Boolean b, Boolean c) {
    (void)a; (void)b; (void)c; installed++; }
static void CallUniversalProc(UniversalProcPtr upp, uint32_t info, unsigned char *pstr, UInt32 out[4]) {
    char q[256]; size_t n = pstr[0]; (void)upp; (void)info;
    memcpy(q, pstr + 1, n); q[n] = '\0';
    memset(out, 0, 4 * sizeof(UInt32));
    if (strcmp(q, "[SHEEPSTATION-SETTINGS]timezone") == 0) {
        if (!host_tz_valid && host_tz_magic == 0x53040000u) return;
        out[0] = host_tz_magic | (host_tz_valid ? 1u : 0u) | (host_tz_dst ? 2u : 0u);
        out[1] = (UInt32)host_tz_offset;
    } else if (strncmp(q, "[SHEEPSTATION-SETTINGS]tzname:", 30) == 0) {
        size_t chunk = (size_t)(q[30] - '0'), total = strlen(host_tz_name), off = chunk * 12u;
        size_t clen = (off < total) ? (total - off > 12u ? 12u : total - off) : 0u;
        if (host_tzname_magic != 0x53050000u) { out[0] = host_tzname_magic; return; }
        out[0] = host_tzname_magic | ((UInt32)(total & 0xffu) << 8) | (UInt32)(clen & 0xffu);
        for (size_t i = 0; i < clen; i++) {
            out[1u + i / 4u] |= ((UInt32)(unsigned char)host_tz_name[off + i]) << (24u - 8u * (i % 4u));
        }
    }
}
/*BODY*/
#undef main
static MachineLocation pram; static int keeps, reads;
void WriteLocation(const MachineLocation *l) { writes++; if (keeps) pram = *l; }
void ReadLocation(MachineLocation *l) { if (reads) *l = pram; }
static int run(Fract lat, Fract lon, int keep, int yes) {
    snprintf(document, sizeof document, "SHEEPSTATION-TIMEZONE/1\rGMT_OFFSET_SECONDS=3600\rDST=0\r"
             "TZ_NAME=CET\rLATITUDE_SECONDS=189060\rLONGITUDE_SECONDS=48240\r");
    pram = (MachineLocation){lat, lon, {.gmtDelta = 0}};
    keeps = keep; confirm = yes; reads = 1; writes = installed = stops = 0;
    return tool_main();
}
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
static Boolean parse_offset(const char *seconds) {
    char text[128];
    snprintf(text, sizeof text, "SHEEPSTATION-TIMEZONE/1\rGMT_OFFSET_SECONDS=%s\rDST=0\rTZ_NAME=X\r", seconds);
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

    /* The whole program: a saved city survives, and only a stored zone is reported. */
    CHECK(run(0x11111111, 0x22222222, 1, 1) == 0 && installed == 1 && stops == 0);
    CHECK(pram.latitude == 0x11111111 && pram.longitude == 0x22222222 && pram.u.gmtDelta == 3600);
    CHECK(run(0, 0, 1, 1) == 0 && installed == 1 && pram.latitude == 0x25585E0E);
    CHECK(run(0, 0, 0, 1) == 0 && installed == 0 && stops == 1);
    CHECK(run(0, 0, 1, 0) == 0 && installed == 0 && writes == 0);   /* Cancel */

    /* Locked boot volume (e.g. Apple 9.2.2 CD) fails cleanly with no PRAM write. */
    writable = 0;
    CHECK(run(0, 0, 1, 1) == 0 && stops == 1 && writes == 0 && installed == 0);
    writable = 1;

    /* Guarded 0xfe67 host timezone query (multi-chunk tzname, no Host Time Zone file). */
    host_present = 1; host_tz_valid = 1; host_tz_dst = 1; host_tz_offset = -25200;
    snprintf(host_tz_name, sizeof host_tz_name, "America/Los_Angeles");
    doc_err = fnfErr;
    CHECK(run(0, 0, 1, 1) == 0 && installed == 1 && stops == 0);
    CHECK((UInt32)pram.u.gmtDelta == 0x80FF9D90u && pram.latitude == 0 && pram.longitude == 0);
    CHECK(strstr(last_confirm_expl, "America/Los_Angeles") != NULL);

    /* 36-char max (3 chunks * 12 bytes) and empty tzname -> "UTC" fallback. */
    snprintf(host_tz_name, sizeof host_tz_name, "123456789012345678901234567890123456");
    CHECK(run(0, 0, 1, 1) == 0 && strstr(last_confirm_expl, "123456789012345678901234567890123456") != NULL);
    host_tz_name[0] = '\0';
    CHECK(run(0, 0, 1, 1) == 0 && strstr(last_confirm_expl, "(UTC)") != NULL);

    /* Invalid 0xfe67 reply or out-of-range offset falls back to Host Time Zone. */
    doc_err = noErr;
    host_tz_offset = 86401;
    CHECK(run(0, 0, 1, 1) == 0 && installed == 1 && pram.latitude == 0x25585E0E);
    host_tz_offset = -25200; host_tz_valid = 0;
    CHECK(run(0, 0, 1, 1) == 0 && installed == 1 && pram.latitude == 0x25585E0E);
    host_tz_magic = 0x12340000u;
    CHECK(run(0, 0, 1, 1) == 0 && installed == 1 && pram.latitude == 0x25585E0E);
    host_present = 0; host_tz_magic = 0x53040000u;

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

    CHECK(parse_offset("86400") && parse_offset("-86400") && !parse_offset("86401") && !parse_offset("-86401"));
    CHECK(parse("") && !got.has_city);
    CHECK(parse("LATITUDE_SECONDS=175920\rLONGITUDE_SECONDS=-8400\r") && got.has_city &&
          got.latitude_seconds == 175920 && got.longitude_seconds == -8400);
    CHECK(parse("LATITUDE_SECONDS=-324000\rLONGITUDE_SECONDS=648000\r"));
    CHECK(!parse("LATITUDE_SECONDS=1\r") && !parse("LONGITUDE_SECONDS=1\r"));
    CHECK(!parse("LATITUDE_SECONDS=1\rLATITUDE_SECONDS=1\rLONGITUDE_SECONDS=1\r"));
    CHECK(!parse("LATITUDE_SECONDS=1\rLONGITUDE_SECONDS=1\rLONGITUDE_SECONDS=1\r"));
    CHECK(parse("LATITUDE_SECONDS=324000\rLONGITUDE_SECONDS=-648000\r"));
    CHECK(!parse("LATITUDE_SECONDS=324001\rLONGITUDE_SECONDS=0\r"));
    CHECK(!parse("LATITUDE_SECONDS=-324001\rLONGITUDE_SECONDS=0\r"));
    CHECK(!parse("LATITUDE_SECONDS=0\rLONGITUDE_SECONDS=648001\r"));
    CHECK(!parse("LATITUDE_SECONDS=0\rLONGITUDE_SECONDS=-648001\r"));
    CHECK(!parse("LATITUDE_SECONDS=99999999999999999999\rLONGITUDE_SECONDS=0\r"));
    CHECK(!parse("LATITUDE_SECONDS=\rLONGITUDE_SECONDS=0\r") && !parse("LATITUDE_SECONDS=1.5\rLONGITUDE_SECONDS=0\r"));
    return 0;
}
'''


FOLDERS = r'''
typedef unsigned char Str255[256]; typedef const unsigned char *ConstStr255Param;
typedef short OSErr; typedef UInt32 OSType;
typedef struct { short vRefNum; long parID; unsigned char name[64]; } FSSpec;
typedef struct { OSType fdType; short fdFlags; } FInfo;
typedef union { struct { short ioVRefNum, ioFDirIndex; long ioDirID; unsigned char *ioNamePtr;
    unsigned char ioFlAttrib; FInfo ioFlFndrInfo; } hFileInfo; } CInfoPBRec;
typedef struct { int count; Str255 text[80]; int dim; } Menu, *MenuHandle;
typedef struct { int unused; } AppleEvent;
#define pascal
enum { noErr = 0, fnfErr = -43, userCanceledErr = -128, kOnSystemDisk = 0, kDontCreateFolder = 0,
       kDirectoryAttr = 0x10, kDockControlPanelsItem = 2, kDockAppleMenuItem, kDockAppsItem = 5,
       kFolderMenuCount = 3, kMaxMenuEntries = 64, kControlPanelFolderType = 1, kAppleMenuFolderType,
       kDesktopFolderType, kApplicationsFolderType };
/* Desktop and Applications: an alias has its Finder type, and "Gone" is on an ejected disc. */
static const struct { long dir; const char *name; OSType type; int alias; } files[] = {
    {3, "Mail", 'adrp', 1}, {3, "Notes", 'TEXT', 0}, {3, "Gone", 'adrp', 1}, {3, "-Dash", 'APPL', 0},
    {3, "Papers", 0, 0}, {3, "Letter", 'ttro', 1}, {4, "SimpleText", 'APPL', 0},
    {1, "Memory", 'APPC', 0}, {1, "Gone", 'adrp', 1}, {1, "Papers", 0, 0}};
enum { FILES = sizeof files / sizeof files[0] };
static int resolved, resolve_error; static char opened[64], launched[64];
static void pstr(unsigned char *p, const char *c) { p[0] = strlen(c); memcpy(p + 1, c, p[0]); }
static int find(const FSSpec *s) {
    for (int i = 0; i < FILES; i++) if (files[i].dir == s->parID && s->name[0] == strlen(files[i].name) &&
        !memcmp(s->name + 1, files[i].name, s->name[0])) return i;
    return -1; }
static Boolean get_self_spec(FSSpec *s) { memset(s, 0, sizeof *s); return true; }
static OSErr FindFolder(int d, OSType t, int c, short *v, long *dir) { (void)d; (void)c; *v = -1; *dir = t; return noErr; }
static OSErr FSMakeFSSpec(short v, long dir, ConstStr255Param n, FSSpec *s) {
    s->vRefNum = v; s->parID = dir; memcpy(s->name, n, n[0] + 1); return noErr; }
static OSErr PBGetCatInfoSync(CInfoPBRec *p) {
    int left = p->hFileInfo.ioFDirIndex;
    for (int i = 0; i < FILES; i++) if (files[i].dir == p->hFileInfo.ioDirID && --left == 0) {
        pstr(p->hFileInfo.ioNamePtr, files[i].name);
        p->hFileInfo.ioFlAttrib = files[i].type ? 0 : kDirectoryAttr;
        p->hFileInfo.ioFlFndrInfo = (FInfo){files[i].type, files[i].alias ? (short)0x8000 : 0};
        return noErr; }
    return fnfErr; }
/* "Mail" is an alias to "Real Mail"; other names stand for themselves. */
static OSErr ResolveAliasFile(FSSpec *s, Boolean chain, Boolean *folder, Boolean *was) {
    int i = find(s); (void)chain; resolved++;
    *folder = i >= 0 && files[i].type == 0; *was = i >= 0 && files[i].alias;
    if (resolve_error) return resolve_error;
    if (i >= 0 && !strcmp(files[i].name, "Mail")) pstr(s->name, "Real Mail");
    return noErr; }
static OSErr FSpGetFInfo(const FSSpec *s, FInfo *f) {
    int i = find(s); f->fdType = i < 0 ? 'APPL' : files[i].type; f->fdFlags = 0;
    return i >= 0 && files[i].type == 0 ? fnfErr : noErr; }
static OSErr launch_or_open_spec(const FSSpec *s, Boolean app) {
    char *out = app ? launched : opened; memcpy(out, s->name + 1, s->name[0]); out[s->name[0]] = 0; return noErr; }
static OSErr gt_open_in_finder(const FSSpec *s) { snprintf(opened, sizeof opened, "folder %ld", s->parID); return noErr; }
static int CountMItems(MenuHandle m) { return m->count; }
static void DeleteMenuItem(MenuHandle m, int i) { m->count--; memmove(m->text + i - 1, m->text + i, (m->count - i + 1) * 256); }
static void AppendMenu(MenuHandle m, ConstStr255Param t) { memcpy(m->text[m->count++], t, 2); }
static void SetMenuItemText(MenuHandle m, short i, ConstStr255Param t) { memcpy(m->text[i - 1], t, t[0] + 1); }
static void DisableItem(MenuHandle m, short i) { m->dim = i; }
/*BODY*/
static FolderMenu f; static Menu menu;
static int item(const char *title) {
    for (int i = 0; i < menu.count; i++) if (menu.text[i][0] == strlen(title) &&
        !memcmp(menu.text[i] + 1, title, menu.text[i][0])) return i + 1;
    return 0; }
static void pick(const char *title) { opened[0] = launched[0] = 0; choose_folder_item(&f, item(title)); }
int main(void) {
    Boolean done = false;
    CHECK(handle_quit_ae(NULL, NULL, (long)&done) == noErr && done);

    f.menu = &menu;
    fill_folder_menu(&f, 2); fill_folder_menu(&f, 2);
    CHECK(resolved == 0);           /* listing must not mount, prompt or wait */
    CHECK(menu.count == 6);         /* two fixed items, three Desktop applications, SimpleText */
    CHECK(item("Mail") && item("Gone") && !item("Notes") && !item("Papers") && !item("Letter"));
    CHECK(item(" -Dash") && !item("-Dash"));   /* a leading hyphen draws a divider */
    pick("Mail");       CHECK(!strcmp(launched, "Real Mail") && !opened[0]);
    pick(" -Dash");     CHECK(!strcmp(launched, "-Dash") && !opened[0]);
    pick("SimpleText"); CHECK(!strcmp(launched, "SimpleText") && !opened[0]);
    opened[0] = launched[0] = 0;
    choose_folder_item(&f, 2); choose_folder_item(&f, 7); choose_folder_item(&f, 0);
    CHECK(!opened[0] && !launched[0]);
    choose_folder_item(&f, 1);      CHECK(!strcmp(opened, "folder 3"));
    resolve_error = userCanceledErr; pick("Gone"); CHECK(!opened[0] && !launched[0]);
    resolve_error = fnfErr;          pick("Gone"); CHECK(!strcmp(opened, "Gone") && !launched[0]);
    resolve_error = 0;

    fill_folder_menu(&f, 0);
    CHECK(menu.count == 5 && item("Memory") && item("Gone") && item("Papers"));
    pick("Memory"); CHECK(!strcmp(opened, "Memory") && !launched[0]);
    pick("Papers"); CHECK(!strcmp(opened, "Papers") && !launched[0]);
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
            subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-Wno-multichar", source, "-o", f"{temp}/test"],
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

    def test_dock_lists_without_resolving_and_opens_the_picked_item(self):
        text = (SOURCE / "sheepstation_dock.c").read_text()
        types = text[text.index("typedef struct {\n    MenuHandle menu;"):text.index("typedef struct {\n    WindowPtr window;")]
        body = types + "".join(function(text, name) for name in (
            "same_fsspec", "append_literal_menu_item", "scan_folder_items", "fill_folder_menu",
            "choose_folder_item", "handle_quit_ae"))
        body = re.sub(r'"\\p([^"]*)"', lambda m: f'"\\x{len(m[1]):02x}" "{m[1]}"', body)
        self.run_c(FOLDERS, body)

    def test_set_time_zone_reports_only_a_stored_zone(self):
        text = (SOURCE / "set_time_zone.c").read_text()
        text = text.replace('#include "guest_tools_common.h"', "").replace('"\\p', '"')
        self.run_c(ZONE, text)


if __name__ == "__main__":
    unittest.main()

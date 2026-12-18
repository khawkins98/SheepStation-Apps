/* Private QuickDraw regression. Compare the same corner in both modes. */
#include "LabKit.h"
#include "Platinum.h"

enum { Next = 1, Direct, Width = 320, Height = 176, Side = 16 };
static const LabItem menu[] = {
    {"Next Corner", 'N', Next}, {"Draw Directly", 'D', Direct},
    {"Quit", 'Q', LabQuit}, {0}
};
static const Rect source = {0, 0, Height, Width};
static const Rect field = {48, 24, 48 + Height, 24 + Width};
static GWorldPtr buffer;
static int corner;

static void draw(int x, int y)
{
    boxFill(x, y, Width, Height, ink);
    boxFill(x, y, Width, 4, 0xe9aa58);
    boxFill(x, y + Height - 4, Width, 4, 0x7dc7ae);
    boxFill(x, y + 4, 4, Height - 8, 0xe48679);
    boxFill(x + Width - 4, y + 4, 4, Height - 8, 0x8dbce3);
    int dx = (corner == 1 || corner == 2) ? Width - Side : 0;
    int dy = corner >= 2 ? Height - Side : 0;
    boxFill(x + dx, y + dy, Side, Side, paper);
}

static int buffered(void)
{
    if (LabValue(Direct) || !buffer) return 0;
    PixMapHandle pixels = GetGWorldPixMap(buffer);
    if (!pixels || !LockPixels(pixels)) return 0;

    CGrafPtr saved;
    GDHandle device;
    GetGWorld(&saved, &device);
    SetGWorld(buffer, NULL);
    draw(0, 0);
    SetGWorld(saved, device);

    /* Keep the destination's update clip. Only the destination rectangle
       includes the inset. Black on white preserves indexed colour copies. */
    RGBColor fg, bg;
    GetForeColor(&fg);
    GetBackColor(&bg);
    ForeColor(blackColor);
    BackColor(whiteColor);
    CopyBits(&((GrafPtr)buffer)->portBits, &((GrafPtr)saved)->portBits,
             &source, &field, srcCopy, NULL);
    RGBForeColor(&fg);
    RGBBackColor(&bg);
    UnlockPixels(pixels);
    return 1;
}

static void paintWindow(void)
{
    int used = buffered();
    if (!used) draw(field.left, field.top);
    boxFill(24, 230, Width, 24, LabSurface());
    font(12, normal, LabText());
    label(24, 247, used ? "Buffered" : LabValue(Direct) ? "Direct" : "Direct (fallback)");
}

static void command(int id)
{
    if (id == Next) corner = (corner + 1) % 4;
    LabRefresh();
}

int main(void)
{
    if (!LabBegin("EdgeTest", 368, 262, menu) ||
        !LabButton(Next, "Next Corner", 24, 12, 118) ||
        !LabCheck(Direct, "Draw Directly", 168, 12, 176)) return 1;
    if (NewGWorld(&buffer, 0, &source, NULL, NULL, 0)) buffer = NULL;
    LabRun((LabActions){.paint = paintWindow, .command = command});
    if (buffer) DisposeGWorld(buffer);
    return 0;
}

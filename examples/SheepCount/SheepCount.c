#include "LabKit.h"
#include "Platinum.h"

enum { Count = 1, Reset };
static const LabItem menu[] = {
    {"Count", 'K', Count},
    {"Reset", 'R', Reset},
    {"Quit", 'Q', LabQuit},
    {0}
};
static unsigned long sheep;

static void drawCount(void)
{
    boxFill(0, 0, 240, 100, LabSurface());
    font(16, bold, LabText());
    label(20, 34, "Sheep");
    number(220, 34, sheep);
}

static void command(int id)
{
    if (id == Count) ++sheep;
    if (id == Reset) sheep = 0;
    LabEnable(Reset, sheep != 0);
    LabRefresh();
}

int main(void)
{
    if (!LabBegin("SheepCount 1", 240, 100, menu)) return 1;
    if (!LabButton(Count, "Count", 20, 58, 92) ||
        !LabButton(Reset, "Reset", 128, 58, 92)) return 1;
    command(Reset);
    LabRun((LabActions){.paint = drawCount, .command = command});
    return 0;
}

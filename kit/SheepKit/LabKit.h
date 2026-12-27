#ifndef LAB_KIT_H
#define LAB_KIT_H
#include <Multiverse.h>
#ifdef __cplusplus
extern "C" {
#endif
/* One document window per process. Positive IDs route menu items, keys
   and controls through the same command callback. Zero is reserved. */
typedef struct {
 const char *title;
 int key, id;
} LabItem;
typedef struct {
 void (*paint)(void);
 void (*command)(int id);
 void (*click)(Point local);
 void (*key)(int character);
 unsigned (*idle)(void);
} LabActions;
enum { LabQuit=32767 };
/* Select an alternate content size before positioning a fixed-size document. */
int LabBeginSized(const char *title,short *w,short *h,short smallW,short smallH,const LabItem *items);
int LabBegin(const char *title,short width,short height,const LabItem *items);
int LabButton(int id,const char *label,int x,int y,int width);
int LabCheck(int id,const char *label,int x,int y,int width);
int LabTabs(int id,const char **labels,int count,int x,int y,int width,int height);
void LabTitle(int id,const char *label);
void LabVisible(int id,int visible);
void LabEnable(int id,int enabled);
int LabValue(int id);
void LabSet(int id,int value);
WindowPtr LabWindow(void);
/* Window ordering only. Check the front process separately for global actions. */
#ifdef LAB_PALETTE
int LabDocumentFront(void);
#else
#define LabDocumentFront() (FrontWindow()==LabWindow())
#endif
void LabRenameCommand(int id,const char *label);
void LabRefresh(void);
/* Paint before TextEdit. The content rectangle excludes the frame. */
void LabFieldFrame(int x,int y,int width,int height,int focused);
enum { LabKeepEditing, LabSaveFirst, LabDontSave };
int LabAskSave(const char *title);
int LabScroll(int id,int x,int y,int h,int page);
void LabRange(int id,int top,int max);
void LabEditMenu(void);
/* Optional Edit menu using application command IDs, like the File menu.
   Keep the table alive for LabRun. A dash reserves a separator. */
int LabEditCommands(const LabItem *items,int (*available)(int id));
/* Return nonzero to consume an Edit menu item before the input field. */
void LabEditHandler(int (*handler)(int item));
unsigned LabModifiers(void);
void LabInvalidate(int x,int y,int w,int h);
/* Apply the active dialog brush to the current port around Control Manager
   calls so Appearance CDEFs do not erase with default whiteColor. */
struct RGBColor;
void LabThemeBackground(struct RGBColor *saved);
void LabRestoreBackground(const struct RGBColor *saved);
unsigned long LabSurface(void);
unsigned long LabText(void);
#ifdef LAB_PALETTE
/* Static lifetime. Register after LabRun shows the document, on first idle.
   Titles and preference names are short, fixed MacRoman strings. */
typedef struct {
 WindowPtr window;
 Rect bounds;
 const char *title,*prefs;
 OSType creator;
 int visible,item;
 void (*paint)(void);
 /* Optional content click in palette-local coordinates. LabWindow is
    restored as the current port before the callback runs. */
 void (*click)(Point);
} LabPalette;
int LabPaletteOpen(LabPalette *view,const char *name,char key,const char *prefs,
 OSType creator,int x,int y,int width,int height,int visible,void (*paint)(void));
void LabPaletteRefresh(LabPalette *);
void LabPaletteShow(LabPalette *);
#endif
void LabRun(LabActions actions);
#ifdef __cplusplus
}
#endif
#endif

#pragma once
#include <Multiverse.h>
/* One single-line MacRoman field, with a byte limit. */
int EditBegin(int x,int y,int width,int maxBytes);
void EditEnd(void);
void EditActivate(int active);
/* Keep field focus independent of window activation (for output selection). */
void EditFocus(int focused);
void EditIdle(void);
void EditDraw(void);
void EditSet(const char *text);
const char *EditRead(void);
void EditClick(Point p);
void EditType(int c);
int EditSelection(void);
/* Clear the selection without changing the Clipboard. */
void EditClear(void);
void EditMenu(int item);
/* Reserve a contiguous block for the single-line Edit menu. */
enum { FieldCut=301, FieldCopy, FieldPaste, FieldSelect, FieldClear };
int EditCommands(int (*available)(int));
int EditAvailable(int command);
void EditCommand(int command);

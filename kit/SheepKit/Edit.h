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
void EditMenu(int item);

#pragma once
#include "LabKit.h"
#include "Platinum.h"
#include "PackagePages.h"
#include "Pager.h"

/* AppearanceLib exports omitted from the pinned Multiversal headers.
   Keep the checkbox outside the focus ring. Reading a row and choosing
   software to install are independent actions. */
extern pascal LONGINT DrawThemeListBoxFrame(const Rect *, unsigned long);
extern pascal LONGINT DrawThemeFocusRect(const Rect *, Boolean);

static void packageList(int x,int y,int width,int height){
    Rect frame;
    SetRect(&frame,x,y,x+width,y+height);
    DrawThemeListBoxFrame(&frame,FrontWindow()==LabWindow());
    boxFill(x,y,width,height,paper);
}
static void packageHeading(int x,int y,int width,const char *title){
    bevel(x,y,width,19,LabSurface(),0);
    font(10,bold,LabText());
    label(x+7,y+14,title);
}
static void packageIcon(int x,int y,short id){
    Rect r;
    SetRect(&r,x,y,x+16,y+16);
    PlotIconID(&r,0,0,id);
}
static void packageFocus(int x,int y,int width,int height){
    Rect r;
    SetRect(&r,x+3,y+2,x+width-3,y+height-2);
    DrawThemeFocusRect(&r,FrontWindow()==LabWindow());
}

#pragma once
#include "LabKit.h"
#include "Platinum.h"
#include "PackagePages.h"
#include <stdio.h>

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
static void pager(ListPage page,int first,int limit){
    char s[32];
    int x=page.barX,y=page.barY,size=page.rows,right=pageNextX(page);
    bevel(x,y,PageButtonWidth,PageButtonHeight,LabSurface(),0);
    bevel(right,y,PageButtonWidth,PageButtonHeight,LabSurface(),0);
    font(10,bold,first?LabText():0x909090);label(x+13,y+15,"Previous");
    font(10,bold,first+size<limit?LabText():0x909090);label(right+22,y+15,"Next");
    sprintf(s,"%d / %d",first/size+1,(limit+size-1)/size);
    font(10,0,ink);label(x+(page.barWidth-TextWidth((Ptr)s,0,strlen(s)))/2,y+15,s);
}

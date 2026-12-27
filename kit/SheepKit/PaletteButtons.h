#pragma once
#include "LabKit.h"

/* Create while the palette is the current port. Track in its own local
   coordinates, then restore the document before dispatching a command. */
static inline ControlHandle LabPaletteButton(WindowPtr w,int x,int y,int width,const char *label){
 Rect r;Str255 name;
 SetRect(&r,x,y,x+width,y+22);LabPString(name,label);
 return NewControl(w,&r,name,true,0,0,1,0,0);
}
static inline int LabPaletteHit(WindowPtr w,ControlHandle button,Point p){
 if(!button)return 0;
 ControlHandle hit=NULL;
 SetPort(w);
 int clicked=0;
 if(FindControl(p,w,&hit)&&hit==button){
  RGBColor savedBg;
  LabThemeBackground(&savedBg);
  clicked=TrackControl(button,p,NULL);
  LabRestoreBackground(&savedBg);
 }
 SetPort(LabWindow());return clicked;
}

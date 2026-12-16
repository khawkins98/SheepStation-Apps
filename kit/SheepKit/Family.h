#pragma once
#include "LabKit.h"
#include "Platinum.h"

/* Chrome follows Appearance. Content colors come in pairs so a theme
   change cannot turn the terminal or a meter into white on white. */
enum {
    FamilyNight=0x203042, FamilyGrid=0x374b5c, FamilyMist=0xeaf0f2,
    FamilySky=0x476988, FamilySage=0x457568, FamilyMint=0xaddbc8,
    FamilyHoney=0xf5c587, FamilyRust=0xa8583c, FamilyBlue=0x96bfd8
};

static inline void familyRule(int x,int y,int w){
    boxFill(x,y,w,1,shade);
    boxFill(x,y+1,w,1,paper);
}

/* Reserve the space before the first native button. The large resource
   is used even on the compact desktop. No scaled miniature icons. */
static inline void familyBar(int width,int right,const char *name,const char *detail){
    Rect mark;
    unsigned long fg=LabText();
    SetRect(&mark,9,7,41,39);
    int left=PlotIconID(&mark,0,0,128)?10:46;
    int space=right-left-4;
    font(space>110?14:12,bold,fg);
    if(TextWidth((Ptr)name,0,strlen(name))>space)font(10,bold,fg);
    clipped(left,20,space,(char *)name);
    font(10,0,fg);clipped(left,35,space,(char *)detail);
    familyRule(0,44,width);
}

static inline void familyKey(int x,int baseline,unsigned long rgb,const char *name){
    bevel(x,baseline-9,11,11,rgb,1);
    font(10,bold,LabText());
    label(x+16,baseline,name);
}

static inline void familyFooter(int width,int height,const char *state,unsigned long signal){
    familyRule(0,height-31,width);
    bevel(13,height-20,10,10,signal,1);
    font(10,0,LabText());
    clipped(30,height-11,width-205,(char *)state);
}

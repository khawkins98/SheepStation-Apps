#pragma once
#include "LabKit.h"
#include "Platinum.h"
#include "ListPage.h"
#include <stdio.h>
#include <string.h>

static void pager(ListPage page,int first,int limit,unsigned long foreground){
    char s[32];
    int x=page.barX,y=page.barY,size=page.rows,right=pageNextX(page);
    bevel(x,y,PageButtonWidth,PageButtonHeight,LabSurface(),0);
    bevel(right,y,PageButtonWidth,PageButtonHeight,LabSurface(),0);
    font(10,bold,first?LabText():0x909090);label(x+13,y+15,"Previous");
    font(10,bold,first+size<limit?LabText():0x909090);label(right+22,y+15,"Next");
    sprintf(s,"%d / %d",first/size+1,(limit+size-1)/size);
    font(10,0,foreground);label(x+(page.barWidth-TextWidth((Ptr)s,0,strlen(s)))/2,y+15,s);
}

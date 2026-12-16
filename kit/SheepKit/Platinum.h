#pragma once
#include <Multiverse.h>
#include <string.h>
enum { ink = 0x172139, sea = 0x3066aa, grape = 0x248869, muted = 0x434956,
       platinum = 0xdddddd, paper = 0xffffff, shade = 0x888888 };
static void color(unsigned long rgb)
{
    RGBColor c;
    c.red = (rgb >> 16)*257;
    c.green = ((rgb >> 8)&255)*257;
    c.blue = (rgb&255)*257;
    RGBForeColor(&c);
}
static void boxFill(short x, short y, short w, short h, unsigned long rgb)
{
    Rect r;
    SetRect(&r,x,y,x+w,y+h);
    color(rgb);
    PaintRect(&r);
}
static void label(int x,int y,const char *s)
{
    MoveTo(x,y);
    DrawText((Ptr)s,0,strlen(s));
}
static void font(int size,int face,unsigned long rgb)
{
    TextFont(3); TextSize(size); TextFace(face); color(rgb);
}

static void clipped(int x,int y,int w,char *s)
{
    int len = strlen(s);
    if (TextWidth(s,0,len)>w) {
        while (len && TextWidth(s,0,len)>w-13) --len;
    }
    MoveTo(x,y); DrawText(s,0,len);
    if (s[len]) DrawText("...",0,3);
}

static void number(int x,int y,unsigned long n)
{
    char buf[32], *p=buf+31;
    int i=0;
    *p=0;
    do {
        if (i && i%3==0) *--p=',';
        *--p = '0'+n%10;
        n/=10; ++i;
    } while (n);
    label(x-TextWidth(p,0,strlen(p)),y,p);
}

static void bevel(int x,int y,int w,int h,unsigned long body,int down)
{
    unsigned long hi=down?shade:paper, lo=down?paper:shade;
    boxFill(x,y,w,h,body);
    boxFill(x,y,w,1,hi); boxFill(x,y,1,h,hi);
    boxFill(x,y+h-1,w,1,lo); boxFill(x+w-1,y,1,h,lo);
}

static void meter(int x,int y,int w,int h,unsigned long d,unsigned long r)
{
    double sum = (double)d+r;
    int split = sum?(int)((w-2)*(double)d/sum+0.5):0;
    if (d && !split) split=1;
    if (r && split==w-2) --split;
    bevel(x,y,w,h,0xd4d8de,1);
    if (split) {
        boxFill(x+1,y+1,split,h-2,sea);
        boxFill(x+1,y+1,split,2,0x6da4da);
        boxFill(x+1,y+h-2,split,1,0x21437d);
    }
    if (r) {
        boxFill(x+1+split,y+1,w-2-split,h-2,grape);
        boxFill(x+1+split,y+1,w-2-split,2,0x7dc7a4);
        boxFill(x+1+split,y+h-2,w-2-split,1,0x08644e);
    }
}

/* The right boundary is the first control or status field. Measure in the
   current port so Geneva substitutions cannot overpaint a native button. */
static void familyHeading(const char *title, int right, unsigned long fg)
{
    Rect badge;
    int x = 38, size = 16, len = strlen(title);
    SetRect(&badge, 14, 15, 30, 31);
    if (PlotIconID(&badge, 0, 0, 128)) x = 14;
    for (;;) {
        font(size, bold, fg);
        if (TextWidth((Ptr)title, 0, len) <= right - x - 6 || size <= 12) break;
        size -= 2;
    }
    clipped(x, 29, right - x - 6, (char *)title);
}

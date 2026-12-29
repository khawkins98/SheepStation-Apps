#pragma once
/* Shared 32-bit pixel-buffer helpers and indexed mockup atlas blitters.
   The 432x312 harbor chart renders into chartRGB[BH][BW] (0x00RRGGBB) so
   Mac OS 9 (GWorld + CopyBits) and Browser WASM (ImageData) show identical
   multi-shaded tiles, alpha shadows, and radial lantern illumination. */
#include "Atlas.h"

_Static_assert(sizeof(unsigned)==4,"chartRGB requires 32-bit unsigned");

enum {
    Night=0x203042, Deep=0x183d54, Grid=0x374b5c,
    Foam=0xc9f2e7, Sun=0xffd675, Honey=0xf5c587,
    Snow=0xfff9df, SignalRed=0xc13e36, Mint=0xaddbc8,
    Pine=0x275947, Sage=0x457568, Sky=0x476988
};

static unsigned chartRGB[BH][BW];

static unsigned tintRGB(unsigned rgb,int delta){
    int r=(int)((rgb>>16)&255)+delta;
    int g=(int)((rgb>>8)&255)+delta;
    int b=(int)(rgb&255)+delta;
    if(r<0)r=0;else if(r>255)r=255;
    if(g<0)g=0;else if(g>255)g=255;
    if(b<0)b=0;else if(b>255)b=255;
    return ((unsigned)r<<16)|((unsigned)g<<8)|(unsigned)b;
}

static void bevelFrame(int x,int y,int w,int h,unsigned surface,int recessed){
    unsigned hi=tintRGB(surface,recessed?-56:44);
    unsigned lo=tintRGB(surface,recessed?44:-56);
    fill(x,y,w,1,hi);
    fill(x,y,1,h,hi);
    fill(x,y+h-1,w,1,lo);
    fill(x+w-1,y,1,h,lo);
}

static void bevelSwatch(int x,int y,int w,int h,unsigned body,unsigned surface){
    bevelFrame(x,y,w,h,surface,1);
    fill(x+1,y+1,w-2,h-2,body);
    fill(x+1,y+1,w-2,1,tintRGB(body,42));
    fill(x+1,y+1,1,h-2,tintRGB(body,42));
    fill(x+1,y+h-2,w-2,1,tintRGB(body,-42));
    fill(x+w-2,y+1,1,h-2,tintRGB(body,-42));
}

static void fillChart(int x,int y,int w,int h,unsigned rgb){
    int x1=x<0?0:x,y1=y<0?0:y;
    int x2=x+w>BW?BW:x+w,y2=y+h>BH?BH:y+h;
    for(int py=y1;py<y2;py++)
        for(int px=x1;px<x2;px++)
            chartRGB[py][px]=rgb;
}

static void frameChart(int x,int y,int w,int h,unsigned rgb){
    fillChart(x,y,w,1,rgb);
    fillChart(x,y+h-1,w,1,rgb);
    fillChart(x,y,1,h,rgb);
    fillChart(x+w-1,y,1,h,rgb);
}

static void darkenChart(int x,int y,int w,int h,int num,int den){
    int x1=x<0?0:x,y1=y<0?0:y;
    int x2=x+w>BW?BW:x+w,y2=y+h>BH?BH:y+h;
    for(int py=y1;py<y2;py++){
        for(int px=x1;px<x2;px++){
            unsigned c=chartRGB[py][px];
            int r=(int)((c>>16)&255)*num/den;
            int g=(int)((c>>8)&255)*num/den;
            int b=(int)(c&255)*num/den;
            chartRGB[py][px]=((unsigned)r<<16)|((unsigned)g<<8)|(unsigned)b;
        }
    }
}

static void glowChart(int x,int y,int w,int h,int dr,int dg,int db){
    int x1=x<0?0:x,y1=y<0?0:y;
    int x2=x+w>BW?BW:x+w,y2=y+h>BH?BH:y+h;
    for(int py=y1;py<y2;py++){
        for(int px=x1;px<x2;px++){
            unsigned c=chartRGB[py][px];
            int r=(int)((c>>16)&255)+dr;
            int g=(int)((c>>8)&255)+dg;
            int b=(int)(c&255)+db;
            if(r>255)r=255;
            if(g>255)g=255;
            if(b>255)b=255;
            if(r<0)r=0;
            if(g<0)g=0;
            if(b<0)b=0;
            chartRGB[py][px]=((unsigned)r<<16)|((unsigned)g<<8)|(unsigned)b;
        }
    }
}

static void blitAtlasClipped(int dx,int dy,int id,int maxY){
    if(id<0||id>=ATLAS_COUNT)return;
    AtlasEntry e=atlasTable[id];
    const unsigned char *src=atlasData+e.off;
    int limitY=maxY>BH?BH:maxY;
    for(int j=0;j<(int)e.h;j++){
        int py=dy+j;
        if(py<0||py>=limitY)continue;
        const unsigned char *row=src+j*e.w;
        for(int i=0;i<(int)e.w;i++){
            int px=dx+i;
            unsigned char idx=row[i];
            if(idx&&px>=0&&px<BW)chartRGB[py][px]=atlasPal[idx];
        }
    }
}

static void blitAtlasChart(int dx,int dy,int id){
    blitAtlasClipped(dx,dy,id,BH);
}

static void blitAtlasUI(int x,int y,int id){
    if(id<0||id>=ATLAS_COUNT)return;
    AtlasEntry e=atlasTable[id];
    const unsigned char *src=atlasData+e.off;
    for(int j=0;j<(int)e.h;j++){
        int py=y+j;
        if(py<0||py>=Height)continue;
        const unsigned char *row=src+j*e.w;
        int i=0;
        while(i<(int)e.w){
            unsigned char idx=row[i];
            if(!idx){i++;continue;}
            int s=i++;
            while(i<(int)e.w&&row[i]==idx)i++;
            int x1=x+s,x2=x+i;
            if(x1<0)x1=0;
            if(x2>Width)x2=Width;
            if(x2>x1)fill(x1,py,x2-x1,1,atlasPal[idx]);
        }
    }
}

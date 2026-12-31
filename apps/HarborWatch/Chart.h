#pragma once
/* Both front ends draw at the original 640 by 480 desktop scale. */
#include "Sprites.h"

static void chartFrame(int x,int y,int w,int h,unsigned c){
    fill(x,y,w,1,c);fill(x,y+h-1,w,1,c);fill(x,y,1,h,c);fill(x+w-1,y,1,h,c);
}
static void integer(int x,int y,int size,unsigned c,int n){
    char s[12];int i=11;s[i]=0;
    do{s[--i]=(char)('0'+n%10);n/=10;}while(n);
    say(x,y,size,1,c,s+i);
}
static int hasWall(const Voyage *v,int col,int row){
    return inside(col,row)&&v->wall[indexAt(col,row)];
}
static int isBreachRim(int col,int row,const Voyage *v){
    if(!inside(col,row)||atLight(col,row)||v->wall[indexAt(col,row)]||!v->exposed[indexAt(col,row)])
        return 0;
    for(int k=0;k<2;k++){
        int dx=magnitude(col-lights[k].x),dy=magnitude(row-lights[k].y);
        if((dx==2&&dy<=1)||(dy==2&&dx<=1))return 1;
    }
    return 0;
}
static int wallTileId(int col,int row,const Voyage *v){
    int n=hasWall(v,col,row-1),e=hasWall(v,col+1,row);
    int s=hasWall(v,col,row+1),w=hasWall(v,col-1,row);
    int mask=n|(e<<1)|(s<<2)|(w<<3);
    if(!s&&!e&&!w&&n&&isBreachRim(col,row+1,v))return ATLAS_WALL_CRUMBLE_S;
    if(!n&&!e&&!w&&s&&isBreachRim(col,row-1,v))return ATLAS_WALL_CRUMBLE_N;
    return ATLAS_WALL_0+mask;
}
static void blitDeckRect(int dx,int dy,int sx,int sy,int rw,int rh){
    AtlasEntry e=atlasTable[ATLAS_WALL_DECK];
    const unsigned char *src=atlasData+e.off;
    for(int j=0;j<rh;j++){
        int py=dy+sy+j;
        if(py<0||py>=BH)continue;
        const unsigned char *row=src+(sy+j)*e.w;
        for(int i=0;i<rw;i++){
            int px=dx+sx+i;
            unsigned char idx=row[sx+i];
            if(idx&&px>=0&&px<BW)chartRGB[py][px]=atlasPal[idx];
        }
    }
}
static void wallTile(int col,int row,const Voyage *v,int x,int y){
    int id=wallTileId(col,row,v);
    blitAtlasChart(x,y,id);
    if(id==ATLAS_WALL_CRUMBLE_S||id==ATLAS_WALL_CRUMBLE_N)return;
    int n=hasWall(v,col,row-1),e=hasWall(v,col+1,row);
    int s=hasWall(v,col,row+1),w=hasWall(v,col-1,row);
    /* Fuse concave inner corners on solid 2x2+ bastions into one flat stone deck. */
    if(n&&w&&hasWall(v,col-1,row-1))blitDeckRect(x,y,0,0,7,5);
    if(n&&e&&hasWall(v,col+1,row-1))blitDeckRect(x,y,17,0,7,5);
    if(s&&w&&hasWall(v,col-1,row+1))blitDeckRect(x,y,0,13,7,11);
    if(s&&e&&hasWall(v,col+1,row+1))blitDeckRect(x,y,17,13,7,11);
}
static void cornerBrackets(int x,int y,int w,int h,int arm,unsigned outer,unsigned inner){
    fillChart(x,y,arm,3,outer);fillChart(x,y,3,arm,outer);
    fillChart(x+1,y+1,arm-2,1,inner);fillChart(x+1,y+1,1,arm-2,inner);
    fillChart(x+w-arm,y,arm,3,outer);fillChart(x+w-3,y,3,arm,outer);
    fillChart(x+w-arm+1,y+1,arm-2,1,inner);fillChart(x+w-2,y+1,1,arm-2,inner);
    fillChart(x,y+h-3,arm,3,outer);fillChart(x,y+h-arm,3,arm,outer);
    fillChart(x+1,y+h-2,arm-2,1,inner);fillChart(x+1,y+h-arm+1,1,arm-2,inner);
    fillChart(x+w-arm,y+h-3,arm,3,outer);fillChart(x+w-3,y+h-arm,3,arm,outer);
    fillChart(x+w-arm+1,y+h-2,arm-2,1,inner);fillChart(x+w-2,y+h-arm+1,1,arm-2,inner);
}
#include "Shot.h"
#include "Breakwater.h"
#include "Fleet.h"

static void applyLanternGlow(const Voyage *view){
    for(int k=0;k<2;k++){
        if(!view->lit[k])continue;
        int lx=lights[k].x*Tile+12,ly=lights[k].y*Tile+6;
        /* Soft radial golden wash across the sealed 3x3 courtyard. */
        int x0=lx-36,y0=ly-30,x1=lx+36,y1=ly+36;
        if(x0<0)x0=0;
        if(y0<0)y0=0;
        if(x1>BW)x1=BW;
        if(y1>BH)y1=BH;
        for(int py=y0;py<y1;py++){
            int dy=py-ly;
            for(int px=x0;px<x1;px++){
                int dx=px-lx;
                int d2=dx*dx+dy*dy;
                if(d2>=1296||view->wall[indexAt(px/Tile,py/Tile)])continue;
                int str=(1296-d2)*26/1296;
                glowChart(px,py,1,1,str,str*4/5,str/4);
            }
        }
        /* Flaring conical twin rays on left & right of the lantern dome. */
        for(int s=0;s<22;s++){
            int halfH=2+s/4;
            int amt=28-s;
            glowChart(lx-10-s,ly-halfH,1,halfH*2+1,amt,amt*4/5,amt/3);
            glowChart(lx+10+s,ly-halfH,1,halfH*2+1,amt,amt*4/5,amt/3);
        }
    }
}

static void animateSeaShimmer(void){
    /* Gentle drifting dusk glints over the extracted ocean backdrop. */
    for(int row=0;row<Rows;row++){
        int maxCol=beach[row]-1;
        for(int col=0;col<maxCol;col++){
            int h=(col*37+row*19+col*row*11)%23;
            if(h>6)continue;
            int shift=(int)((seaClock/12+(unsigned)(row*5+col*3))&15u);
            int px=col*Tile+2+((h*3+shift)%14);
            int py=row*Tile+4+((h*7)%16);
            int fade=shift<8?shift:15-shift;
            if(fade>2)glowChart(px,py,fade,1,fade*3,fade*4,fade*5);
        }
    }
}

static int courtTileAt(int col,int row){
    return ATLAS_COURT_0+(((row&1)<<1)|(col&1));
}
static void chart(void){
    initAtlas();
    const Voyage *view=incoming()?&beforeVolley:&game;
    /* 1. Seamless grass / interlocking 2x2 courtyard ground across land and coast lip. */
    for(int row=0;row<Rows;row++){
        int startCol=beach[row]>0?beach[row]-1:0;
        for(int col=startCol;col<Cols;col++){
            int i=indexAt(col,row),x=col*Tile,y=row*Tile;
            int gh=(col*7+row*13+col*row*3)&3;
            if(view->exposed[i]||view->wall[i]||col<beach[row]){
                blitAtlasChart(x,y,ATLAS_GRASS_0+gh);
                if(view->wall[i]){
                    int sl=inside(col-1,row)&&!view->wall[indexAt(col-1,row)]&&!view->exposed[indexAt(col-1,row)];
                    int sr=inside(col+1,row)&&!view->wall[indexAt(col+1,row)]&&!view->exposed[indexAt(col+1,row)];
                    int st=inside(col,row-1)&&!view->wall[indexAt(col,row-1)]&&!view->exposed[indexAt(col,row-1)];
                    int sb=inside(col,row+1)&&!view->wall[indexAt(col,row+1)]&&!view->exposed[indexAt(col,row+1)];
                    if(sl||sr||st||sb){
                        AtlasEntry ce=atlasTable[courtTileAt(col,row)];
                        const unsigned char *csrc=atlasData+ce.off;
                        for(int py=0;py<Tile;py++){
                            const unsigned char *crow=csrc+py*ce.w;
                            for(int px=0;px<Tile;px++){
                                if((sl&&px<4)||(sr&&px>=Tile-4)||(st&&py<4)||(sb&&py>=Tile-4)){
                                    unsigned char idx=crow[px];
                                    if(idx)chartRGB[y+py][x+px]=atlasPal[idx];
                                }
                            }
                        }
                    }
                }
            }else{
                blitAtlasChart(x,y,courtTileAt(col,row));
            }
        }
    }
    /* 2. Smooth organic ocean backdrop & coastal bluff lip composited cleanly once. */
    blitAtlasChart(0,0,ATLAS_SEA);
    animateSeaShimmer();
    /* 3. Smooth radial lantern illumination inside sealed courtyards. */
    applyLanternGlow(view);
    /* 4. Multi-step alpha-darkened SE cast shadows clipped to wall footprints. */
    for(int row=0;row<Rows;row++){
        for(int col=beach[row];col<Cols;col++){
            int i=indexAt(col,row),x=col*Tile,y=row*Tile;
            if(view->wall[i])continue;
            if(hasWall(view,col,row-1)){
                int sx0=hasWall(view,col-1,row-1)?0:2;
                int sx1=hasWall(view,col+1,row-1)?24:22;
                darkenChart(x+sx0,y,sx1-sx0,2,66,100);
                darkenChart(x+sx0,y+2,sx1-sx0,3,82,100);
            }
            if(hasWall(view,col-1,row)){
                int sy0=hasWall(view,col-1,row-1)?0:2;
                int sy1=hasWall(view,col-1,row+1)?24:22;
                darkenChart(x,y+sy0,2,sy1-sy0,68,100);
                darkenChart(x+2,y+sy0,2,sy1-sy0,84,100);
            }
        }
    }
    /* 5. Extracted coastal pine clusters breaking the grid rhythm. */
    for(int row=0;row<Rows;row++){
        for(int col=beach[row];col<Cols;col++){
            int i=indexAt(col,row),x=col*Tile,y=row*Tile;
            int a=(col*31+row*13+row*col*7)%29;
            if((col>=16||row==0||row==12)&&a%3!=0&&!view->wall[i]&&!atLight(col,row)&&view->exposed[i]){
                int ox=(a%5)-2,oy=(a%4)-2;
                darkenChart(x+5+ox,y+17+oy,14,4,72,100);
                blitAtlasChart(x+1+ox,y-1+oy,ATLAS_PINE_0+(a%3));
            }
        }
    }
    /* 6. Auto-tiled extracted 2.5D castle rampart walls (+ settle animation). */
    for(int row=0;row<Rows;row++){
        for(int col=beach[row];col<Cols;col++){
            int i=indexAt(col,row),x=col*Tile,y=row*Tile;
            if(!view->wall[i])continue;
            if(flash&&effect==MasonryFX&&depth>0&&!past[depth-1].wall[i])
                settle(x,y,flash-1,col,row,view);
            else
                wallTile(col,row,view,x,y);
        }
    }
    /* 7. Breach '+' foundation slots (suppressed behind fresh Report craters). */
    for(int row=0;row<Rows;row++){
        for(int col=beach[row];col<Cols;col++){
            if(!isBreachRim(col,row,view))continue;
            int freshHit=0;
            if(game.phase>=Report&&!incoming()){
                for(int k=0;k<game.count;k++)
                    if(game.fleet[k].hull&&game.fleet[k].hit.x==col&&game.fleet[k].hit.y==row)
                        freshHit=1;
            }
            if(!freshHit)blitAtlasChart(col*Tile,row*Tile,ATLAS_BREACH);
        }
    }
    /* 8. Extracted heroic lighthouses with subtle rock-footing contact shadow. */
    for(int k=0;k<2;k++){
        int x=lights[k].x*Tile,y=lights[k].y*Tile;
        darkenChart(x+3,y+20,19,4,74,100);
        blitAtlasChart(x-2,y-6,view->lit[k]?ATLAS_LIGHT_LIT:ATLAS_LIGHT_OPEN);
    }
    /* 9. Fleet, craters, cannons, projectiles, and tactical reticles. */
    drawFleet();
    if(aiming&&game.phase==Build&&game.placed<2){
        unsigned c=fits(&game,aimX,aimY)?Mint:0xff7059;
        for(int k=0;k<3;k++){
            ChartCell p=block(&game,k);int a=aimX+p.x,b=aimY+p.y;
            if(!inside(a,b))continue;
            int x=a*Tile,y=b*Tile;
            cornerBrackets(x,y,24,24,8,Night,c);
            frameChart(x+1,y+1,22,22,c);
            if(!k){
                fillChart(x+10,y+10,4,4,Night);
                fillChart(x+11,y+11,2,2,c);
            }
        }
    }
    if(aiming&&game.phase==Signal&&game.shots&&aimX<beach[aimY]){
        int a=aimX?aimX-1:0,b=aimY?aimY-1:0;
        int x=a*Tile,y=b*Tile,w=Tile*(aimX+2-a),h=Tile*(aimY+2-b);
        if(y+h>BH)h=BH-y;
        unsigned rc=burstSize(&game,aimX,aimY)?Sun:0x6b8da1;
        cornerBrackets(x,y,w,h,16,Night,rc);
        int cx=aimX*Tile+12,cy=aimY*Tile+12;
        fillChart(cx-9,cy,5,1,Night);fillChart(cx+5,cy,5,1,Night);
        fillChart(cx,cy-9,1,5,Night);fillChart(cx,cy+5,1,5,Night);
        fillChart(cx-8,cy,4,1,rc);fillChart(cx+5,cy,4,1,rc);
        fillChart(cx,cy-8,1,4,rc);fillChart(cx,cy+5,1,4,rc);
    }
    if(game.phase==Signal)guns();
    /* 10. Single blit to screen, then crisp Geneva numerals on top. */
    flushChart();
    drawFleetLabels();
}

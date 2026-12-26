#pragma once
/* Both front ends draw at the original 640 by 480 desktop scale. */
enum { Night=0x142c42, Deep=0x174c69, Foam=0xb3ecdf, Sun=0xffd675,
       Snow=0xfff9df, SignalRed=0xc13e36, Mint=0x86ebca, Pine=0x275947 };
static void chartFrame(int x,int y,int w,int h,unsigned c){
    fill(x,y,w,1,c);fill(x,y+h-1,w,1,c);fill(x,y,1,h,c);fill(x+w-1,y,1,h,c);
}
static void integer(int x,int y,int size,unsigned c,int n){
    char s[12];int i=11;s[i]=0;
    do{s[--i]=(char)('0'+n%10);n/=10;}while(n);
    say(x,y,size,1,c,s+i);
}
static void lighthouse(int x,int y,int lit){
    /* Red roof, brass lantern, banded taper and black rock footing. */
    fill(x+1,y+20,22,4,Night);fill(x+4,y+18,16,4,0x535363);
    fill(x+6,y+10,12,11,Night);fill(x+7,y+9,10,10,Snow);
    fill(x+14,y+10,3,9,0xc3b7a3);fill(x+7,y+13,10,3,SignalRed);
    fill(x+10,y+17,4,4,Night);fill(x+4,y+9,16,2,Night);
    fill(x+6,y+4,12,6,Night);fill(x+8,y+5,8,4,lit?Sun:0x70849a);
    fill(x+10,y+5,3,4,lit?Snow:Night);
    fill(x+5,y+3,14,2,SignalRed);fill(x+8,y+1,8,2,0xf36349);
    fill(x+11,y-1,2,2,Night);
    if(lit){fill(x,y+5,5,3,Sun);fill(x+19,y+5,5,3,Sun);}
}
static void stone(int x,int y){
    fill(x,y,24,24,0x364350);
    for(int row=0;row<2;row++){
        int a=x+1,b=y+1+11*row,w=row?9:13;
        fill(a,b,22,10,0x86909b);fill(a,b,22,2,0xe7dfc8);
        fill(a,b,2,10,0xc2c4be);fill(a,b+8,22,2,0x586371);
        fill(a+w,b,2,10,0x455462);fill(a+w+2,b,1,8,0xbabeba);
    }
}
static void cloud(int x,int y,int n,int lit){
    fill(x+1,y+8,22,11,Night);fill(x+5,y+4,15,14,Night);
    fill(x+8,y+1,9,4,Night);fill(x+9,y+2,7,5,Snow);
    fill(x+6,y+5,13,9,0xdedff2);fill(x+2,y+9,20,7,0xa0abc4);
    fill(x+4,y+16,16,2,0x525a83);fill(x+8,y+18,5,3,Sun);
    fill(x+7,y+21,3,2,Sun);fill(x+7,y+5,11,12,lit?SignalRed:0x433d61);
    integer(x+9,y+15,10,Snow,n);
}
#include "Shot.h"
#include "Breakwater.h"
static void terrain(int col,int row){
    int i=indexAt(col,row),x=X0+col*24,y=Y0+row*24;
    int a=(col*31+row*13+row*col*7)%29;
    int coast=beach[row],tower=atLight(col,row);
    int tide=flash&&effect==SurfFX;
    int distance=tide?crest(y+12)-x-12:0;
    const Voyage *view=tide&&distance<0?&beforeTide:&game;
    if(col<coast){
        unsigned blue=col==coast-1?0x379b9c:col>=4?0x247d8c:col>=2?0x226886:Deep;
        fill(x,y,24,24,blue);
        fill(x+2+a%9,y+3+a%13,6,2,0x54aeb7);
        fill(x+8+a%9,y+2+a%13,4,1,0x73c1bf);
        fill(x+1,y+1,1,1,0x81bec2);
        if(col==coast-1){
            for(int j=0;j<6;j++){
                int edge=17+(j+row)%3*2;
                fill(x+edge,y+4*j,24-edge,4,0xefd291);
                fill(x+edge-3,y+4*j,3,4,Foam);
            }
        }
        if(tide)wash(x,y,0);
        return;
    }
    unsigned grass=a<10?0x80a76b:a<21?0x88af70:0x92b573;
    fill(x,y,24,24,view->wet[i]?grass:0xe9ce87);
    fill(x,y,1,24,view->wet[i]?0x719765:0xd9b970);
    fill(x,y,24,1,view->wet[i]?0x719765:0xd9b970);
    fill(x+5+a%9,y+6+a%12,3,2,view->wet[i]?0x628e56:0xe2ba65);
    if(col==coast)fill(x,y,3,24,0xdac581);
    if((col>=16||row==0||row==12)&&a%3!=0){
        int b=x+5+a%8;
        fill(b,y+14,3,6,0x72583e);
        for(int r=0;r<4;r++){
            fill(b-2*r,y+3+3*r,3+4*r,4,Pine);
            fill(b-2*r,y+3+3*r,2+r,3,0x43835d);
        }
    }
    if(view->wall[i]){
        if(flash&&effect==MasonryFX&&!past[depth-1].wall[i])settle(x,y,flash-1);
        else stone(x,y);
    }
    if(tide&&game.wet[i])wash(x,y,1);
    if(tower)lighthouse(x,y,view->lit[tower-1]);
    if(!tower&&!view->wall[i]&&view->wet[i]&&(!tide||distance>150)){
        for(int k=0;k<2;k++){
            int dx=magnitude(col-lights[k].x),dy=magnitude(row-lights[k].y);
            if((dx==2&&dy<=1)||(dy==2&&dx<=1)){
                fill(x+2,y+2,20,20,0xa26b43);
                for(int j=3;j<22;j+=6){fill(x+j,y+3,3,2,Sun);fill(x+j,y+19,3,2,Sun);}
                fill(x+6,y+11,12,2,Snow);fill(x+11,y+6,2,12,Snow);
            }
        }
    }
}

static void chart(void){
    for(int row=0;row<Rows;row++)for(int col=0;col<Cols;col++)terrain(col,row);
    for(int i=0;i<game.count;i++){
        Squall s=flash&&effect==CannonFX&&flash<=FlightTicks?past[depth-1].squall[i]:game.squall[i];
        if(!s.active)continue;
        int x=X0+24*s.hit.x,y=Y0+24*s.hit.y;
        int target=aiming&&game.phase==Signal&&game.shots&&inBurst(&s,aimX,aimY)&&aimX<beach[aimY];
        if(game.phase<Report){
            cloud(X0+24*s.cloud.x,Y0+24*s.cloud.y,i+1,target);
            fill(x+10,y+1,13,14,target?Pine:SignalRed);
            integer(x+13,y+12,10,Snow,i+1);
        }else{
            if(flash&&effect==SurfFX){
                int d=crest(y+12)-x-12;
                if(d<0){
                    fill(x+10,y+1,13,14,SignalRed);
                    integer(x+13,y+12,10,Snow,i+1);
                    continue;
                }
                if(d<126&&beforeTide.wall[indexAt(s.hit.x,s.hit.y)])crumble(x,y,d/7);
            }
            fill(x+3,y+10,18,4,SignalRed);fill(x+10,y+3,4,18,SignalRed);
            fill(x+9,y+9,6,6,Sun);
        }
    }
    if(aiming&&game.phase==Build&&game.placed<2){
        unsigned c=fits(&game,aimX,aimY)?Mint:0xff7059;
        for(int k=0;k<3;k++){
            ChartCell p=block(&game,k);int a=aimX+p.x,b=aimY+p.y;
            if(!inside(a,b))continue;
            int x=X0+24*a,y=Y0+24*b;
            chartFrame(x,y,24,24,Night);chartFrame(x+1,y+1,22,22,c);chartFrame(x+2,y+2,20,20,c);
            if(!k)chartFrame(x+3,y+3,18,18,Night);
        }
    }
    if(aiming&&game.phase==Signal&&game.shots&&aimX<beach[aimY]){
        int a=aimX?aimX-1:0,b=aimY?aimY-1:0;
        int x=X0+a*24,y=Y0+b*24,w=24*(aimX+2-a),h=24*(aimY+2-b);
        if(y+h>Y0+BH)h=Y0+BH-y;
        chartFrame(x,y,w,h,Sun);chartFrame(x+1,y+1,w-2,h-2,Sun);
    }
    if(game.phase==Signal)guns();
}

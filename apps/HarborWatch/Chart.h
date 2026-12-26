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
static int shoreAtY(int py){
    static const int wave[16]={0,1,2,2,1,0,-1,-2,-2,-1,0,1,1,0,-1,0};
    int row=py/Tile;
    if(row>=Rows)row=Rows-1;
    int local=py-row*Tile;
    int base=beach[row]*Tile-2;
    int next=row+1<Rows?beach[row+1]*Tile-2:base;
    int prev=row>0?beach[row-1]*Tile-2:base;
    int edge=base;
    if(local<8){
        int mid=(prev+base)/2;
        edge=mid+(base-mid)*local/8;
    }else if(local>=16){
        int mid=(base+next)/2;
        edge=base+(mid-base)*(local-16)/8;
    }
    edge+=wave[(py/2)&15];
    int minX=(beach[row]-1)*Tile+11;
    int maxX=beach[row]*Tile+2;
    if(edge<minX)edge=minX;
    if(edge>maxX)edge=maxX;
    return edge;
}
static unsigned seaTone(int dist,int py,unsigned tick){
    if(dist<=0)return dist>=-2?0xd1b072:0xebd294;
    int foam=3+(int)((tick/16+(unsigned)(py/10))&1u);
    if(dist<=foam)return Foam;
    if(dist<=foam+2)return 0x62bcc0;
    if(dist<=16)return 0x2f8c94;
    if(dist==17||dist==18)return 0x3b9aa2;
    if(dist<=42)return 0x22697f;
    if(dist==43)return 0x2f7d91;
    if(dist<=78)return 0x1a506b;
    return 0x143850;
}
static void lighthouse(int x,int y,int lit){
    blitChart(x,y,24,24,lit?spriteLightLit:spriteLightOpen);
}
static void wallTile(int col,int row,const Voyage *v,int x,int y){
    int n=hasWall(v,col,row-1),e=hasWall(v,col+1,row);
    int s=hasWall(v,col,row+1),w=hasWall(v,col-1,row);
    int corner=(n!=s&&e!=w)||(!n&&!s&&!e&&!w);
    fill(x,y,24,24,0x7c8794);
    /* Subtle granite ashlar courses aligned across neighboring walls. */
    fill(x,y+7,24,1,0x5f6a77);
    fill(x,y+15,24,1,0x5f6a77);
    fill(x+((row&1)?10:5),y,1,7,0x646f7d);
    fill(x+((row&1)?4:15),y+8,1,7,0x646f7d);
    fill(x+((row&1)?14:8),y+16,1,8,0x646f7d);
    fill(x+1,y+1,10,1,0x99a3ad);
    fill(x+12,y+9,10,1,0x99a3ad);
    if(!n){
        fill(x,y+1,24,3,0xcfd2ca);
        fill(x,y+4,24,1,0x9da6ae);
        /* Crenellated merlons with dark embrasure notches. */
        fill(x+3,y+1,4,2,0x495664);
        fill(x+10,y+1,4,2,0x495664);
        fill(x+17,y+1,4,2,0x495664);
        fill(x,y,24,1,0x1d2935);
    }
    if(!s){
        fill(x,y+19,24,4,0x4e5966);
        fill(x+2,y+19,20,1,0x67727f);
        fill(x,y+23,24,1,0x1d2935);
    }
    if(!w){
        fill(x+1,y,2,24,0xc1c7c9);
        fill(x,y,1,24,0x1d2935);
        if(n&&s){
            fill(x+1,y+4,2,3,0x515d6b);
            fill(x+1,y+12,2,3,0x515d6b);
        }
    }
    if(!e){
        fill(x+21,y,2,24,0x55606e);
        fill(x+23,y,1,24,0x1d2935);
        if(n&&s){
            fill(x+21,y+5,2,3,0x3c4754);
            fill(x+21,y+13,2,3,0x3c4754);
        }
    }
    if(corner){
        /* Proud square bastion corner turret post. */
        fill(x+3,y+3,18,18,0x8e98a3);
        chartFrame(x+3,y+3,18,18,0x253240);
        fill(x+4,y+4,16,2,0xdad7c9);
        fill(x+4,y+4,2,16,0xc5cbc8);
        fill(x+4,y+18,16,2,0x4d5866);
        fill(x+18,y+4,2,16,0x4d5866);
        fill(x+7,y+7,10,10,0x687380);
        fill(x+7,y+7,10,1,0x4a5562);
        fill(x+7,y+7,1,10,0x4a5562);
        fill(x+4,y+4,3,3,0xe2dfd1);
        fill(x+17,y+4,3,3,0xc7c9c2);
        fill(x+4,y+17,3,3,0xa9b0b5);
        fill(x+17,y+17,3,3,0x6c7784);
    }
}
static void cornerBrackets(int x,int y,int w,int h,int arm,unsigned outer,unsigned inner){
    /* Top-left */
    fill(x,y,arm,3,outer);fill(x,y,3,arm,outer);
    fill(x+1,y+1,arm-2,1,inner);fill(x+1,y+1,1,arm-2,inner);
    /* Top-right */
    fill(x+w-arm,y,arm,3,outer);fill(x+w-3,y,3,arm,outer);
    fill(x+w-arm+1,y+1,arm-2,1,inner);fill(x+w-2,y+1,1,arm-2,inner);
    /* Bottom-left */
    fill(x,y+h-3,arm,3,outer);fill(x,y+h-arm,3,arm,outer);
    fill(x+1,y+h-2,arm-2,1,inner);fill(x+1,y+h-arm+1,1,arm-2,inner);
    /* Bottom-right */
    fill(x+w-arm,y+h-3,arm,3,outer);fill(x+w-3,y+h-arm,3,arm,outer);
    fill(x+w-arm+1,y+h-2,arm-2,1,inner);fill(x+w-2,y+h-arm+1,1,arm-2,inner);
}
#include "Shot.h"
#include "Breakwater.h"
#include "Fleet.h"

static void oceanCell(int col,int row,int x,int y){
    int coast=beach[row];
    if(col<coast-4){
        /* Deep and mid ocean outside shoreline curve: single smooth depth band per strip. */
        int px=col*Tile+12;
        unsigned base=seaTone(coast*Tile-2-px,row*Tile+12,seaClock);
        fill(x,y,24,24,base);
        int h=(col*31+row*17+col*row*7)%29;
        int shift=(int)((seaClock/16+(unsigned)(row*3+col))&7u);
        int gx=x+3+(h+shift)%12;
        int gy=y+4+(h*3)%14;
        fill(gx,gy,6,1,tintRGB(base,28));
        fill(gx+2,gy-1,2,1,tintRGB(base,42));
        if(h%3==0){
            int wx=x+2+(h*5)%14,wy=y+16-(h%5);
            fill(wx,wy,5,1,0x346f87);
        }
        /* Subtle bathymetry contour line crossing column 3-4. */
        for(int dy=0;dy<24;dy+=4){
            int py=row*Tile+dy;
            int sx=shoreAtY(py);
            int d1=sx-(col*Tile),d2=sx-(col*Tile+24);
            if(d1>=78&&d2<78){
                int cx=sx-78-col*Tile;
                if(cx>=0&&cx<24)fill(x+cx,y+dy,2,4,0x27627b);
            }
            if(d1>=43&&d2<43){
                int cx=sx-43-col*Tile;
                if(cx>=0&&cx<24)fill(x+cx,y+dy,1,4,0x308295);
            }
        }
        return;
    }
    /* Near-shore organic curve rendered in crisp 2px scanlines. */
    for(int dy=0;dy<24;dy+=2){
        int py=row*Tile+dy;
        int sx=shoreAtY(py);
        int x0=col*Tile;
        int i=0;
        while(i<24){
            unsigned c=seaTone(sx-(x0+i),py,seaClock);
            int s=i++;
            while(i<24&&seaTone(sx-(x0+i),py,seaClock)==c)i++;
            fill(x+s,y+dy,i-s,2,c);
        }
    }
    /* Gentle shoal glint on water cells beside the beach. */
    if(col<=coast-2){
        int h=(col*19+row*23)%17;
        int gx=x+2+(h+(int)(seaClock/16))%10;
        fill(gx,y+5+(h%12),5,1,0x64bcc1);
    }
}

static void terrain(int col,int row){
    int i=indexAt(col,row),x=X0+col*24,y=Y0+row*24;
    int a=(col*31+row*13+row*col*7)%29;
    int coast=beach[row],tower=atLight(col,row);
    const Voyage *view=incoming()?&beforeVolley:&game;
    if(col<coast){
        oceanCell(col,row,x,y);
        return;
    }
    if(view->exposed[i]){
        /* Unified twilight coastal meadow grass with subtle organic dapple —
           no 24x24 checkerboard squares. */
        fill(x,y,24,24,0x5f8959);
        fill(x+(a*3)%14,y+(a*5)%14,5,3,0x679160);
        fill(x+(a*7)%16,y+(a*3+9)%16,4,2,0x588152);
        if(a%4==0){
            fill(x+4+a%11,y+5+a%10,2,2,0x739c69);
            fill(x+14-(a%7),y+15+(a%5),2,1,0x4e754b);
        }else if(a%3==0){
            fill(x+7+a%9,y+10+a%9,1,2,0x4b7148);
            fill(x+9+a%9,y+11+a%9,1,2,0x4b7148);
        }
        if(a==7||a==23){
            fill(x+6+a%9,y+7+a%8,2,2,0xd8d2a3);
        }
    }else{
        /* Sealed safe courtyard: warm sandstone cobbles, glowing brightest
           directly around a lit lighthouse. */
        int nearLit=0;
        for(int k=0;k<2;k++){
            if(view->lit[k]&&magnitude(col-lights[k].x)<=1&&magnitude(row-lights[k].y)<=1)
                nearLit=1;
        }
        unsigned base=nearLit?0xebd082:0xd9b56b;
        unsigned hi=nearLit?0xfbe5a4:0xeccf89;
        unsigned mortar=nearLit?0xc49c52:0xb28b49;
        unsigned alt=nearLit?0xe3c373:0xcfa960;
        fill(x,y,24,24,mortar);
        /* Staggered flagstone layout inside each cell. */
        fill(x+1,y+1,10,6,base);fill(x+1,y+1,10,1,hi);
        fill(x+12,y+1,11,6,alt);fill(x+12,y+1,11,1,hi);
        fill(x+1,y+8,6,7,alt);fill(x+1,y+8,6,1,hi);
        fill(x+8,y+8,15,7,base);fill(x+8,y+8,15,1,hi);
        fill(x+1,y+16,13,7,base);fill(x+1,y+16,13,1,hi);
        fill(x+15,y+16,8,7,alt);fill(x+15,y+16,8,1,hi);
        /* Subtle lantern beam sheen tapering across lateral courtyard tiles. */
        for(int k=0;k<2;k++){
            if(view->lit[k]&&row==lights[k].y&&magnitude(col-lights[k].x)==1){
                int sx=col<lights[k].x?x+8:x;
                fill(sx,y+4,16,6,0xf4d88c);
                fill(sx+(col<lights[k].x?4:0),y+5,12,4,0xfae5a4);
            }
        }
    }
    /* Smooth sandy transition along the western edge of beach land cells. */
    if(col==coast){
        for(int dy=0;dy<24;dy+=2){
            int sx=shoreAtY(row*Tile+dy)-col*Tile;
            int sandW=sx>0?sx+3:3;
            if(sandW>8)sandW=8;
            fill(x,y+dy,sandW,2,0xe8cf90);
            fill(x+sandW,y+dy,1,2,0xcab072);
        }
    }
    /* SE cast shadow from adjacent walls onto open ground or courtyard. */
    if(!view->wall[i]){
        unsigned sh=view->exposed[i]?0x3c5a3e:0xa38042;
        if(hasWall(view,col,row-1))fill(x,y,24,3,sh);
        if(hasWall(view,col-1,row))fill(x,y,3,24,sh);
    }
    if((col>=16||row==0||row==12)&&a%3!=0&&!view->wall[i]&&!tower&&view->exposed[i]){
        blitChart(x+3+(a%4),y+2,18,20,(a&1)?spritePineA:spritePineB);
    }
    if(view->wall[i]){
        if(flash&&effect==MasonryFX&&!past[depth-1].wall[i])
            settle(x,y,flash-1,col,row,view);
        else
            wallTile(col,row,view,x,y);
    }
    if(tower)lighthouse(x,y,view->lit[tower-1]);
    if(!tower&&!view->wall[i]&&view->exposed[i]){
        for(int k=0;k<2;k++){
            int dx=magnitude(col-lights[k].x),dy=magnitude(row-lights[k].y);
            if((dx==2&&dy<=1)||(dy==2&&dx<=1)){
                /* Recessed rubble breach slot with dashed honey-gold outline and '+'. */
                fill(x+1,y+1,22,22,0x3d352e);
                fill(x+2,y+2,20,20,0x574c41);
                fill(x+3,y+4,4,3,0x858d94);
                fill(x+16,y+15,4,4,0x6e7780);
                fill(x+17,y+4,3,2,0x99a1a8);
                fill(x+4,y+17,3,3,0x6f767c);
                for(int j=1;j<23;j+=5){
                    int seg=j+3>23?23-j:3;
                    fill(x+j,y+1,seg,2,Sun);fill(x+j,y+21,seg,2,Sun);
                    fill(x+1,y+j,2,seg,Sun);fill(x+21,y+j,2,seg,Sun);
                }
                fill(x+7,y+12,12,2,0x1d2935);fill(x+12,y+7,2,12,0x1d2935);
                fill(x+6,y+11,12,2,Snow);fill(x+11,y+6,2,12,Snow);
            }
        }
    }
}

static void chart(void){
    for(int row=0;row<Rows;row++)for(int col=0;col<Cols;col++)terrain(col,row);
    /* Faint nautical compass rose watermark in deep NW sea. */
    blitChart(X0+12,Y0+8,28,28,spriteCompass);
    /* Coastal sea rocks safely inside shallow column beach[row]-1 (col >= 5). */
    blitChart(X0+(beach[3]-1)*Tile+1,Y0+3*Tile+6,16,14,spriteRock);
    blitChart(X0+(beach[8]-1)*Tile+1,Y0+8*Tile+5,16,14,spriteRock);
    drawFleet();
    if(aiming&&game.phase==Build&&game.placed<2){
        unsigned c=fits(&game,aimX,aimY)?Mint:0xff7059;
        for(int k=0;k<3;k++){
            ChartCell p=block(&game,k);int a=aimX+p.x,b=aimY+p.y;
            if(!inside(a,b))continue;
            int x=X0+24*a,y=Y0+24*b;
            cornerBrackets(x,y,24,24,8,Night,c);
            chartFrame(x+1,y+1,22,22,c);
            if(!k){
                fill(x+10,y+10,4,4,Night);
                fill(x+11,y+11,2,2,c);
            }
        }
    }
    if(aiming&&game.phase==Signal&&game.shots&&aimX<beach[aimY]){
        int a=aimX?aimX-1:0,b=aimY?aimY-1:0;
        int x=X0+a*24,y=Y0+b*24,w=24*(aimX+2-a),h=24*(aimY+2-b);
        if(y+h>Y0+BH)h=Y0+BH-y;
        cornerBrackets(x,y,w,h,16,Night,Sun);
        /* Fine center crosshair over the targeted sea cell. */
        int cx=X0+aimX*Tile+12,cy=Y0+aimY*Tile+12;
        fill(cx-6,cy,13,1,Night);fill(cx,cy-6,1,13,Night);
        fill(cx-5,cy,11,1,Sun);fill(cx,cy-5,1,11,Sun);
    }
    if(game.phase==Signal)guns();
}

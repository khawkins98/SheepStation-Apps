#pragma once
/* Both front ends draw at the original 640 by 480 desktop scale. */
#include "Sprites.h"

static int shoreX[BH];
static int shoreReady;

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
static void initShore(void){
    if(shoreReady)return;
    shoreReady=1;
    static const int wave[32]={
        0,1,2,2,3,3,2,2,1,0,-1,-2,-2,-3,-3,-2,
        -1,0,1,1,2,1,0,-1,-2,-2,-1,0,1,2,1,0
    };
    for(int py=0;py<BH;py++){
        int seg=py-12;
        int r0,t;
        if(seg<0){r0=0;t=0;}
        else{
            r0=seg/Tile;
            t=seg-r0*Tile;
            if(r0>=Rows-1){r0=Rows-1;t=0;}
        }
        int a=beach[r0]*Tile-2;
        int b=r0+1<Rows?beach[r0+1]*Tile-2:a;
        int ease=(t*t*(3*Tile-2*t))/(Tile*Tile);
        int edge=a+(b-a)*ease/Tile+wave[(py/3)&31];
        if(edge<5*Tile+8)edge=5*Tile+8;
        if(edge>8*Tile+3)edge=8*Tile+3;
        shoreX[py]=edge;
    }
}
static unsigned seaTone(int dist,int px,int py,unsigned tick){
    if(dist<=0)return dist>=-2?0xcba669:0xebd294;
    int d=((px^py)&2)!=0;
    int foam=3+(int)((tick/16+(unsigned)(py/9))&1u);
    if(dist<=foam)return Foam;
    if(dist<=foam+2)return d?0x62bcc0:0x42a4ab;
    if(dist==foam+5&&((px+py+(int)(tick/12))&15)<5)return 0x99dfd8;
    if(dist<=16)return 0x2f8a93;
    if(dist<=20)return d?0x2f8a93:0x22697f;
    if(dist==21)return 0x36949c;
    if(dist<=40)return 0x22697f;
    if(dist<=45)return d?0x22697f:0x1a506b;
    if(dist==46)return 0x2c788c;
    if(dist<=76)return 0x1a506b;
    if(dist<=84)return d?0x1a506b:0x14354c;
    return 0x14354c;
}
static void lighthouse(int x,int y,int lit){
    blitChart(x-2,y-6,28,30,lit?spriteLightLit:spriteLightOpen);
}
static void wallTile(int col,int row,const Voyage *v,int x,int y){
    int n=hasWall(v,col,row-1),e=hasWall(v,col+1,row);
    int s=hasWall(v,col,row+1),w=hasWall(v,col-1,row);
    int corner=(n!=s&&e!=w)||(!n&&!s&&!e&&!w);
    /* Base stone parapet deck */
    fill(x,y,24,24,0x8b95a0);
    /* Irregular ashlar flagstone deck joints */
    fill(x,y+7,24,1,0x646f7c);
    fill(x,y+14,24,1,0x646f7c);
    fill(x+((row&1)?11:6),y,1,7,0x697481);
    fill(x+((row&1)?5:15),y+8,1,6,0x697481);
    fill(x+1,y+1,10,1,0xa7b0b8);
    fill(x+12,y+8,11,1,0xa7b0b8);
    if(!n){
        /* North crenellated parapet teeth with sunlit caps & embrasure shadows */
        fill(x,y,24,1,0x192430);
        fill(x,y+1,24,4,0x3c4856);
        fill(x,y+1,6,3,0xdcd7c8);fill(x,y+1,6,1,0xeee9da);
        fill(x+9,y+1,6,3,0xdcd7c8);fill(x+9,y+1,6,1,0xeee9da);
        fill(x+18,y+1,6,3,0xdcd7c8);fill(x+18,y+1,6,1,0xeee9da);
        fill(x,y+5,24,1,0xb2babf);
    }
    if(!s){
        /* Tall 2.5D south-facing masonry cliff face */
        fill(x,y+14,24,1,0xc6cac2);
        fill(x,y+15,24,8,0x586472);
        fill(x,y+18,24,1,0x37424f);
        fill(x+((col&1)?7:11),y+15,1,3,0x37424f);
        fill(x+((col&1)?16:4),y+19,1,4,0x37424f);
        fill(x+((col&1)?3:14),y+19,1,4,0x37424f);
        fill(x+1,y+15,9,1,0x73808e);
        fill(x+12,y+15,10,1,0x73808e);
        fill(x+5,y+19,8,1,0x677382);
        fill(x+15,y+19,7,1,0x677382);
        fill(x,y+23,24,1,0x192430);
    }
    if(!w){
        fill(x,y,1,24,0x192430);
        fill(x+1,y,3,24,0xb8bfc2);
        if(n&&s){
            fill(x+1,y+4,2,4,0x495563);
            fill(x+1,y+13,2,4,0x495563);
        }
    }
    if(!e){
        fill(x+23,y,1,24,0x192430);
        fill(x+20,y,3,24,0x566270);
        if(n&&s){
            fill(x+21,y+5,2,4,0x394452);
            fill(x+21,y+14,2,4,0x394452);
        }
    }
    if(corner){
        /* Proud 3D corner bastion watchtower with 4 corner merlons & south wall */
        fill(x+2,y+1,20,22,0x192430);
        fill(x+3,y+2,18,13,0x98a2ac);
        fill(x+3,y+15,18,7,0x566270);
        fill(x+3,y+18,18,1,0x37424f);
        fill(x+9,y+15,1,3,0x37424f);
        fill(x+14,y+19,1,3,0x37424f);
        fill(x+6,y+19,1,3,0x37424f);
        fill(x+3,y+14,18,1,0xd8d3c4);
        /* Recessed center turret deck */
        fill(x+7,y+6,10,6,0x697481);
        fill(x+7,y+6,10,1,0x434e5b);
        fill(x+7,y+6,1,6,0x434e5b);
        /* Four crisp corner merlon capstones */
        fill(x+3,y+2,4,4,0xe6e2d5);fill(x+4,y+5,3,1,0x8b95a0);
        fill(x+17,y+2,4,4,0xd1d1c8);fill(x+17,y+5,3,1,0x737e8a);
        fill(x+3,y+11,4,3,0xdad6c8);
        fill(x+17,y+11,4,3,0xb4bac0);
    }
    /* Crumbled jagged stone edge directly facing an open ring breach */
    if(!s&&isBreachRim(col,row+1,v)){
        fill(x+3,y+20,6,4,0x4a433b);fill(x+14,y+19,7,5,0x4a433b);
        fill(x+4,y+19,3,2,0x88929c);fill(x+16,y+20,4,2,0x6d7782);
        fill(x+9,y+22,3,2,0x9ca4ab);
    }
    if(!n&&isBreachRim(col,row-1,v)){
        fill(x+4,y,5,4,0x4a433b);fill(x+15,y,6,4,0x4a433b);
        fill(x+5,y+1,3,2,0x969fa7);fill(x+16,y+1,3,2,0x78828d);
    }
    if(!w&&isBreachRim(col-1,row,v)){
        fill(x,y+5,4,5,0x4a433b);fill(x,y+14,4,5,0x4a433b);
        fill(x+1,y+6,2,3,0x969fa7);fill(x+1,y+15,2,2,0x757f89);
    }
    if(!e&&isBreachRim(col+1,row,v)){
        fill(x+20,y+6,4,5,0x4a433b);fill(x+20,y+14,4,5,0x4a433b);
        fill(x+21,y+7,2,3,0x7f8993);fill(x+21,y+15,2,2,0x66707a);
    }
}
static void cornerBrackets(int x,int y,int w,int h,int arm,unsigned outer,unsigned inner){
    fill(x,y,arm,3,outer);fill(x,y,3,arm,outer);
    fill(x+1,y+1,arm-2,1,inner);fill(x+1,y+1,1,arm-2,inner);
    fill(x+w-arm,y,arm,3,outer);fill(x+w-3,y,3,arm,outer);
    fill(x+w-arm+1,y+1,arm-2,1,inner);fill(x+w-2,y+1,1,arm-2,inner);
    fill(x,y+h-3,arm,3,outer);fill(x,y+h-arm,3,arm,outer);
    fill(x+1,y+h-2,arm-2,1,inner);fill(x+1,y+h-arm+1,1,arm-2,inner);
    fill(x+w-arm,y+h-3,arm,3,outer);fill(x+w-3,y+h-arm,3,arm,outer);
    fill(x+w-arm+1,y+h-2,arm-2,1,inner);fill(x+w-2,y+h-arm+1,1,arm-2,inner);
}
#include "Shot.h"
#include "Breakwater.h"
#include "Fleet.h"

static void wavelet(int x,int y,unsigned trough,unsigned crest){
    if(x<X0||x+7>=X0+BW||y<Y0||y+2>=Y0+BH)return;
    fill(x+1,y+1,5,1,trough);
    fill(x,y,2,1,crest);
    fill(x+2,y,3,1,tintRGB(crest,18));
    fill(x+5,y,1,1,crest);
}
static void oceanCell(int col,int row,int x,int y){
    int x0=col*Tile,y0=row*Tile;
    int minDist=shoreX[y0]-(x0+Tile);
    if(minDist>86){
        /* Fast deep-ocean tile fill with gentle drifting crescent wavelets. */
        fill(x,y,24,24,0x14354c);
        int h=(col*31+row*17+col*row*7)%29;
        int drift=(int)((seaClock/16+(unsigned)(row*3+col))&7u);
        wavelet(x+2+(h+drift)%12,y+5+(h*3)%12,0x0f2a3d,0x2b5c77);
        if(h%2==0)wavelet(x+1+(h*5+drift)%13,y+16-(h%4),0x0f2a3d,0x346a82);
        return;
    }
    for(int dy=0;dy<24;dy+=2){
        int py=y0+dy;
        int sx=shoreX[py];
        int i=0;
        while(i<24){
            unsigned c=seaTone(sx-(x0+i),x0+i,py,seaClock);
            int s=i++;
            while(i<24&&seaTone(sx-(x0+i),x0+i,py,seaClock)==c)i++;
            fill(x+s,y+dy,i-s,2,c);
        }
    }
    /* Crisp drifting crescent wavelets over mid-water and shoals. */
    int h=(col*19+row*23)%17;
    int drift=(int)((seaClock/16+(unsigned)row)&7u);
    int wx=x+2+(h+drift)%10,wy=y+6+(h%10);
    int d=shoreX[wy-Y0]-(wx-X0);
    if(d>12)wavelet(wx,wy,d>44?0x113347:0x1b5369,d>44?0x3b768f:0x60bac0);
}
static void courtyardCell(int col,int row,int x,int y,const Voyage *view){
    int nearLit=0;
    for(int k=0;k<2;k++){
        if(view->lit[k]&&magnitude(col-lights[k].x)<=1&&magnitude(row-lights[k].y)<=1)
            nearLit=1;
    }
    int v=(col*5+row*3)&3;
    unsigned base=nearLit?0xebd082:0xd8b56c;
    unsigned alt=nearLit?0xe0be6f:0xcca75e;
    unsigned warm=nearLit?0xf3dc92:0xe4c67c;
    unsigned hi=nearLit?0xfceab2:0xf1d691;
    unsigned mortar=nearLit?0xb68d46:0x9e7b40;
    fill(x,y,24,24,mortar);
    if(v==0){
        fill(x+1,y+1,11,7,base);fill(x+1,y+1,11,1,hi);
        fill(x+13,y+1,10,7,alt);fill(x+13,y+1,10,1,hi);
        fill(x+1,y+9,6,6,warm);fill(x+1,y+9,6,1,hi);
        fill(x+8,y+9,15,6,base);fill(x+8,y+9,15,1,hi);
        fill(x+1,y+16,13,7,alt);fill(x+1,y+16,13,1,hi);
        fill(x+15,y+16,8,7,warm);fill(x+15,y+16,8,1,hi);
    }else if(v==1){
        fill(x+1,y+1,7,11,alt);fill(x+1,y+1,7,1,hi);
        fill(x+9,y+1,14,6,warm);fill(x+9,y+1,14,1,hi);
        fill(x+9,y+8,8,7,base);fill(x+9,y+8,8,1,hi);
        fill(x+18,y+8,5,7,alt);fill(x+18,y+8,5,1,hi);
        fill(x+1,y+13,7,10,base);fill(x+1,y+13,7,1,hi);
        fill(x+9,y+16,14,7,warm);fill(x+9,y+16,14,1,hi);
    }else if(v==2){
        fill(x+1,y+1,14,6,warm);fill(x+1,y+1,14,1,hi);
        fill(x+16,y+1,7,11,base);fill(x+16,y+1,7,1,hi);
        fill(x+1,y+8,6,8,alt);fill(x+1,y+8,6,1,hi);
        fill(x+8,y+8,7,8,base);fill(x+8,y+8,7,1,hi);
        fill(x+16,y+13,7,10,alt);fill(x+16,y+13,7,1,hi);
        fill(x+1,y+17,14,6,warm);fill(x+1,y+17,14,1,hi);
    }else{
        fill(x+1,y+1,10,8,base);fill(x+1,y+1,10,1,hi);
        fill(x+12,y+1,11,8,warm);fill(x+12,y+1,11,1,hi);
        fill(x+1,y+10,13,6,alt);fill(x+1,y+10,13,1,hi);
        fill(x+15,y+10,8,6,base);fill(x+15,y+10,8,1,hi);
        fill(x+1,y+17,9,6,warm);fill(x+1,y+17,9,1,hi);
        fill(x+11,y+17,12,6,alt);fill(x+11,y+17,12,1,hi);
    }
    /* Conical lantern ray wash aligned flush with spriteLightLit lantern dome. */
    for(int k=0;k<2;k++){
        if(!view->lit[k]||row!=lights[k].y||magnitude(col-lights[k].x)!=1)continue;
        int leftSide=col<lights[k].x;
        for(int s=0;s<6;s++){
            int w=4;
            int sx=leftSide?x+20-s*w:x+s*w;
            int halfH=2+s/2;
            fill(sx,y+4-halfH,w,halfH*2+1,s<3?0xfceab2:0xf3dc92);
        }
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
        /* Unified lush twilight coastal meadow grass — no grid lines or tile seams. */
        fill(x,y,24,24,0x5e8858);
        fill(x+(a*3)%14,y+(a*5)%14,5,3,0x689260);
        fill(x+(a*7)%16,y+(a*3+9)%16,4,2,0x567e50);
        if(a%4==0){
            fill(x+4+a%11,y+5+a%10,2,2,0x739d68);
            fill(x+14-(a%7),y+15+(a%5),2,1,0x4b7248);
        }else if(a%3==0){
            fill(x+7+a%9,y+10+a%9,1,2,0x4a7047);
            fill(x+9+a%9,y+11+a%9,1,2,0x4a7047);
        }
        if(a==7||a==23)fill(x+6+a%9,y+7+a%8,2,2,0xdfd9a7);
    }else{
        courtyardCell(col,row,x,y,view);
    }
    /* Smooth sandy margin tapering seamlessly to zero on cove edges. */
    if(col==coast){
        for(int dy=0;dy<24;dy+=2){
            int sx=shoreX[row*Tile+dy]-col*Tile;
            int sandW=sx+5;
            if(sandW>11)sandW=11;
            if(sandW>0){
                fill(x,y+dy,sandW,2,0xebd294);
                fill(x+sandW,y+dy,1,2,0xcab070);
            }
        }
    }
    /* Multi-step SE cast drop shadow from adjacent walls. */
    if(!view->wall[i]){
        unsigned s1=view->exposed[i]?0x38553a:0x967338;
        unsigned s2=view->exposed[i]?0x496d49:0xb38d4a;
        if(hasWall(view,col,row-1)){fill(x,y,24,2,s1);fill(x,y+2,24,2,s2);}
        if(hasWall(view,col-1,row)){fill(x,y,2,24,s1);fill(x+2,y,2,24,s2);}
    }
    /* Three-variant woodland clusters with sub-tile jitter breaking the grid. */
    if((col>=16||row==0||row==12)&&a%3!=0&&!view->wall[i]&&!tower&&view->exposed[i]){
        int variant=a%3;
        int ox=(a%5)-2,oy=(a%4)-2;
        if(variant==0)blitChart(x+3+ox,y+oy,18,22,spritePineTall);
        else if(variant==1)blitChart(x+2+ox,y+2+oy,20,20,spritePineBroad);
        else blitChart(x+1+ox,y+2+oy,22,20,spritePineTwin);
    }
    if(view->wall[i]){
        if(flash&&effect==MasonryFX&&depth>0&&!past[depth-1].wall[i])
            settle(x,y,flash-1,col,row,view);
        else
            wallTile(col,row,view,x,y);
    }
    if(tower)lighthouse(x,y,view->lit[tower-1]);
    if(isBreachRim(col,row,view)){
        int freshHit=0;
        if(game.phase>=Report&&!incoming()){
            for(int k=0;k<game.count;k++)
                if(game.fleet[k].hull&&game.fleet[k].hit.x==col&&game.fleet[k].hit.y==row)
                    freshHit=1;
        }
        if(!freshHit){
            /* Recessed weathered rubble foundation with dashed honey-gold rim and '+'. */
            fill(x+1,y+1,22,22,0x362e28);
            fill(x+2,y+2,20,20,0x52463c);
            fill(x+3,y+4,4,3,0x8a929a);
            fill(x+16,y+15,4,4,0x6e7780);
            fill(x+17,y+4,3,2,0x99a1a8);
            fill(x+4,y+17,3,3,0x6f767c);
            for(int j=1;j<23;j+=5){
                int seg=j+3>23?23-j:3;
                fill(x+j,y+1,seg,2,Sun);fill(x+j,y+21,seg,2,Sun);
                fill(x+1,y+j,2,seg,Sun);fill(x+21,y+j,2,seg,Sun);
            }
            fill(x+7,y+12,12,2,0x192430);fill(x+12,y+7,2,12,0x192430);
            fill(x+6,y+11,12,2,Snow);fill(x+11,y+6,2,12,Snow);
        }
    }
}

static void chart(void){
    initShore();
    for(int row=0;row<Rows;row++)for(int col=0;col<Cols;col++)terrain(col,row);
    /* Refined nautical compass rose watermark in deep NW sea. */
    blitChart(X0+10,Y0+7,30,30,spriteCompass);
    /* Coastal sea stacks tucked inside shallow shoal columns (col >= 5). */
    blitChart(X0+(beach[3]-1)*Tile,Y0+3*Tile+5,18,16,spriteRock);
    blitChart(X0+(beach[8]-1)*Tile,Y0+8*Tile+4,18,16,spriteRock);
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
        unsigned rc=burstSize(&game,aimX,aimY)?Sun:0x6b8da1;
        cornerBrackets(x,y,w,h,16,Night,rc);
        /* Open-center tactical crosshair leaves ship numerals clear. */
        int cx=X0+aimX*Tile+12,cy=Y0+aimY*Tile+12;
        fill(cx-9,cy,5,1,Night);fill(cx+5,cy,5,1,Night);
        fill(cx,cy-9,1,5,Night);fill(cx,cy+5,1,5,Night);
        fill(cx-8,cy,4,1,rc);fill(cx+5,cy,4,1,rc);
        fill(cx,cy-8,1,4,rc);fill(cx,cy+5,1,4,rc);
    }
    if(game.phase==Signal)guns();
}

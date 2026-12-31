#pragma once
/* Extracted sailing warships inside their aiming cells. Rocking and wake
   are cosmetic so taking time to aim cannot change the shot. */
static unsigned seaClock;
static void sail(const Raider *s,int n,int target,int sinking){
    static const int bob[]={0,0,-1,-1,0,1,1,0};
    unsigned beat=(seaClock/(s->armored?13:8)+(unsigned)n*3u)%8u;
    int x=Tile*s->pos.x,y=Tile*s->pos.y+bob[beat];
    int drop=sinking*sinking/18;
    int top=y+drop;
    int smoke=s->armored&&s->hull==1;
    if(target)cornerBrackets(x,Tile*s->pos.y,24,24,6,Night,Mint);
    /* Shimmering wake ripple underneath the hull. */
    fillChart(x+3+(int)(beat%2),y+22,16,1,0x103044);
    fillChart(x+1+(int)((beat+1)%3),y+21,20,1,Foam);
    if(drop<10){
        blitAtlasClipped(x-2,top,s->armored?ATLAS_SHIP_HEAVY:ATLAS_SHIP_LIGHT,
                         top+22>BH?BH:(Tile*s->pos.y+22));
    }
    if(smoke||sinking){
        for(int i=0;i<4;i++){
            int t=((int)beat+2*i)%8;
            particle(x+7-t,y+9-2*t,1+t/4,t<4?0x423c40:0xb5b0a4);
        }
    }
    if(sinking){
        for(int i=0;i<6;i++){
            int dx=(i%2?1:-1)*sinking*(i/2+1)/2;
            int dy=sinking*sinking/9-sinking*(i%3+1);
            particle(x+12+dx,y+14+dy,1,i%2?Sun:Foam);
        }
    }
}
static void broadside(const Raider *s,int x,int y){
    int t=flash-1-SalvoStart;
    if(t<0)return;
    int mx=s->pos.x*Tile+23,my=s->pos.y*Tile+14;
    if(t<13){
        particle(mx+5,my,6-t/2,t<6?Sun:0x9a9893);
        particle(mx+10+t,my-t,3,t<5?Snow:0xd9d3bb);
    }
    int span=SalvoHit-SalvoStart;
    for(int k=3;k>=0;k--){
        int u=t-k;
        if(u<0)continue;
        int px=mx+(x-mx)*u/span;
        int py=my+(y-my)*u/span-4*26*u*(span-u)/(span*span);
        if(!k)particle(px,py,4,Sun);
        particle(px,py,k?1:3,k?Snow:Night);
    }
}
static void strikeBadgeBox(int x,int y,int target){
    unsigned bg=target?Sage:SignalRed;
    unsigned hi=target?Mint:0xe67267;
    unsigned lo=target?0x25493d:0x812722;
    fillChart(x+10,y+1,13,14,0x192430);
    fillChart(x+11,y+2,11,12,bg);
    fillChart(x+11,y+2,11,1,hi);
    fillChart(x+11,y+2,1,12,hi);
    fillChart(x+11,y+13,11,1,lo);
    fillChart(x+21,y+2,1,12,lo);
}
static void drawFleet(void){
    for(int i=0;i<game.count;i++){
        const Raider *s=&game.fleet[i];
        int sinking=0;
        if(flash&&effect==CannonFX&&depth>0){
            const Raider *previous=&past[depth-1].fleet[i];
            if(flash<=FlightTicks)s=previous;
            else if(previous->hull&&!s->hull&&flash<=FlightTicks+18){
                s=previous;sinking=flash-FlightTicks;
            }
        }
        if(!s->hull)continue;
        int x=Tile*s->hit.x,y=Tile*s->hit.y;
        int target=aiming&&game.phase==Signal&&game.shots&&inBurst(s,aimX,aimY)&&aimX<beach[aimY];
        if(game.phase<=Report||(flash&&effect==VolleyFX))
            sail(s,i+1,target,sinking);
        if(sinking)continue;
        if(game.phase<Report||incoming()){
            strikeBadgeBox(x,y,target);
            if(incoming())broadside(s,x+12,y+12);
        }else{
            int age=flash-SalvoHit-1;
            if(flash&&effect==VolleyFX&&age<18){
                if(beforeVolley.wall[indexAt(s->hit.x,s->hit.y)])crumble(x,y,age);
                if(age<9){particle(x+12,y+12,11-age,SignalRed);particle(x+12,y+12,8-age,Sun);}
            }
            blitAtlasChart(x,y,ATLAS_CRATER);
        }
    }
}
static void drawFleetLabels(void){
    static const int bob[]={0,0,-1,-1,0,1,1,0};
    for(int i=0;i<game.count;i++){
        const Raider *s=&game.fleet[i];
        int sinking=0;
        if(flash&&effect==CannonFX&&depth>0){
            const Raider *previous=&past[depth-1].fleet[i];
            if(flash<=FlightTicks)s=previous;
            else if(previous->hull&&!s->hull&&flash<=FlightTicks+18){
                s=previous;sinking=flash-FlightTicks;
            }
        }
        if(!s->hull)continue;
        unsigned beat=(seaClock/(s->armored?13:8)+(unsigned)(i+1)*3u)%8u;
        int sx=X0+Tile*s->pos.x;
        int sy=Y0+Tile*s->pos.y+bob[beat];
        if(!sinking&&(game.phase<=Report||(flash&&effect==VolleyFX))){
            integer(sx+(s->armored?9:7),sy+(s->armored?15:13),9,s->armored?Snow:Night,i+1);
        }
        if(!sinking&&(game.phase<Report||incoming())){
            integer(X0+Tile*s->hit.x+13,Y0+Tile*s->hit.y+11,9,Snow,i+1);
        }
    }
}

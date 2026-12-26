#pragma once
/* Detailed sailing raiders inside their aiming cells. Rocking and wake
   are cosmetic so taking time to aim cannot change the shot. */
static unsigned seaClock;
static int incoming(void){return flash&&effect==VolleyFX&&flash<=SalvoHit;}
static void sail(const Raider *s,int n,int target,int sinking){
    static const int bob[]={0,0,-1,-1,0,1,1,0};
    unsigned beat=(seaClock/(s->armored?13:8)+(unsigned)n*3u)%8u;
    int x=X0+Tile*s->pos.x,y=Y0+Tile*s->pos.y+bob[beat];
    int drop=sinking*sinking/18;
    int top=y+drop;
    int smoke=s->armored&&s->hull==1;
    if(target)cornerBrackets(x,Y0+Tile*s->pos.y,24,24,6,Night,Mint);
    /* Shimmering wake ripple underneath the hull. */
    fill(x+3+(int)(beat%3),y+22,12,1,0x5ec0c4);
    fill(x+1+(int)((beat+1)%3),y+21,18,1,Foam);
    if(drop<10){
        blitClipped(x,top,24,24,s->armored?spriteShipHeavy:spriteShipLight,
                    X0,Y0,X0+BW,top+22>Y0+BH?Y0+BH:(Y0+Tile*s->pos.y+22));
        /* Crisp centered numeral inside the billowing main sail. */
        if(!sinking&&drop<3)
            integer(x+6,top+12,9,s->armored?Snow:Night,n);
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
    int mx=X0+s->pos.x*Tile+23,my=Y0+s->pos.y*Tile+14;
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
static void strikeBadge(int x,int y,int n,int target){
    unsigned bg=target?Sage:SignalRed;
    unsigned hi=target?Mint:0xe67267;
    unsigned lo=target?0x25493d:0x812722;
    fill(x+9,y+2,14,15,0x1d2935);
    fill(x+10,y+3,12,13,bg);
    fill(x+10,y+3,12,1,hi);
    fill(x+10,y+3,1,13,hi);
    fill(x+10,y+15,12,1,lo);
    fill(x+21,y+3,1,13,lo);
    integer(x+13,y+13,10,Snow,n);
}
static void drawFleet(void){
    for(int i=0;i<game.count;i++){
        const Raider *s=&game.fleet[i];
        int sinking=0;
        if(flash&&effect==CannonFX){
            const Raider *previous=&past[depth-1].fleet[i];
            if(flash<=FlightTicks)s=previous;
            else if(previous->hull&&!s->hull&&flash<=FlightTicks+18){
                s=previous;sinking=flash-FlightTicks;
            }
        }
        if(!s->hull)continue;
        int x=X0+Tile*s->hit.x,y=Y0+Tile*s->hit.y;
        int target=aiming&&game.phase==Signal&&game.shots&&inBurst(s,aimX,aimY)&&aimX<beach[aimY];
        if(game.phase<Report||(flash&&effect==VolleyFX))
            sail(s,i+1,target,sinking);
        if(sinking)continue;
        if(game.phase<Report||incoming()){
            strikeBadge(x,y,i+1,target);
            if(incoming())broadside(s,x+12,y+12);
        }else{
            int age=flash-SalvoHit-1;
            if(flash&&effect==VolleyFX&&age<18){
                if(beforeVolley.wall[indexAt(s->hit.x,s->hit.y)])crumble(x,y,age);
                if(age<9){particle(x+12,y+12,11-age,SignalRed);particle(x+12,y+12,8-age,Sun);}
            }
            fill(x+2,y+9,20,6,0x1d2935);fill(x+9,y+2,6,20,0x1d2935);
            fill(x+3,y+10,18,4,SignalRed);fill(x+10,y+3,4,18,SignalRed);
            fill(x+9,y+9,6,6,Sun);
        }
    }
}

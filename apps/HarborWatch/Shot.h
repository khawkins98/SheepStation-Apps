#pragma once
/* Extracted wheeled iron coastal gun on the seaward side of each lit tower
   (or north battery when both lights are open). The firing gun recoils. */
static void particle(int x,int y,int r,unsigned color){
    if(x-r>=0&&x+r<BW&&y-r>=0&&y+r<BH)
        fillChart(x-r,y-r,2*r+1,2*r+1,color);
}
static void guns(void){
    int tick=flash-1;
    int side=game.lit[0]!=game.lit[1]?game.lit[1]:(burstY>6);
    int tx=burstX*Tile+12,ty=burstY*Tile+12;
    int mx=0,my=0;
    for(int i=0;i<2;i++){
        int drawGun=game.lit[i]||(!game.lit[0]&&!game.lit[1]&&i==0);
        int kick=flash&&i==side&&tick<9?(9-tick)/2:0;
        int gx=(lights[i].x-1)*Tile+kick;
        int gy=lights[i].y*Tile+2;
        if(drawGun){
            darkenChart(gx+2,gy+17,22,4,70,100);
            blitAtlasChart(gx,gy,ATLAS_CANNON);
        }
        if(i==side){mx=gx+1;my=gy+7;}
    }
    if(!flash)return;
    if(tick<15){
        for(int i=0;i<5;i++){
            int x=mx-5-tick*(2+i%2)-i*2,y=my-tick-i*3+6;
            particle(x,y,1+(15-tick)/4,tick<5?Sun:0xc2d5d9);
        }
        if(tick<6){fillChart(mx-16,my-2,17,5,Sun);particle(mx-4,my,4,Snow);}
    }
    if(tick<FlightTicks){
        int height=my<ty?my-6:ty-6;
        if(height>50)height=50;
        for(int i=6;i>=0;i--){
            int t=tick-i;
            if(t<0)continue;
            int x=mx+(tx-mx)*t/FlightTicks;
            int y=my+(ty-my)*t/FlightTicks-4*height*t*(FlightTicks-t)/(FlightTicks*FlightTicks);
            if(!i)particle(x,y,5,SignalRed);
            particle(x,y,i>3?1:3,i>3?0xff8c36:i?Sun:Snow);
        }
    }else{
        int t=tick-FlightTicks;
        static const int dir[][2]={{0,-10},{5,-9},{9,-5},{10,0},{9,5},{5,9},
                                   {0,10},{-5,9},{-9,5},{-10,0},{-9,-5},{-5,-9}};
        for(int i=0;i<12;i++){
            int r=4+t*2-i%2*t/2;
            int x=tx+dir[i][0]*r/10,y=ty+dir[i][1]*r/10+t*t/32;
            particle(x,y,3-t/7,i%2?Sun:Snow);
            particle((x+tx)/2,(y+ty)/2,1,Foam);
        }
        if(t<8){particle(tx,ty,10-t,Sun);particle(tx,ty,7-t,Snow);}
    }
}

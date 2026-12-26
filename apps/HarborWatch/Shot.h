#pragma once
/* A gun on the seaward side of each tower. The nearer gun recoils.
   Clip sparks at the chart edges for shots on the outermost squares. */
static void particle(int x,int y,int r,unsigned color){
    if(x-r>=X0&&x+r<X0+BW&&y-r>=Y0&&y+r<Y0+BH)
        fill(x-r,y-r,2*r+1,2*r+1,color);
}
static void guns(void){
    int tick=flash-1,side=burstY>6;
    int tx=X0+burstX*Tile+12,ty=Y0+burstY*Tile+12;
    int mx=0,my=0;
    for(int i=0;i<2;i++){
        int x=X0+lights[i].x*Tile-9,y=Y0+lights[i].y*Tile+16;
        int kick=flash&&i==side&&tick<9?(9-tick)/2:0;
        fill(x-7,y+3,16,5,Night);
        for(int k=0;k<4;k++){
            fill(x+kick-4*k,y-k*2-4,7,8,Night);
            fill(x+kick-4*k,y-k*2-3,6,2,0xa7bec6);
        }
        fill(x+kick-14,y-11,4,10,Night);
        fill(x+kick-13,y-10,2,8,Sun);
        particle(x+2,y+2,4,0x794025);particle(x+2,y+2,2,Sun);
        if(i==side){mx=x-15;my=y-6;}
    }
    if(!flash)return;
    if(tick<15){
        for(int i=0;i<5;i++){
            int x=mx-5-tick*(2+i%2)-i*2,y=my-tick-i*3+6;
            particle(x,y,1+(15-tick)/4,tick<5?Sun:0xc2d5d9);
        }
        if(tick<6){fill(mx-19,my-2,20,5,Sun);particle(mx-6,my,4,Snow);}
    }
    if(tick<FlightTicks){
        int height=my<ty?my-Y0-6:ty-Y0-6;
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

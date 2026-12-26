#pragma once
/* Only new masonry moves. Tiles shared with an older wall stay anchored. */
static void settle(int x,int y,int t){
    int lift=t<5?12-t*t/2:t==7?2:t==8?1:0;
    if(lift>y-Y0)lift=y-Y0;
    fill(x,y,24,24,0x596547);
    stone(x,y-lift);
    if(t<5)return;
    int age=t-5;
    for(int k=0;k<8;k++){
        int dx=7+age*(1+k%2);
        int dy=age*(3+k%3)/2-age*age/7;
        particle(x+12+(k<4?-dx:dx),y+18-dy-k%4*3,age<9?2:1,k%2?Snow:0xd9bf82);
    }
}
static int crest(int y){
    static const int curl[]={0,5,8,10,9,6,2,-3,-9,-11,-8,-4};
    return X0-16+(flash-1)*7+curl[((y-Y0)/6+flash/3)%12];
}
static void wash(int x,int y,int land){
    /* Cut the moving foam into strips at the edges of each flooded cell. */
    for(int j=0;j<Tile;j+=6){
        int right=crest(y+j)-x;
        int left=right-140;
        if(left>=Tile||right<=0)continue;
        int a=left>0?left:0,b=right<Tile?right:Tile;
        int top=y+j;
        fill(x+a,top,b-a,6,land?0x338a99:0x256d87);
        int lip=right-16>a?right-16:a;
        if(lip<b)fill(x+lip,top,b-lip,6,0x5ac1bd);
        int foam=right-5>a?right-5:a;
        if(foam<b)fill(x+foam,top,b-foam,6,Snow);
        int fleck=right-22-((top*7+flash*3)%84);
        if(fleck>=a&&fleck+5<=b)fill(x+fleck,top+2,5,2,Foam);
    }
}
static void crumble(int x,int y,int age){
    for(int k=0;k<8;k++){
        int dx=age*(2+k%3)/2;
        int dy=age*(3+k%4)/2-age*age/6;
        particle(x+12+(k<4?-dx:dx),y+12-dy+k%3*3,3-age/6,k%2?Snow:0x586371);
    }
}

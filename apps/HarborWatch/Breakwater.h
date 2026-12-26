#pragma once
/* Only new masonry moves. Tiles shared with an older wall stay anchored. */
static void settle(int x,int y,int t,int col,int row,const Voyage *view){
    int lift=t<5?12-t*t/2:t==7?2:t==8?1:0;
    if(lift>y-Y0)lift=y-Y0;
    fill(x,y,24,24,view->exposed[indexAt(col,row)]?0x466646:0xb28b49);
    wallTile(col,row,view,x,y-lift);
    if(t<5)return;
    int age=t-5;
    for(int k=0;k<8;k++){
        int dx=7+age*(1+k%2);
        int dy=age*(3+k%3)/2-age*age/7;
        particle(x+12+(k<4?-dx:dx),y+18-dy-k%4*3,age<9?2:1,k%2?Snow:0xd9bf82);
    }
}
static void crumble(int x,int y,int age){
    for(int k=0;k<8;k++){
        int dx=age*(2+k%3)/2;
        int dy=age*(3+k%4)/2-age*age/6;
        particle(x+12+(k<4?-dx:dx),y+12-dy+k%3*3,3-age/6,k%2?Snow:0x586371);
    }
}

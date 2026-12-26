#pragma once
/* Harbor Watch. Coordinates are zero based. All randomness and game state
   live in Voyage so undo and replay do not depend on the clock. */
enum { Cols=18, Rows=13, Cells=Cols*Rows, Tides=7, Lives=4, MaxSqualls=7 };
enum { Build, Signal, Report, Won, Lost };
enum { Advance=1, Rotate, Undo, NewVoyage, Guide, ToggleSound };
typedef struct { int x,y; } ChartCell;
typedef struct { ChartCell cloud, hit; int active; } Squall;
typedef struct {
    unsigned seed;
    int tide,phase,life,score,placed,turn,shots,cleared,damage,count;
    int plan[2],lit[2];
    unsigned char wall[Cells],wet[Cells];
    Squall squall[MaxSqualls];
} Voyage;
static const ChartCell lights[]={{10,3},{13,9}};
static const int beach[Rows]={8,7,6,6,7,6,7,8,7,6,6,7,8};
static const ChartCell shapes[][3]={
    {{0,0},{0,-1},{0,1}}, {{0,0},{0,1},{1,0}},
    {{0,0},{1,0},{0,0}}, {{0,0},{0,0},{0,0}}
};
static int magnitude(int n){return n<0?-n:n;}
static int inside(int x,int y){return x>=0&&x<Cols&&y>=0&&y<Rows;}
static int indexAt(int x,int y){return y*Cols+x;}
static int atLight(int x,int y){
    for(int i=0;i<2;i++)if(x==lights[i].x&&y==lights[i].y)return i+1;
    return 0;
}
static int drawLot(Voyage *v,int n){
    v->seed=v->seed*1664525u+1013904223u;
    return (int)((v->seed>>8)%(unsigned)n);
}
static void flood(Voyage *v){
    /* All four map edges admit high water. Diagonal joints hold. */
    int queue[Cells],head=0,tail=0;
    for(int i=0;i<Cells;i++){
        int x=i%Cols,y=i/Cols;
        v->wet[i]=!v->wall[i]&&(!x||!y||x==Cols-1||y==Rows-1);
        if(v->wet[i])queue[tail++]=i;
    }
    const int dirs[4]={1,-1,Cols,-Cols};
    while(head<tail){
        int p=queue[head++];
        for(int d=0;d<4;d++){
            int q=p+dirs[d];
            if(q<0||q>=Cells||magnitude(q%Cols-p%Cols)>1||v->wet[q]||v->wall[q])continue;
            v->wet[q]=1;
            queue[tail++]=q;
        }
    }
    for(int i=0;i<2;i++)v->lit[i]=!v->wet[indexAt(lights[i].x,lights[i].y)];
}
static ChartCell rim(int side,int slot){
    ChartCell p=lights[side];
    int along=slot%3-1;
    switch(slot/3){
        case 0:p.x-=2;p.y+=along;break;
        case 1:p.x+=along;p.y-=2;break;
        case 2:p.x+=2;p.y+=along;break;
        default:p.x+=along;p.y+=2;break;
    }
    return p;
}
static void forecast(Voyage *v){
    v->phase=Build;v->placed=v->turn=v->damage=v->cleared=0;
    v->plan[0]=v->tide==1?0:drawLot(v,3);
    v->plan[1]=v->tide==1?0:drawLot(v,4);
    v->count=3+(v->tide+1)/2;
    for(int i=0;i<v->count;i++){
        /* Pick distinct sky and impact cells. Linear probing bounds the
           search even if the random sequence repeats. */
        int pos=drawLot(v,5*11),slot=drawLot(v,12);
        Squall *s=&v->squall[i];
        s->active=1;
        for(int j=0;j<=i;j++){
            s->cloud=(ChartCell){pos%5,1+pos/5};
            int k=0;
            while(k<i&&(v->squall[k].cloud.x!=s->cloud.x||v->squall[k].cloud.y!=s->cloud.y))k++;
            if(k==i)break;
            pos=(pos+1)%55;
        }
        for(int j=0;j<=i;j++){
            s->hit=rim((i+v->tide)%2,slot);
            int k=0;
            while(k<i&&(v->squall[k].hit.x!=s->hit.x||v->squall[k].hit.y!=s->hit.y))k++;
            if(k==i)break;
            slot=(slot+1)%12;
        }
    }
    flood(v);
}
static void beginVoyage(Voyage *v,unsigned seed){
    *v=(Voyage){.seed=seed,.tide=1,.life=Lives};
    for(int i=0;i<2;i++)for(int x=-2;x<=2;x++)for(int y=-2;y<=2;y++)
        if((magnitude(x)==2||magnitude(y)==2)&&!(x==-2&&y==0))
            v->wall[indexAt(lights[i].x+x,lights[i].y+y)]=1;
    forecast(v);
}
static ChartCell block(const Voyage *v,int i){
    ChartCell p=shapes[v->plan[v->placed]][i];
    for(int r=0;r<v->turn;r++)p=(ChartCell){-p.y,p.x};
    return p;
}
/* Pieces may overlap older masonry but must add at least one new tile. */
static int fits(const Voyage *v,int x,int y){
    if(v->phase!=Build||v->placed>=2)return 0;
    int added=0;
    for(int i=0;i<3;i++){
        ChartCell p=block(v,i);
        int a=x+p.x,b=y+p.y;
        if(!inside(a,b)||a<beach[b]||atLight(a,b))return 0;
        if(!v->wall[indexAt(a,b)])added=1;
    }
    return added;
}
static int inBurst(const Squall *s,int x,int y){
    return s->active&&magnitude(s->cloud.x-x)<=1&&magnitude(s->cloud.y-y)<=1;
}
static int burstSize(const Voyage *v,int x,int y){
    if(!inside(x,y)||x>=beach[y])return 0;
    int n=0;
    for(int i=0;i<v->count;i++)n+=inBurst(v->squall+i,x,y);
    return n;
}
static int playAt(Voyage *v,int x,int y){
    if(fits(v,x,y)){
        for(int i=0;i<3;i++){
            ChartCell p=block(v,i);
            v->wall[indexAt(x+p.x,y+p.y)]=1;
        }
        v->placed++;v->turn=0;flood(v);
        return 1;
    }
    if(v->phase!=Signal||!v->shots||!burstSize(v,x,y))return 0;
    int n=0;
    for(int i=0;i<v->count;i++)if(inBurst(v->squall+i,x,y)){
        v->squall[i].active=0;n++;
    }
    v->shots--;v->cleared+=n;v->score+=50*n+25*(n-1);
    return 1;
}
static void nextPhase(Voyage *v){
    if(v->phase==Build){
        v->phase=Signal;v->shots=1+v->lit[0]+v->lit[1];
    }else if(v->phase==Signal){
        for(int i=0;i<v->count;i++)if(v->squall[i].active){
            ChartCell p=v->squall[i].hit;
            v->wall[indexAt(p.x,p.y)]=0;
        }
        flood(v);
        v->damage=2-v->lit[0]-v->lit[1];
        v->life-=v->damage;
        if(v->life<0)v->life=0;
        v->score+=100*(2-v->damage)+25*v->shots;
        v->phase=!v->life?Lost:v->tide==Tides?Won:Report;
    }else if(v->phase==Report){
        v->tide++;forecast(v);
    }
}

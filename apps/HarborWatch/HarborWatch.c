#include "LabKit.h"
#include "Platinum.h"
#include "Watch.h"
#define fill boxFill
#define textColor LabText
#define surfaceColor LabSurface
static void say(int x,int y,int size,int strong,unsigned rgb,const char *s){
    font(size,strong?bold:0,rgb);label(x,y,s);
}
#include "Chart.h"
#include "Panel.h"

static unsigned long hideAt;
static int lastX=-1,lastY=-1;
static void syncGame(void){
    LabTitle(Advance,advanceText());
    for(int i=Advance;i<=Guide;i++)LabEnable(i,enabled(i));
    if(flash)hideAt=TickCount()+14;
    LabRefresh();
}
static void command(int id){act(id,TickCount());syncGame();}
static void click(Point p){point(p.h,p.v);syncGame();}
static void key(int c){keyPress(c,TickCount());syncGame();}
static unsigned idle(void){
    if(flash&&(long)(TickCount()-hideAt)>=0){flash=0;LabRefresh();}
    if(!LabDocumentFront()||overlay||game.phase>=Report)return 12;
    Point p;GetMouse(&p);
    int x=p.h<X0?-1:(p.h-X0)/Tile,y=p.v<Y0?-1:(p.v-Y0)/Tile;
    if(x!=lastX||y!=lastY){
        lastX=x;lastY=y;
        int was=aiming;
        aim(x,y);
        if(was||aiming)LabInvalidate(X0,Y0,BW,BH);
    }
    return 3;
}
int main(void){
    static const LabItem menu[]={
        {"New voyage...",'N',NewVoyage},{"Launch flares",'G',Advance},
        {"Rotate",'R',Rotate},{"Undo",'Z',Undo},{"How to play",'H',Guide},
        {"Quit",'Q',LabQuit},{0}
    };
    if(!LabBegin("Harbor Watch",Width,Height,menu))return 1;
    if(!LabButton(Advance,"Launch flares",456,229,152)||
       !LabButton(Rotate,"Rotate",456,258,74)||
       !LabButton(Undo,"Undo",534,258,74)||
       !LabButton(Guide,"How to play",456,287,100)||
       !LabButton(NewVoyage,"New",560,287,48))return 1;
    start(TickCount());syncGame();
    LabRun((LabActions){paintGame,command,click,key,idle});
    return 0;
}

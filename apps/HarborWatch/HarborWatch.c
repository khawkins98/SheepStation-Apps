#include "LabKit.h"
#include "Platinum.h"
#include "Watch.h"
/* AppearanceLib 1.1+ and InterfaceLib exports already linked via LabKit. */
extern pascal OSErr GetFrontProcess(ProcessSerialNumber *);
extern pascal LONGINT SetThemeCursor(UInt32);
#define fill boxFill
#define textColor LabText
#define surfaceColor LabSurface
static void say(int x,int y,int size,int strong,unsigned rgb,const char *s){
    font(size,strong?bold:0,rgb);label(x,y,s);
}
static const Rect chartSrc={0,0,BH,BW};
static const Rect chartDst={Y0,X0,Y0+BH,X0+BW};
static GWorldPtr chartWorld;
static void flushChart(void);
#include "Chart.h"
#include "Panel.h"

static void flushChart(void){
    if(chartWorld){
        PixMapHandle pm=GetGWorldPixMap(chartWorld);
        if(pm&&LockPixels(pm)){
            if((*pm)->pixelSize==32){
                int stride=(*pm)->rowBytes&0x3fff;
                unsigned char *dst=(unsigned char *)GetPixBaseAddr(pm);
                if(dst){
                    for(int y=0;y<BH;y++)memcpy(dst+y*stride,chartRGB[y],(size_t)BW*4);
                    RGBColor fg,bg;
                    GetForeColor(&fg);GetBackColor(&bg);
                    ForeColor(blackColor);BackColor(whiteColor);
                    CopyBits(&((GrafPtr)chartWorld)->portBits,
                             &((GrafPtr)LabWindow())->portBits,
                             &chartSrc,&chartDst,srcCopy,NULL);
                    RGBForeColor(&fg);RGBBackColor(&bg);
                    UnlockPixels(pm);
                    return;
                }
            }
            UnlockPixels(pm);
        }
    }
    /* Safe fallback if 32-bit GWorld allocation or locking fails. */
    for(int y=0;y<BH;y++){
        int x=0;
        while(x<BW){
            unsigned c=chartRGB[y][x];
            int s=x++;
            while(x<BW&&chartRGB[y][x]==c)x++;
            boxFill(X0+s,Y0+y,x-s,1,c);
        }
    }
}

/* Keep the native control intact. LabKit draws it over the gold surround. */
static void paintWindow(void){
    paintGame();
    if(!launchReady()||!LabDocumentFront())return;
    static const unsigned glow[]={
        0xb46a0c,0xc17b12,0xdf941d,0xf5af26,0xffc442,0xffda60,0xffec94,
        0xffda60,0xffc442,0xf5af26,0xdf941d,0xc17b12
    };
    unsigned color=glow[(seaClock/8)%12];
    fill(456,225,152,31,color);
    fill(454,226,156,29,color);
    fill(452,229,160,23,color);
}
static unsigned long effectAt;
static unsigned played;
static SndChannelPtr channel;
static ExtSoundHeader hdr;
static void silence(void){
    if(channel)SndDisposeChannel(channel,true);
    channel=NULL;
}
static void playEffect(void){
    silence();
    if(soundMuted)return;
    hdr.samplePtr=(Ptr)clips[effect].pcm;hdr.numChannels=2;hdr.sampleRate=(Fixed)(ShotRate<<16);
    hdr.baseFrequency=60;hdr.encode=extSH;hdr.numFrames=clips[effect].frames;hdr.sampleSize=16;
    SndCommand cmd={bufferCmd,0,(LONGINT)&hdr};
    if(SndNewChannel(&channel,sampledSynth,0xc0,NULL)||SndDoCommand(channel,&cmd,true)){
        silence();soundMuted=1;
    }
}
static int lastX=-1,lastY=-1,crossOn;
static int isSelfFront(void){
    ProcessSerialNumber me={0,kCurrentProcess},front;
    Boolean same=false;
    return !GetFrontProcess(&front)&&!SameProcess(&me,&front,&same)&&same;
}
static int appFront(void){
    return LabDocumentFront()&&isSelfFront();
}
static void setCrossCursor(int want){
    if(!appFront()){crossOn=0;return;}
    if(want==crossOn)return;
    crossOn=want;
    if(SetThemeCursor(want?5u:0u)){
        if(want){
            CursHandle h=GetCursor(crossCursor);
            if(h)SetCursor(*h);
        }else SetCursor(&qd.arrow);
    }
}
static void syncGame(void){
    LabTitle(Advance,advanceText());
    for(int i=Advance;i<=Guide;i++)LabEnable(i,enabled(i));
    if(played!=effectNumber){
        played=effectNumber;playEffect();effectAt=TickCount();
    }else if(!flash||soundMuted)silence();
    LabTitle(ToggleSound,soundText());
    if(overlay||game.phase>=Report)setCrossCursor(0);
    LabRefresh();
}
static void command(int id){act(id,TickCount());syncGame();}
static void click(Point p){point(p.h,p.v);syncGame();}
static void key(int c){keyPress(c,TickCount());syncGame();}
static unsigned idle(void){
    if(flash){
        int previous=flash;
        animateEffect(TickCount()-effectAt);
        if((effect==VolleyFX&&previous<=SalvoHit&&!incoming())||!flash)syncGame();
        else if(previous!=flash)LabInvalidate(X0,Y0,BW,BH);
        if(!flash)silence();
    }
    if(!appFront()||overlay||game.phase>=Report){
        setCrossCursor(0);
        return flash?1:12;
    }
    unsigned now=TickCount();
    if(now-seaClock>=8){
        seaClock=now;
        if(!flash)LabInvalidate(X0,Y0,8*Tile,BH);
        if(launchReady())LabInvalidate(452,225,160,31);
    }
    Point p;GetMouse(&p);
    int over=p.h>=X0&&p.h<X0+BW&&p.v>=Y0&&p.v<Y0+BH;
    int canAct=game.phase==Build?game.placed<2:game.phase==Signal&&game.shots>0;
    setCrossCursor(over&&canAct);
    int x=p.h<X0?-1:(p.h-X0)/Tile,y=p.v<Y0?-1:(p.v-Y0)/Tile;
    if(x!=lastX||y!=lastY){
        lastX=x;lastY=y;
        int was=aiming;
        aim(x,y);
        if(was||aiming)LabInvalidate(X0,Y0,BW,BH);
    }
    return flash?1:3;
}
int main(void){
    static const LabItem menu[]={
        {"New voyage...",'N',NewVoyage},{"Fire cannons",'G',Advance},
        {"Rotate",'R',Rotate},{"Undo",'Z',Undo},{"How to play",'H',Guide},
        {"Quit",'Q',LabQuit},{0}
    };
    if(!LabBegin("Harbor Watch",Width,Height,menu))return 1;
    if(NewGWorld(&chartWorld,32,&chartSrc,NULL,NULL,0))chartWorld=NULL;
    if(!LabButton(Advance,"Fire cannons",456,229,152)||
       !LabButton(Rotate,"Rotate",456,258,74)||
       !LabButton(Undo,"Undo",534,258,74)||
       !LabButton(Guide,"How to play",456,287,100)||
       !LabButton(NewVoyage,"New",560,287,48))return 1;
    if(!LabButton(ToggleSound,soundText(),456,316,152))return 1;
    makeSounds();start(TickCount());syncGame();
    LabRun((LabActions){paintWindow,command,click,key,idle});
    if(crossOn&&isSelfFront()){crossOn=0;if(SetThemeCursor(0u))SetCursor(&qd.arrow);}
    if(chartWorld)DisposeGWorld(chartWorld);
    silence();
    return 0;
}

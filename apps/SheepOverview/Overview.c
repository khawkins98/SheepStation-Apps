/* Private PowerPC switcher. Discovery is opt-in. Unsupported applications
   get only a Process Manager switch, never a speculative Apple Event. */
#include "Overview.h"
#include "Family.h"
#include "Selection.h"
#include <stdio.h>
extern pascal LONGINT GetIconRefFromFile(const FSSpec*,void**,short*);
extern pascal LONGINT ReleaseIconRef(void*);
extern pascal LONGINT PlotIconRef(const Rect*,short,short,UInt32,void*);

enum {Refresh=1,Previous,Next,Switch,Page=6,MaxApps=128,Providers=2,Width=584,Height=351};
enum {Columns=3,Left=16,Top=55,PitchX=186,PitchY=108,CardW=178,CardH=99};
typedef struct {
 ProcessSerialNumber psn;
 OSType signature;
 char name[256];
 void *icon;
} App;
static App apps[MaxApps];
static int count,appCount,selected,clicked=-1;
static unsigned long clickTick;
static char status[160];
static int warning,lastSwitch=-1;

static int valid(App *app){
 ProcessInfoRec pi={0};pi.processInfoLength=sizeof pi;
 return !GetProcessInformation(&app->psn,&pi)&&pi.processSignature==app->signature;
}
/* Query at most one instance per registered signature. Never retry a pick
   or fall through to the application if its document reply is missing. */
static OSErr ask(App *app,uint32_t id,OverviewDoc *docs,int *total){
 AEAddressDesc address={typeNull,NULL};
 AppleEvent request={typeNull,NULL},reply={typeNull,NULL};
 OSErr e=AECreateDesc(typeProcessSerialNumber,&app->psn,sizeof app->psn,&address);
 if(!e)e=AECreateAppleEvent('Ov91',id?'pick':'list',&address,kAutoGenerateReturnID,kAnyTransactionID,&request);
 if(!e&&id)e=AEPutParamPtr(&request,keyDirectObject,typeSInt32,&id,sizeof id);
 if(!e)e=AESend(&request,&reply,kAEWaitReply|kAENeverInteract,kAENormalPriority,120,NULL,NULL);
 DescType type;Size n;
 if(!e){
  int32_t err=0;
  e=AEGetParamPtr(&reply,'errn',typeWildCard,&type,(Ptr)&err,sizeof err,&n);
  if(e==errAEDescNotFound)e=noErr;
  else if(!e){
   if(type!=typeSInt32||n!=sizeof err||err<-32768||err>32767)e=errAEWrongDataType;
   else e=(OSErr)err;
  }
 }
 if(!e&&id){
  uint32_t ack;
  e=AEGetParamPtr(&reply,keyDirectObject,typeWildCard,&type,(Ptr)&ack,sizeof ack,&n);
  if(!e&&(type!=typeSInt32||n!=sizeof ack||ack!=id))e=errAEWrongDataType;
 }else if(!e){
  unsigned char packet[OverviewBytes];
  e=AEGetParamPtr(&reply,keyDirectObject,typeWildCard,&type,(Ptr)packet,sizeof packet,&n);
  if(!e&&(type!='OvL1'||n<=0||(*total=overviewRead(docs,packet,n))<0))e=errAEWrongDataType;
 }
 AEDisposeDesc(&reply);AEDisposeDesc(&request);AEDisposeDesc(&address);
 return e;
}
#include "Switch.h"
static Tile tiles[MaxApps+Providers*OverviewMax];
static int canSwitch(void){
 return selected>=0&&selected<count&&!tiles[selected].blocked;
}
static void releaseIcons(void){
 for(int i=0;i<appCount;i++)if(apps[i].icon)ReleaseIconRef(apps[i].icon);
}
static void controls(void){
 LabEnable(Switch,canSwitch());LabEnable(Previous,selected>=Page);
 LabEnable(Next,(selected/Page+1)*Page<count);LabRefresh();
}
static void refresh(int initial){
 /* Preserve identity across refresh. A retired grant must not silently
    redirect the next Return to whichever card inherited the old slot. */
 int hadSelection=selected>=0&&selected<count;
 ProcessSerialNumber prior={0,kNoProcess};uint32_t token=0;
 if(hadSelection){prior=tiles[selected].app->psn;token=tiles[selected].doc.id;}
 releaseIcons();count=appCount=warning=0;selected=clicked=lastSwitch=-1;
 ProcessSerialNumber psn={0,kNoProcess},me;
 int partial=1;App *providers[Providers]={0};
 static const OSType signatures[Providers]={'Pd91','ShE1'};
 if(!GetCurrentProcess(&me))for(int i=0;i<MaxApps;i++){
  OSErr e=GetNextProcess(&psn);
  if(e){partial=e!=procNotFound;break;}
  ProcessInfoRec pi={0};FSSpec file;Str255 name={0};Boolean ours;
  pi.processName=name;pi.processInfoLength=sizeof pi;pi.processAppSpec=&file;
  if(GetProcessInformation(&psn,&pi)||SameProcess(&psn,&me,&ours)){warning=1;continue;}
  if(ours||(pi.processMode&modeOnlyBackground)||
     (pi.processType!='APPL'&&pi.processSignature!='MACS'))continue;
  App *app=&apps[appCount++];app->psn=psn;app->signature=pi.processSignature;
  memcpy(app->name,name+1,name[0]);app->name[name[0]]=0;
  short labelIndex=0;
  if(GetIconRefFromFile(&file,&app->icon,&labelIndex))app->icon=NULL;
  tiles[count++]=(Tile){app,{0,""},0};
  for(int j=0;j<Providers;j++)
   if(app->signature==signatures[j]&&!providers[j])providers[j]=app;
 }
 warning|=partial;
 strcpy(status,warning?"Some applications were skipped. Refresh to try again.":
  count?"Choose with 1 to 6 or the arrow keys. Press Return to switch, or double-click a card.":"No other applications found.");
 for(int j=0;j<Providers;j++)if(providers[j]){
  App *provider=providers[j];
  OverviewDoc docs[OverviewMax];int total=0;
  OSErr e=ask(provider,0,docs,&total);
  if(e){
   if(e!=errAEEventNotHandled){
    warning=1;snprintf(status,sizeof status,"%.31s documents unavailable (%d). You can switch to the app.",provider->name,e);
   }
  }else for(int i=0;i<total;i++)tiles[count++]=(Tile){provider,docs[i],0};
 }
 if(hadSelection){
  for(int i=0;i<count;i++){
   ProcessSerialNumber p=tiles[i].app->psn;
   if(p.highLongOfPSN==prior.highLongOfPSN&&p.lowLongOfPSN==prior.lowLongOfPSN&&
      token==tiles[i].doc.id){selected=i;break;}
  }
  if(selected<0&&!warning)strcpy(status,"The previous card is gone. Select another card.");
 }else if(initial&&count)selected=0;
 controls();
}
static void activate(void){
 if(!canSwitch())return;
 clicked=-1;warning=1;lastSwitch=selected;
 OSErr e=switchCard(&tiles[selected]);
 if(e==-1728)strcpy(status,"That document is no longer available. Refresh to update the list.");
 else if(e==procNotFound)strcpy(status,"That application has quit. Refresh to update the list.");
 else if(e)snprintf(status,sizeof status,"Switch unconfirmed (%d). Refresh before trying again.",e);
 else{warning=0;strcpy(status,"Switch requested. Refresh to check for changes.");}
 controls();
}
static char *targetName(Tile *t){
 return t->doc.id?t->doc.title:t->app->name;
}
static void card(int slot,int x,int y){
 Tile *t=&tiles[slot];int active=slot==selected;
 unsigned long fg=active?labSelection(1):ink;
 /* Keep the heavier outline even for a highlight close to paper white. */
 int edge=active?3:1;
 boxFill(x,y,CardW,CardH,active?FamilyNight:shade);
 boxFill(x+edge,y+edge,CardW-2*edge,CardH-2*edge,active?labSelection(0):paper);
 char key[2]={'1'+slot%Page,0};font(12,bold,fg);label(x+10,y+20,key);
 font(10,0,fg);label(x+27,y+19,t->doc.id?"Document":"Application");
 if(t->blocked){font(10,bold,fg);clipped(x+103,y+19,CardW-110,"Unavailable");}
 Rect r={y+26,x+73,y+58,x+105};
 if(t->doc.id){
  boxFill(x+77,y+26,24,32,FamilyNight);
  boxFill(x+78,y+27,22,30,paper);
  for(int j=0;j<4;j++)boxFill(x+81,y+33+j*5,j==3?11:16,1,FamilySky);
 }else if(!t->app->icon||PlotIconRef(&r,0,0,0,t->app->icon)){
  bevel(x+70,y+28,38,28,platinum,0);
  boxFill(x+73,y+31,32,5,FamilySky);boxFill(x+73,y+37,32,16,paper);
 }
 font(12,bold,fg);clipped(x+10,y+74,CardW-20,targetName(t));
 if(t->doc.id){font(10,0,fg);clipped(x+10,y+89,CardW-20,t->app->name);}
}
static void draw(void){
 char b[220];
 boxFill(0,0,Width,Height,LabSurface());
 snprintf(b,sizeof b,"%d application%s    %d document%s",appCount,appCount==1?"":"s",
  count-appCount,count-appCount==1?"":"s");
 /* This lab target has no icon family 128. PlotIconID can resolve an
    unrelated system resource, so draw the two windows locally. */
 for(int i=0;i<2;i++){
  int x=11+i*9,y=7+i*10;
  boxFill(x,y,24,19,FamilyNight);boxFill(x+1,y+1,22,17,paper);
  boxFill(x+1,y+1,22,5,i?FamilySky:FamilySage);
  boxFill(x+3,y+8,15,2,platinum);boxFill(x+3,y+12,11,2,platinum);
 }
 font(14,bold,LabText());label(52,20,"SheepOverview");
 font(10,0,LabText());label(52,35,b);familyRule(0,44,Width);
 snprintf(b,sizeof b,"Page %d of %d",count?selected/Page+1:0,(count+Page-1)/Page);
 font(10,0,LabText());clipped(334,26,90,b);
 for(int i=0;i<Page;i++){
  int row=selected/Page*Page+i;
  if(row<count)card(row,Left+(i%Columns)*PitchX,Top+(i/Columns)*PitchY);
 }
 familyRule(0,271,Width);
 if(selected>=0){
  Tile *t=&tiles[selected];
  snprintf(b,sizeof b,"Selected %d",selected%Page+1);
  font(10,bold,LabText());label(16,292,b);
  font(12,bold,LabText());clipped(90,292,380,targetName(t));
  font(10,0,LabText());
  if(t->blocked)label(90,309,"Unavailable. Refresh before trying again.");
  else if(t->doc.id){label(90,309,"Document in");clipped(161,309,309,t->app->name);}
  else label(90,309,"Application");
 }else{
  font(12,bold,LabText());label(16,300,count?"Select a card to switch.":"No applications to switch to.");
 }
 /* An earlier failure may belong to another card or even another page. */
 if(lastSwitch>=0)snprintf(b,sizeof b,"Page %d, card %d: %s",lastSwitch/Page+1,lastSwitch%Page+1,status);
 else strcpy(b,status);
 familyRule(0,Height-31,Width);
 bevel(13,Height-20,10,10,warning?FamilyRust:FamilySage,1);
 font(10,0,LabText());clipped(30,Height-11,Width-42,b);
}
static void moveTo(int row){
 clicked=-1;
 if(row>=0&&row<count){selected=row;controls();}
}
static void command(int id){
 if(id==Refresh)refresh(0);
 if(id==Switch)activate();
 if(id==Previous)moveTo((selected/Page-1)*Page);
 if(id==Next)moveTo((selected/Page+1)*Page);
}
static void key(int c){
 if(c==13||c==3)activate();
 if(c>='1'&&c<='6')moveTo(selected/Page*Page+c-'1');
 if(c==28||c==29)moveTo(selected+(c==28?-1:1));
 if(c==30||c==31)moveTo(selected+(c==30?-Columns:Columns));
}
static void click(Point p){
 int x=p.h-Left,y=p.v-Top;
 if(x<0||y<0||x>=Columns*PitchX||y>=Page/Columns*PitchY||x%PitchX>=CardW||y%PitchY>=CardH)return;
 int i=selected/Page*Page+y/PitchY*Columns+x/PitchX;
 if(i>=count)return;
 if(clicked==i&&TickCount()-clickTick<=(unsigned long)GetDblTime())activate();
 else{moveTo(i);clicked=i;clickTick=TickCount();}
}
int main(void){
 static const LabItem menu[]={{"Refresh",'R',Refresh},{"Previous page",'[',Previous},
  {"Next page",']',Next},{"Switch",'S',Switch},{"Quit",'Q',LabQuit},{NULL,0,0}};
 if(!LabBegin("SheepOverview",Width,Height,menu)||
    !LabButton(Refresh,"Refresh",233,11,88)||!LabButton(Previous,"Previous",425,11,82)||
    !LabButton(Next,"Next",510,11,60)||!LabButton(Switch,"Switch",484,284,86))return 1;
 refresh(1);LabRun((LabActions){draw,command,click,key,NULL});releaseIcons();return 0;
}

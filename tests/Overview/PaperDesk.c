/* Cooperative fixture with two disposable documents and stable IDs. */
#include "Platinum.h"
#define OVERVIEW_PROVIDER
#include "Overview.h"
static OverviewDoc docs[]={{101,"Workshop Notes"},{205,"Friday Checklist"}};
static WindowPtr windows[2];
static int done;

static pascal OSErr receive(const AppleEvent *event,AppleEvent *reply,long verb){
 if(verb==kAEOpenApplication)return noErr;
 if(verb==kAEQuitApplication){done=1;return noErr;}
 uint32_t id=0;
 OSErr e=overviewRequest(event,verb,&id);
 if(e)return e;
 if(verb=='list'){
  OverviewDoc items[2];int count=0;
  for(int i=0;i<2;i++)if(windows[i])items[count++]=docs[i];
  return overviewOffer(reply,items,count);
 }
 for(int i=0;i<2;i++)if(windows[i]&&docs[i].id==id){
  SelectWindow(windows[i]);
  if(FrontWindow()!=windows[i])return errAEEventNotHandled;
  return AEPutParamPtr(reply,keyDirectObject,typeSInt32,&id,sizeof id);
 }
 return -1728; /* errAENoSuchObject, e.g. closed after discovery. */
}
static void draw(int i){
 WindowPtr w=windows[i];SetPort(w);BeginUpdate(w);
 boxFill(0,0,354,160,paper);
 boxFill(0,0,354,34,i?0x476988:0x457568);
 font(14,bold,paper);label(14,22,docs[i].title);
 font(12,0,ink);
 label(14,61,i?"Check the projector and print the agenda.":"Two documents for the design workshop.");
 label(14,84,i?"Send the minutes before lunch.":"Use SheepOverview to switch between them.");
 boxFill(14,108,326,1,shade);font(10,0,muted);
 label(14,130,"C closes this practice page. Q quits PaperDesk.");
 EndUpdate(w);
}
int main(void){
 InitGraf(&qd.thePort);InitFonts();InitWindows();InitMenus();TEInit();InitDialogs(NULL);InitCursor();
 static const OverviewEvent events[]={{'Ov91','list'},{'Ov91','pick'},
  {kCoreEventClass,kAEOpenApplication},{kCoreEventClass,kAEQuitApplication}};
 if(!overviewBegin(events,4,receive))return 1;
 for(int i=1;i>=0;i--){
  Rect r={92+i*105,48+i*149,252+i*105,402+i*149};
  Str255 s;s[0]=strlen(docs[i].title);memcpy(s+1,docs[i].title,s[0]);
  windows[i]=NewCWindow(NULL,&r,s,true,noGrowDocProc,(WindowPtr)-1L,true,0);
  if(!windows[i]){overviewEnd();return 1;}
 }
 while(!done){
  EventRecord ev;
  if(!WaitNextEvent(everyEvent,&ev,15,NULL))continue;
  if(ev.what==kHighLevelEvent){AEProcessAppleEvent(&ev);continue;}
  WindowPtr hit=NULL;short part=0;int key=ev.what==keyDown?ev.message&255:0;
  if(key=='q'||key==27)break;
  if(ev.what==mouseDown)part=FindWindow(ev.where,&hit);
  for(int i=0;i<2;i++){
   WindowPtr w=windows[i];if(!w)continue;
   if(ev.what==updateEvt&&(WindowPtr)ev.message==w)draw(i);
   if(hit==w&&part==inContent)SelectWindow(w);
   if(hit==w&&part==inDrag)DragWindow(w,ev.where,&qd.screenBits.bounds);
   if(((key=='c'||(key=='w'&&(ev.modifiers&cmdKey)))&&w==FrontWindow())||
      (hit==w&&part==inGoAway&&TrackGoAway(w,ev.where))){
    DisposeWindow(w);windows[i]=NULL;done=!windows[0]&&!windows[1];break;
   }
  }
 }
 overviewEnd();
 for(int i=0;i<2;i++)if(windows[i])DisposeWindow(windows[i]);
 return 0;
}

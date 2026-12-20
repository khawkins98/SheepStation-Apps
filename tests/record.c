#include <assert.h>
#include <stdio.h>
#define LAB_PALETTE
typedef struct {short top,left,bottom,right;} Rect;
#include "Record.h"

WindowPtr LabWindow(void){return &qd;}
int LabDocumentFront(void){return FrontWindow()==LabWindow()||FrontWindow()==&paletteWindow;}
OSErr GetFrontProcess(ProcessSerialNumber *front){(void)front;return noErr;}
/* Use the real Monitor handler. Supplying fixed process data keeps the
   reply deterministic and makes a query that resamples observable. */
static int count=3,paused,bySize,skipped,capped;
static OSErr error;
static unsigned long samples=7;
static char notice[140];
void LabRefresh(void){}
static void arrange(void){}
static void sample(void){samples++;}
#include "../apps/SheepMonitor/Events.h"

static void checkStatus(void){
 AppleEvent request={0},reply={0};
 monitorCommand('paus');
 captured.writes=0;
 assert(!monitorEvent(&request,&reply,'stat'));
 assert(repliedOnce(&reply,"Paused / name / sample 7 / 3 processes / 0 skipped / complete / error 0"));
 assert(!repliedOnce(&reply,"Paused / name / sample 8 / 3 processes / 0 skipped / complete / error 0"));
 assert(samples==7&&paused&&!bySize);
}

static int direct,sends,applied;
static OSErr fallback(OSType verb,FSSpec *folder){
 direct++;
 assert(recordCommand(verb,folder,fallback)==errAEEventNotHandled);
 return noErr;
}
static OSErr receive(const AppleEvent *event,AppleEvent *reply,long id){
 (void)event;(void)reply;(void)id;return noErr;
}
static int sendToSelf(void){
 sends++;
 assert(recordCommand(1,NULL,fallback)==errAEEventNotHandled);
 if(!replyCode)applied++;
 return sendError;
}
int main(void){
 AppleEvent reply={0};
 static const OSType ids[]={1,2,3};
 assert(recordBegin(4,NULL,3,receive)==paramErr);
 assert(recordBegin(4,ids,3,NULL)==paramErr);
 failAt=2;
 assert(recordBegin(4,ids,3,receive)==memFullErr);
 assert(installed==0&&disposed==1);
 char notice[]="Drop a readable folder.";
 assert(recordNotice(notice)==notice);
 notice[0]=0; /* SheepDisk clears transient notices on scan completion. */
 assert(strstr(recordNotice(notice),"Recording disabled"));
 assert(!recordCommand(1,NULL,fallback)&&direct==1&&!sends);
 assert(!recordBegin(4,ids,3,receive)&&installed==3);
 assert(!*recordNotice(notice));
 assert(recordBegin(4,ids,3,receive)==paramErr);
 FSSpec folder={0};
 folder.name[0]=64;
 assert(recordCommand(1,&folder,fallback)==paramErr&&sends==0);
 folder.name[0]=63;
 assert(recordCommand(1,&folder,fallback)==memFullErr&&sends==0);
 /* The handler can perform the operation before the send times out.
    A local fallback would apply it twice. */
 sendError=-1712;
 assert(recordCommand(1,NULL,fallback)==sendError&&applied==1&&sends==1&&direct==1);
 sendError=noErr;
 assert(!recordCommand(2,NULL,fallback)&&applied==2&&sends==2&&direct==1);
 replyError=noErr;replyCode=errAEEventNotHandled;
 assert(recordCommand(1,NULL,fallback)==errAEEventNotHandled&&applied==2);
 replyCode=65536;
 assert(recordCommand(1,NULL,fallback)==paramErr);
 replyCode=-65536;
 assert(recordCommand(1,NULL,fallback)==paramErr);
 replyCode=0;replyType=typeChar;
 assert(recordCommand(1,NULL,fallback)==paramErr);
 replyType=typeSInt32;replySize=2;
 assert(recordCommand(1,NULL,fallback)==paramErr);
 replySize=8;
 assert(recordCommand(1,NULL,fallback)==paramErr);
 replySize=4;replyError=memFullErr;
 assert(recordCommand(1,NULL,fallback)==memFullErr);
 replyError=noErr;
 assert(!recordCommand(1,NULL,fallback)&&sends==10&&direct==1);
 assert(!recordResult(&reply,"ok"));
 ticks=4;recordIdle();assert(!arrow);
 frontmost=1;
 assert(!recordResult(&reply,"ok"));
 recordIdle();assert(!arrow);
 ticks=8;recordIdle();recordIdle();assert(arrow==1);
 /* The inspector shares the document's cursor. A dialog owns its own. */
 frontWindow=&paletteWindow;
 assert(!recordResult(&reply,"ok"));
 ticks+=4;recordIdle();recordIdle();assert(arrow==2);
 frontWindow=&otherWindow;
 assert(!recordResult(&reply,"ok"));
 ticks+=4;recordIdle();assert(arrow==2);
 frontWindow=LabWindow();
 recordIdle();assert(arrow==2);
 recordEnd();recordEnd();
 assert(!installed&&disposed==2);
 /* A failed removal retains the callback instead of freeing live code. */
 assert(!recordBegin(4,ids,1,receive));
 removeError=memFullErr;recordEnd();
 assert(installed==1&&disposed==2&&!recording.handler);
 assert(!recordCommand(1,NULL,fallback)&&direct==2&&sends==10);
 checkStatus();
 puts("Monitor status reply, recording rollback, recursion, no retry and front cursor checks passed");
}

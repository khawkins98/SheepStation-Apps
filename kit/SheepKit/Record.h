#pragma once
#include <Multiverse.h>

#include "LabKit.h"
#include <string.h>
#include <stdint.h>

/* One application suite per process. Keep a prefix count so partial
   installation never leaves a callback pointing to a disposed UPP. */
typedef struct {
 OSType suite;
 const OSType *verbs;
 unsigned installed;
 AEEventHandlerUPP handler;
 int sending;
} LabRecording;
static LabRecording recording;
/* A startup scan can clear transient feedback before the first paint.
   Show setup failure whenever the app has no more specific message. */
static inline char *recordNotice(char *message){
 return recording.handler||*message?message:"Apple Events unavailable. Recording disabled.";
}
static void recordEnd(void){
 int retained=0;
 while(recording.installed){
  OSType verb=recording.verbs[--recording.installed];
  if(AERemoveEventHandler(recording.suite,verb,recording.handler,false))retained=1;
 }
 /* If removal failed, the Apple Event Manager may still own a reference.
    Leave this one descriptor alive until the process exits. */
 if(recording.handler&&!retained)DisposeAEEventHandlerUPP(recording.handler);
 memset(&recording,0,sizeof recording);
}
static OSErr recordBegin(OSType suite,const OSType *verbs,unsigned count,AEEventHandlerProcPtr callback){
 if(recording.handler||!verbs||!count||!callback)return paramErr;
 recording.suite=suite;recording.verbs=verbs;
 recording.handler=NewAEEventHandlerUPP(callback);
 if(!recording.handler)return memFullErr;
 for(unsigned i=0;i<count;i++){
  OSErr e=AEInstallEventHandler(suite,verbs[i],recording.handler,verbs[i],false);
  if(e){recordEnd();return e;}
  recording.installed++;
 }
 return noErr;
}
static inline OSErr recordFile(const AppleEvent *event,FSSpec *file){
 DescType type;Size length;
 OSErr e=AEGetParamPtr((AppleEvent*)event,keyDirectObject,typeFSS,&type,(Ptr)file,sizeof *file,&length);
 if(e)return e;
 return length==sizeof *file&&type==typeFSS&&file->name[0]<=63?noErr:paramErr;
}
/* AppleScript may leave the wait cursor after activate. Restore the arrow
   once, after returning to idle, and only in the receiving front process.
   GetFrontProcess is absent from the pinned Multiversal headers. */
extern pascal OSErr GetFrontProcess(ProcessSerialNumber *);
static unsigned long cursorStart;
static int cursorPending;
static OSErr recordResult(AppleEvent *reply,const char *text){
 if(!recording.sending){cursorStart=TickCount();cursorPending=1;}
 return AEPutParamPtr(reply,keyDirectObject,typeChar,text,strlen(text));
}
static void recordIdle(void){
 if(!cursorPending||TickCount()-cursorStart<3)return;
 cursorPending=0;
 ProcessSerialNumber me={0,kCurrentProcess},front;
 Boolean same=false;
 if(FrontWindow()==LabWindow()&&!GetFrontProcess(&front)&&!SameProcess(&me,&front,&same)&&same)
  SetCursor(&qd.arrow);
}

/* Use the current PSN so Script Editor can observe a semantic UI command.
   The receiver must perform the action directly, never call this helper.
   A failed reply can follow a successful action, so never retry here. */
typedef OSErr (*LabPerform)(OSType,FSSpec *);
static OSErr recordCommand(OSType verb,FSSpec *folder,LabPerform perform){
 if(recording.sending)return errAEEventNotHandled;
 /* A dragged FSSpec comes from another process. Check its Pascal length
    before Alias Manager can read past the fixed-size name field. */
 if(folder&&folder->name[0]>63)return paramErr;
 recording.sending=1;
 /* Only take the direct route if the suite is unavailable before sending.
    The same recursion guard applies to both UI dispatch paths. */
 if(!recording.handler){
  OSErr e=perform(verb,folder);
  recording.sending=0;return e;
 }
 ProcessSerialNumber self={0,kCurrentProcess};
 AEAddressDesc address={typeNull,NULL};
 AppleEvent request={typeNull,NULL},reply={typeNull,NULL};
 OSErr e=AECreateDesc(typeProcessSerialNumber,&self,sizeof self,&address);
 if(!e)e=AECreateAppleEvent(recording.suite,verb,&address,kAutoGenerateReturnID,kAnyTransactionID,&request);
 if(!e&&folder){
  AliasHandle link=NULL;
  e=NewAlias(NULL,folder,&link);
  if(!e){
   HLock((Handle)link);
   e=AEPutParamPtr(&request,keyDirectObject,typeAlias,*link,GetHandleSize((Handle)link));
   DisposeHandle((Handle)link);
  }
 }
 if(!e)e=AESend(&request,&reply,kAEWaitReply|kAENeverInteract,kAENormalPriority,120,NULL,NULL);
 if(!e){
  int32_t code=0;DescType type;Size length;
  /* Read the native descriptor without coercion. An invalid or oversized
     error must not truncate to a successful 16-bit OSErr. */
  OSErr result=AEGetParamPtr(&reply,'errn',typeWildCard,&type,(Ptr)&code,sizeof code,&length);
  if(!result){
   if(type!=typeSInt32||length!=sizeof code||code<INT16_MIN||code>INT16_MAX)e=paramErr;
   else e=(OSErr)code;
  }else if(result!=errAEDescNotFound)e=result;
 }
 AEDisposeDesc(&reply);AEDisposeDesc(&request);AEDisposeDesc(&address);
 recording.sending=0;return e;
}

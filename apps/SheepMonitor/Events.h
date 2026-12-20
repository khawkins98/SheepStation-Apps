#pragma once
#include "Record.h"

/* Timed sampling still calls sample directly. Only explicit Refresh is
   recorded, so replay cannot inherit the original machine's tick timing. */
static const OSType verbs[]={'paus','live','samp','name','part','stat'};
static OSErr monitorAction(OSType verb,FSSpec *unused){
 (void)unused;
 switch(verb){
  case 'paus':case 'live':
#ifdef LIVE_MONITOR
   if(paused&&verb=='live'){
    /* A manual sample while paused must not bridge to live activity. */
    history.valid=0;next=TickCount();
   }
   refreshViews();
#endif
   paused=verb=='paus';
   strcpy(notice,paused?"Paused. Refresh reads one new snapshot.":"Live refresh resumed.");
   LabRefresh();break;
  case 'samp':sample();break;
  case 'name':case 'part':bySize=verb=='part';arrange();break;
  case 'stat':break;
  default:return errAEEventNotHandled;
 }
 return noErr;
}
static pascal OSErr monitorEvent(const AppleEvent *event,AppleEvent *reply,long verb){
 (void)event;
 OSErr e=monitorAction(verb,NULL);if(e)return e;
 char text[164];
 snprintf(text,sizeof text,"%s / %s / sample %lu / %d processes / %d skipped / %s / error %d",
          paused?"Paused":"Live",bySize?"partition":"name",samples,count,skipped,
          capped?"capped":error||skipped?"partial":"complete",error);
 return recordResult(reply,text);
}
static void monitorCommand(OSType verb){
 OSErr e=recordCommand(verb,NULL,monitorAction);
 if(e){snprintf(notice,sizeof notice,"Monitor command failed (%d). Check the displayed sample.",e);LabRefresh();}
}

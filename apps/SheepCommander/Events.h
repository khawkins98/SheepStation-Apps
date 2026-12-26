#pragma once
#include "Record.h"

/* This is intentionally a view-only suite. No verb starts or interrupts
   a transfer. During a transfer status is the only permitted operation. */
static const OSType verbs[]={'left','rght','lfol','rfol','rfsh','stat'};
static OSErr paneAction(OSType verb,FSSpec *file){
 if(verb=='stat')return noErr;
 if(task.active||naming)return errAEEventNotHandled;
 if(verb=='rfsh'){
  refresh();strcpy(message,"Refreshed both folders.");
 }else if(verb=='left'||verb=='rght'){
  side=verb=='rght';message[0]=0;
 }else if(verb=='lfol'||verb=='rfol'){
  if(!file)return paramErr;
  CInfoPBRec pb;
  OSErr e=fileInfo(file,&pb);if(e)return e;
  if(!is_directory(&pb))return dirNFErr;
  side=verb=='rfol';
  panes[side].dir=(Folder){file->vRefNum,pb.dirInfo.ioDrDirID};
  readPane(panes+side);message[0]=0;
 }else return errAEEventNotHandled;
 syncPanes();return noErr;
}
/* A companion launch can take several seconds. Keep both panes and all
   comparison marks until a fresh listing contains the same file. */
static OSErr showResult(int target,FSSpec *folder,const char *pick,long id){
 CInfoPBRec pb;
 OSErr e=fileInfo(folder,&pb);
 if(e)return e;
 if(!is_directory(&pb))return dirNFErr;
 Pane *candidate=calloc(1,sizeof *candidate);
 if(!candidate)return memFullErr;
 candidate->dir=(Folder){folder->vRefNum,pb.dirInfo.ioDrDirID};
 listPane(candidate);
 Entry *item=scoutResult(candidate->rows,candidate->count,pick,id);
 if(!item||!unchanged(item,named(candidate->dir,pick))){
  free(candidate);return fnfErr;
 }
 candidate->sel=item-candidate->rows;
 single(&candidate->group,candidate->sel);
 candidate->top=candidate->sel>=Page?candidate->sel-Page+1:0;
 side=target;panes[side]=*candidate;free(candidate);
 invalidatePeer(panes+side);message[0]=0;syncPanes();return noErr;
}
static pascal OSErr paneEvent(const AppleEvent *event,AppleEvent *reply,long verb){
 FSSpec file,*arg=NULL;char pick[64]={0};long id=0;
 if(verb=='lfol'||verb=='rfol'){
  if(task.active||naming)return errAEEventNotHandled;
  OSErr e=recordFile(event,&file);if(e)return e;
  arg=&file;
  DescType type;Size length;
  e=AEGetParamPtr((AppleEvent *)event,'pick',typeWildCard,&type,(Ptr)pick,63,&length);
  if(e!=errAEDescNotFound){
   if(e)return e;
   if(type!=typeChar||length<1||length>63||memchr(pick,0,length)||memchr(pick,':',length))return paramErr;
   e=AEGetParamPtr((AppleEvent *)event,'cnid',typeWildCard,&type,(Ptr)&id,sizeof id,&length);
   if(e||type!=typeSInt32||length!=sizeof id||!id)return paramErr;
  }else pick[0]=0;
 }
 OSErr e=*pick?showResult(verb=='rfol',arg,pick,id):paneAction(verb,arg);
 if(e)return e;
 char text[264];
 snprintf(text,sizeof text,"%s / %s / left %.63s (%d%s) / right %.63s (%d%s)",
          task.active?(copying?"Copying":"Verifying"):"Idle",side?"right":"left",
          panes[0].title,panes[0].count,panes[0].err?" partial":"",
          panes[1].title,panes[1].count,panes[1].err?" partial":"");
 return recordResult(reply,text);
}
static void paneCommand(OSType verb,FSSpec *folder){
 OSErr e=recordCommand(verb,folder,paneAction);
 if(e){snprintf(message,sizeof message,"Pane command failed (%d). Check the displayed folders.",e);LabRefresh();}
}

#pragma once
#include "Export.h"
#include "Forks.h"
#include "Owned.h"
#include "Handoff.h"

static OSErr saveRange(FSSpec *file,int *retained,long *catalogID){
 LabOptions options={0};LabReply reply={0};GrafPtr port;
 OSErr e=NavGetDefaultDialogOptions(&options.api);
 if(e)return e;
 /* Only one export format. Avoid a kind-string lookup for the type menu
    on systems without a registered WAV translator (Navigation.h). */
 options.api.dialogOptionFlags|=1UL; /* kNavNoTypePopup */
 LabPString(options.api.windowTitle,"Save a new WAV for CueSheet");
 LabPString(options.api.savedFileName,"Selection.wav");
 GetPort(&port);
 e=NavPutFile(NULL,&reply.api,&options.api,NULL,'WAVE','TVOD',NULL);
 SetPort(port);
 if(e)return e;
 if(!reply.api.validRecord)e=userCanceledErr;
 else if(reply.api.replacing)e=dupFNErr;
 else e=LabSelection(&reply,file);
 if(!e)e=FSpCreate(file,'TVOD','WAVE',smSystemScript);
 if(!e){
  short ref=0;
  static unsigned char block[8192];
  OwnedFile owner={0};
  e=rememberFile(&owner,file);
  if(!e)e=FSpOpenDF(file,fsWrPerm,&ref);
  waveHeader(block,last-first,rate,channels);
  if(!e)e=writeExact(ref,block,44);
  for(unsigned i=first;i<last&&!e;){
   unsigned n=last-i>2048?2048:last-i;
   waveBlock(block,samples+2*i,n,channels);
   e=writeExact(ref,block,n*channels*2);
   i+=n;
  }
  e=closeRef(&ref,e);
  if(e){
   /* Leave an unidentifiable or replaced file alone. */
   if(deleteOwned(&owner,file))*retained=1;
  }else{
   e=checkFileOwner(&owner,file);
   if(!e)e=NavCompleteSave(&reply.api,0);
   if(!e)e=checkFileOwner(&owner,file);
   if(e)*retained=1;
   else *catalogID=owner.id;
  }
 }
 NavDisposeReply(&reply.api);
 return e;
}
static void sendClip(void){
 if(selectedTrack!=current||!frames||last<=first)return;
 pauseClip();
 FSSpec file={0};
 int retained=0;
 long catalogID=0;
 OSErr e=saveRange(&file,&retained,&catalogID);
 if(retained)strcpy(status,"Check the file before retrying. No cue sent.");
 else if(e==userCanceledErr)strcpy(status,"Canceled. Selection kept.");
 else if(e==dupFNErr)strcpy(status,"Name in use. Save with a new name.");
 else if(e)snprintf(status,sizeof status,"Save error %d. Check the folder before retrying.",e);
 else{
  e=sendSiblingItem("CueSheet",'CuSh','clip',&file,NULL,catalogID);
  if(e)strcpy(status,"WAV saved. Check file and cue list before adding.");
  else strcpy(status,"Cue added. Save a copy of the show in CueSheet.");
 }
 redraw();
}

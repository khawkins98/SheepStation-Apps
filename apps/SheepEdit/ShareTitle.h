#pragma once
#define OVERVIEW_PROVIDER
#include "Overview.h"

static OverviewGrant grant;
static int inDialog;

static void stopSharing(void){
 if(grant.active){
  overviewRevoke(&grant);
  LabRenameCommand(Share,"Share Title Locally");
 }
}
static void toggleSharing(void){
 if(grant.active){
  stopSharing();note("Sharing stopped. Refresh SheepOverview to remove the old card.");
 }else if(!overviewHandler){
  note("Title sharing unavailable. Use application switching instead.");
 }else if(overviewGrant(&grant)){
  LabRenameCommand(Share,"Stop Sharing Title");
  note("Local apps can read this title until you stop sharing or replace the document.");
 }else note("Restart SheepEdit to share again.");
}
static pascal OSErr shareEvent(const AppleEvent *event,AppleEvent *reply,long verb){
 uint32_t id=0;
 OSErr e=overviewRequest(event,verb,&id);
 if(e)return e;
 if(verb=='list'){
  if(!grant.active||inDialog)return overviewOffer(reply,NULL,0);
  OverviewDoc item={grant.active,""};
  const char *end=memchr(title,0,sizeof item.title);
  if(!end)return paramErr;
  memcpy(item.title,title,end-title+1);
  return overviewOffer(reply,&item,1);
 }
 if(id!=grant.active)return -1728;
 /* SheepEdit owns exactly one document. A background FrontWindow check
    can reject it. Confirm the live model and let SetFrontProcess activate
    it without selecting a window over Navigation Services or moving focus. */
 if(inDialog||!doc||!LabWindow())return errAEEventNotHandled;
 return AEPutParamPtr(reply,keyDirectObject,typeSInt32,&id,sizeof id);
}
static void startProvider(void){
 static const OverviewEvent events[]={{'Ov91','list'},{'Ov91','pick'}};
 if(!overviewBegin(events,2,shareEvent))note("Local title sharing unavailable.");
}

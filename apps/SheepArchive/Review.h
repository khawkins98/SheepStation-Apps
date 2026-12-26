#pragma once
#include "PackageReview.h"
#include "AppHeader.h"
enum {ReviewPackage=50};
static FSSpec download;
static char downloadHash[65];
static void action(int id);
static void clearTarget(void);
static void controls(void);

static int canReview(void){
 if(folderBusy()||job.active||!count||!previewed||!hex[0]||job.mode!=CheckOne)return 0;
 size_t n=strlen(rows[sel].name);
 return n>=5&&!strcmp(rows[sel].name+n-4,".shp")&&appHeader(job.head);
}
static void reviewPackage(void){
 if(!canReview())return;
 OSErr e=sendSiblingPick("SheepPkg",'ShP1','pkgA',&job.source,hex);
 if(e)snprintf(message,sizeof message,"Cannot open (%d). Check SheepPkg and verify the app package again.",e);
 else strcpy(message,"Review in SheepPkg. Choose Verify before installing.");
 controls();
}
static pascal OSErr inspectDownload(const AppleEvent *event,AppleEvent *reply,long ref){
 (void)reply;(void)ref;
 if(job.active||folderBusy())return errAEEventNotHandled;
 FSSpec f;char expected[65];
 OSErr e=reviewRequest(event,&f,expected);
 if(e)return e;
 input=(Folder){f.vRefNum,f.parID};
 forgetResult();clearTarget();
 if(!scan(f.name)){
  strcpy(message,"Package missing from this list. Check the folder in SheepFetch.");
  controls();return fnfErr;
 }
 download=f;strcpy(downloadHash,expected);
 action(Verify);
 return job.active?noErr:BadParcel;
}
/* Keep the download comparison on retries, even after a canceled Verify. */
static void bindDownload(FSSpec *src){
 if(downloadHash[0]&&src->vRefNum==download.vRefNum&&src->parID==download.parID&&
    !memcmp(src->name,download.name,1+src->name[0]))job.expectedFile=downloadHash;
}

#pragma once
#include "PackageReview.h"

/* Enter an isolated one-row view. No remembered installation target or
   earlier Verify result can enable Install for an incoming file. */
static pascal OSErr openReview(const AppleEvent *event,AppleEvent *reply,long ref){
 (void)reply;(void)ref;
 if(job.active)return errAEEventNotHandled;
 Package p={0};char expected[65];short stream=0;
 OSErr e=reviewRequest(event,&p.file,expected);
 if(e)return e;
 e=FSpOpenDF(&p.file,fsRdPerm,&stream);
 if(!e)e=readExact(stream,p.head,sizeof p.head);
 e=closeRef(&stream,e);
 if(e)return e;
 if(!appHeader(p.head))return BadParcel;
#ifdef SHEEP_CENTER
 if(!manualReviewPage())return errAEEventNotHandled;
#endif
 memcpy(p.leaf,p.file.name+1,p.file.name[0]);
 appName(p.name,p.head);p.version=read32(p.head+68);
 library=(Folder){p.file.vRefNum,p.file.parID};
 destination=(Folder){0};
 dirName(library,libraryName);strcpy(targetName,"Choose a target");
 items[0]=p;count=1;partial=0;
 selectPackage(&choice,0);strcpy(reviewHash,expected);
 strcpy(message,"Choose Verify to compare this package with the supplied digest. Nothing installed.");
 update();return noErr;
}

/* Never follow a stale target through a remount or rename. Keep the
   staging directory for inspection if the destination no longer matches. */
static int reviewTargetOK(void){
 if((!staged||!checkStage(stage,destination,&pending))&&
    (!reviewHash[0]||(destination.vol==reviewTarget.folder.vol&&
    destination.id==reviewTarget.folder.id&&!checkDestination(&reviewTarget))))return 1;
 if(job.active)parcelEnd(&job,userCanceledErr);
 strcpy(message,staged?"Target changed. Check the Staging folder and choose Target again.":
                        "Target changed. Choose a writable Target again.");
 staged=written=extracted=0;
 destination=(Folder){0};strcpy(targetName,"Choose a target");
 update();return 0;
}

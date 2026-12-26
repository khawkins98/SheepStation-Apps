#pragma once
#include "Handoff.h"
#include "Parcel.h"

/* The sender supplies a comparison value, never authority to install.
   pkgF covers the entire download, pkgA covers the checked parcel payload. */
static OSErr reviewRequest(const AppleEvent *event,FSSpec *file,char digest[65]){
 OSErr e=siblingFile(event,file);
 if(e)return e;
 int n=file->name[0];
 if(!validLeaf(file->name)||n<5||memcmp(file->name+n-3,".shp",4))return paramErr;
 DescType type;Size length;
 e=AEGetParamPtr((AppleEvent*)event,'pick',typeChar,&type,(Ptr)digest,64,&length);
 if(e)return e;
 if(type!=typeChar||length!=64)return paramErr;
 digest[64]=0;
 return strspn(digest,"0123456789abcdef")==64?noErr:paramErr;
}

static AEEventHandlerUPP reviewHandler;
static void listenReview(OSType creator,OSType verb,AEEventHandlerProcPtr callback){
 reviewHandler=NewAEEventHandlerUPP(callback);
 if(reviewHandler&&AEInstallEventHandler(creator,verb,reviewHandler,0,false)){
  DisposeAEEventHandlerUPP(reviewHandler);
  reviewHandler=NULL;
 }
}
static void closeReview(OSType creator,OSType verb){
 if(reviewHandler){
  AERemoveEventHandler(creator,verb,reviewHandler,false);
  DisposeAEEventHandlerUPP(reviewHandler);
 }
}

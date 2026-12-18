#pragma once
#include "FileDrop.h"
static OSErr acceptFile(FSSpec *f){
 FInfo info;
 if(inDialog)return errAEEventNotHandled;
 if(channel){msg("Stop playback before opening files.");return userCanceledErr;}
 if(FSpGetFInfo(f,&info))return fnfErr;
 if(info.fdType=='CuLs')return openScore(f,0);
 return appendClip(f,0);
}
static pascal OSErr openFromFinder(const AppleEvent *event,AppleEvent *reply,long id){
 (void)reply;(void)id;
 AEDescList files={typeNull,NULL};AEKeyword key;DescType type;LONGINT size,n;FSSpec f;
 OSErr e=AEGetParamDesc((AppleEvent *)event,keyDirectObject,typeAEList,&files);
 if(!e)e=AECountItems(&files,&n);
 if(!e&&n!=1)e=paramErr;
 if(!e)e=AEGetNthPtr(&files,1,typeFSS,&key,&type,&f,sizeof f,&size);
 if(!e&&(type!=typeFSS||size!=sizeof f))e=paramErr;
 if(files.dataHandle)AEDisposeDesc(&files);
 return e?e:acceptFile(&f);
}
static int playingCue(void){return inDialog||channel!=NULL;}
static void enableCueDrops(void){
 dropBlocked=playingCue;
 enableDrops(acceptFile,msg);
 AEEventHandlerUPP opener=NewAEEventHandlerUPP(openFromFinder);
 if(opener)AEInstallEventHandler(kCoreEventClass,kAEOpenDocuments,opener,0,false);
}

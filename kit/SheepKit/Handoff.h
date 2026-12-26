#pragma once
#include "LabKit.h"
#include <stdio.h>
#include <string.h>

/* Resolve a fixed companion relative to our own application. Never look
   for an executable in the folder selected by the user. */
static inline OSErr siblingProcess(const char *name,OSType creator,ProcessSerialNumber *psn){
 ProcessSerialNumber me={0,kCurrentProcess};
 FSSpec self,app;ProcessInfoRec pi={0};
 pi.processInfoLength=sizeof pi;pi.processAppSpec=&self;
 OSErr e=GetProcessInformation(&me,&pi);
 if(e)return e;
 Str255 path;
 if(strlen(name)>31||strchr(name,58))return paramErr;
#ifdef SHEEP_MANAGED
 if(!strcmp(name,"SheepPkg"))strcpy((char*)path+1,":::SheepPkg");
 else snprintf((char*)path+1,255,"::%s:%s",name,name);
 path[0]=strlen((char*)path+1);
#else
 strcpy((char*)path+1,!strcmp(name,"CueSheet")?":Player:CueSheet":name);
 path[0]=strlen((char*)path+1);
#endif
 e=FSMakeFSSpec(self.vRefNum,self.parID,path,&app);
 if(e)return e;
 FInfo info;e=FSpGetFInfo(&app,&info);
 if(e||info.fdType!='APPL'||info.fdCreator!=creator)return paramErr;
 while(GetNextProcess(psn)==noErr){
  ProcessInfoRec p={0};FSSpec actual;
  p.processInfoLength=sizeof p;p.processAppSpec=&actual;
  if(!GetProcessInformation(psn,&p)&&p.processSignature==creator&&
     actual.vRefNum==app.vRefNum&&actual.parID==app.parID&&
     actual.name[0]==app.name[0]&&!memcmp(actual.name,app.name,app.name[0]+1))return noErr;
 }
 LaunchParamBlockRec block={0};
 block.launchBlockID=extendedBlock;block.launchEPBLength=extendedBlockLen;
 block.launchControlFlags=launchContinue;block.launchAppSpec=&app;
 e=LaunchApplication(&block);
 if(!e)*psn=block.launchProcessSN;
 return e;
}

static inline OSErr siblingFile(const AppleEvent *event,FSSpec *file){
 DescType type;Size length;
 OSErr e=AEGetParamPtr((AppleEvent*)event,keyDirectObject,typeFSS,&type,(Ptr)file,sizeof *file,&length);
 if(e)return e;
 return type==typeFSS&&length==sizeof *file&&file->name[0]<=63?noErr:paramErr;
}

static inline OSErr sendSiblingItem(const char *name,OSType creator,OSType verb,
                                    const FSSpec *file,const char *pick,long catalogID){
 ProcessSerialNumber psn={0,kNoProcess};
 AEAddressDesc address={typeNull,NULL};
 AppleEvent event={typeNull,NULL},reply={typeNull,NULL};
 OSErr e=siblingProcess(name,creator,&psn);
 if(!e)e=AECreateDesc(typeProcessSerialNumber,&psn,sizeof psn,&address);
 if(!e)e=AECreateAppleEvent(creator,verb,&address,kAutoGenerateReturnID,kAnyTransactionID,&event);
 if(!e)e=AEPutParamPtr(&event,keyDirectObject,typeFSS,(Ptr)file,sizeof *file);
 if(!e&&pick)e=AEPutParamPtr(&event,'pick',typeChar,(Ptr)pick,strlen(pick));
 if(!e&&catalogID)e=AEPutParamPtr(&event,'cnid',typeSInt32,(Ptr)&catalogID,sizeof catalogID);
 if(!e)e=AESend(&event,&reply,kAEWaitReply|kAENeverInteract,kAENormalPriority,600,NULL,NULL);
 if(!e){
  long err=0;DescType type;Size n;
  OSErr status=AEGetParamPtr(&reply,'errn',typeSInt32,&type,(Ptr)&err,sizeof err,&n);
  if(!status)e=err;
  else if(status!=errAEDescNotFound)e=status;
 }
 /* A successful reply commits the action. A focus failure must not invite a second insert. */
 if(!e)(void)SetFrontProcess(&psn);
 AEDisposeDesc(&reply);AEDisposeDesc(&event);AEDisposeDesc(&address);
 return e;
}
static inline OSErr sendSiblingPick(const char *name,OSType creator,OSType verb,
                                    const FSSpec *file,const char *pick){
 return sendSiblingItem(name,creator,verb,file,pick,0);
}
static inline OSErr sendSibling(const char *name,OSType creator,OSType verb,const FSSpec *file){
 return sendSiblingPick(name,creator,verb,file,NULL);
}

#pragma once
#include "Snapshot.h"

/* Only launch the installed sibling, never a program in the measured folder.
   Check the creator first and address the selected process by PSN. */
static OSErr diskProcess(ProcessSerialNumber *psn){
 FSSpec app;
 Str63 name={9,'S','h','e','e','p','D','i','s','k'};
 OSErr e=FSMakeFSSpec(home.volume,home.id,name,&app);
#ifdef SHEEP_MANAGED
 if(e==fnfErr){
  Str255 path="\025::SheepDisk:SheepDisk";
  e=FSMakeFSSpec(home.volume,home.id,path,&app);
 }
#endif
 if(e)return e;
 FInfo info;e=FSpGetFInfo(&app,&info);
 if(e||info.fdType!='APPL'||info.fdCreator!='AtL1')return paramErr;
 while(GetNextProcess(psn)==noErr){
  ProcessInfoRec pi={0};FSSpec actual;
  pi.processInfoLength=sizeof pi;pi.processAppSpec=&actual;
  if(!GetProcessInformation(psn,&pi)&&pi.processSignature=='AtL1'&&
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
int ShellMap(void){
 if(scanning||!completeUsage(&usage))return -32001;
 unsigned char *buf=malloc(SnapshotMax);
 if(!buf)return memFullErr;
 Size bytes=packUsage(&usage,buf);
 ProcessSerialNumber psn={0,kNoProcess};
 AEAddressDesc address={typeNull,NULL};
 AppleEvent event={typeNull,NULL},reply={typeNull,NULL};
 OSErr e=bytes?diskProcess(&psn):paramErr;
 if(!e)e=AECreateDesc(typeProcessSerialNumber,&psn,sizeof psn,&address);
 if(!e)e=AECreateAppleEvent('AtL1','show',&address,kAutoGenerateReturnID,kAnyTransactionID,&event);
 if(!e)e=AEPutParamPtr(&event,keyDirectObject,'SDU1',buf,bytes);
 free(buf);
 if(!e)e=AESend(&event,&reply,kAEWaitReply|kAENeverInteract,kAENormalPriority,600,NULL,NULL);
 if(!e){
  int32_t err=0;DescType type;Size n;
  OSErr status=AEGetParamPtr(&reply,'errn',typeSInt32,&type,(Ptr)&err,sizeof err,&n);
  if(!status)e=err;
  else if(status!=errAEDescNotFound)e=status;
 }
 if(!e)e=SetFrontProcess(&psn);
 AEDisposeDesc(&reply);AEDisposeDesc(&event);AEDisposeDesc(&address);
 return e;
}

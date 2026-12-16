#pragma once
#include "Forks.h"
#include <stdio.h>
enum {Different=-31990};
typedef struct {
 FSSpec source,target,temp;
 CInfoPBRec original;
 int created,phase,active,cleanup;
 short in,out;
 LONGINT remaining,tempID;
 unsigned long long bytes;
} Transfer;
/* A Finder rename during a cooperative yield can put an unrelated file at
   the old path. Never reopen, relabel, publish or unlink that replacement.
   This bounds checks between event turns, not concurrent filesystem writes. */
static OSErr checkTemp(Transfer *t){
 CInfoPBRec pb;
 OSErr e=fileInfo(&t->temp,&pb);
 if(e)return e;
 return !t->tempID||is_directory(&pb)||pb.hFileInfo.ioDirID!=t->tempID?Different:noErr;
}
static OSErr finishTransfer(Transfer *t,OSErr e){
 e=closeRef(&t->in,e);e=closeRef(&t->out,e);
 if(t->created){
  t->cleanup=checkTemp(t);
  if(!t->cleanup)t->cleanup=FSpDelete(&t->temp);
  t->created=0;
 }
 t->active=0;return e;
}
static OSErr startTransfer(Transfer *t,FSSpec source,Folder dir,int copy){
 memset(t,0,sizeof *t);
 t->source=source;t->target=source;
 t->target.vRefNum=dir.vol;t->target.parID=dir.id;
 OSErr e=fileInfo(&t->source,&t->original);if(e)return e;
 if(is_directory(&t->original))return paramErr;
 t->temp=t->target;
 if(copy){
  CInfoPBRec existing;
  e=fileInfo(&t->target,&existing);if(e!=fnfErr)return e?e:dupFNErr;
  char name[32];sprintf(name,"Copy %08lx.part",TickCount());t->temp.name[0]=strlen(name);memcpy(t->temp.name+1,name,strlen(name));
  e=FSpCreate(&t->temp,'????','TEMP',smSystemScript);if(e)return e;
  t->created=1;
  e=fileInfo(&t->temp,&existing);
  if(e||is_directory(&existing)||!existing.hFileInfo.ioDirID)
   return finishTransfer(t,e?e:Different);
  t->tempID=existing.hFileInfo.ioDirID;
 }else t->phase=2;
 t->active=1;return 0;
}
/* Write data, write resource, then reopen and compare both streams before
   publishing via same-directory rename. A cancellation removes only our temp. */
static OSErr stepTransfer(Transfer *t){
 static unsigned char a[32768],b[32768];
 int rf=t->phase&1,verify=t->phase>=2;
 OSErr e=0;
 if(!t->in){
  LONGINT n=rf?t->original.hFileInfo.ioFlRLgLen:t->original.hFileInfo.ioFlLgLen;
  if(n<0)return finishTransfer(t,paramErr);
  if(t->created&&(e=checkTemp(t)))return finishTransfer(t,e);
  t->remaining=n;
  if(n){
   e=openFork(&t->source,rf,fsRdPerm,&t->in);
   if(!e)e=openFork(&t->temp,rf,verify?fsRdPerm:fsWrPerm,&t->out);
  }
 }
 if(!e&&t->remaining){
  LONGINT chunk=t->remaining>32768?32768:t->remaining;
  e=readExact(t->in,a,chunk);
  if(!e&&verify){e=readExact(t->out,b,chunk);if(!e&&memcmp(a,b,chunk))e=Different;}
  else if(!e)e=writeExact(t->out,a,chunk);
  if(!e){t->remaining-=chunk;t->bytes+=chunk;}
 }
 if(e)return finishTransfer(t,e);
 if(t->remaining)return 0;
 e=closeRef(&t->out,closeRef(&t->in,0));
 if(e)return finishTransfer(t,e);
 if(++t->phase==2){
  if(t->created&&(e=checkTemp(t)))return finishTransfer(t,e);
  e=copy_finder_info(&t->original,&t->temp);
  if(e)return finishTransfer(t,e);
 }
 if(t->phase<4)return 0;
 CInfoPBRec now,dest;
 e=fileInfo(&t->source,&now);if(!e)e=fileInfo(&t->temp,&dest);
 HFileInfo *x=&t->original.hFileInfo,*y=&now.hFileInfo,*z=&dest.hFileInfo;
 if(!e&&(is_directory(&now)||is_directory(&dest)||x->ioDirID!=y->ioDirID||
    (t->created&&z->ioDirID!=t->tempID)||x->ioFlLgLen!=y->ioFlLgLen||x->ioFlRLgLen!=y->ioFlRLgLen||
    x->ioFlMdDat!=y->ioFlMdDat||x->ioFlLgLen!=z->ioFlLgLen||x->ioFlRLgLen!=z->ioFlRLgLen||
    !sameMetadata(&now,&dest)||!sameMetadata(&now,&t->original)))e=Different;
 if(!e&&t->created){
  e=FSpRename(&t->temp,t->target.name);
  if(!e)t->created=0;
 }
 return finishTransfer(t,e);
}

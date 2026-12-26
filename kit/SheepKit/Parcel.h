#pragma once
#ifndef PARCEL_FILE_MANAGER_DOUBLE
#include "Forks.h"
#endif
#include "Digest.h"
#include "Owned.h"
#include <stdio.h>
enum {ParcelHeader=96, BadParcel=-31880, BadDigest=-31881, SourceChanged=-31882,
      PackOne=1, CheckOne, ExtractOne};
typedef struct {
 int mode,active,created,phase,cleanup;
 FSSpec source,temp,target;
 OwnedFile owner,sourceOwner;
 CInfoPBRec original;
 short stream,forkRef;
 unsigned char head[ParcelHeader],hash[32];
#ifdef PARCEL_PREVIEW
 const unsigned char *expected;
 const char *expectedFile;
#endif
 Digest digest;
 uint32_t size[2],left,done;
} Parcel;
static int validLeaf(const unsigned char *p){
 if(!p[0]||p[0]>31)return 0;
 for(unsigned i=1;i<=p[0];i++)if(p[i]<32||p[i]==':'||p[i]=='/')return 0;
 return !(p[1]=='.'&&(p[0]==1||(p[0]==2&&p[2]=='.')));
}
static OSErr parcelEnd(Parcel *a,OSErr e){
 e=closeRef(&a->forkRef,e);e=closeRef(&a->stream,e);
 if(a->created){a->cleanup=deleteOwned(&a->owner,&a->temp);a->created=0;}
 a->active=0;return e;
}
static OSErr parcelStartNamed(Parcel *a,int mode,FSSpec source,Folder dest,uint32_t version,const unsigned char *packedName){
 memset(a,0,sizeof *a);a->mode=mode;a->source=source;
 OSErr e=fileInfo(&a->source,&a->original);if(e)return e;
 if(is_directory(&a->original))return paramErr;
 e=rememberFile(&a->sourceOwner,&a->source);if(e)return e;
 HFileInfo *f=&a->original.hFileInfo;
 unsigned char *h=a->head;
 if(mode==PackOne){
  if(!validLeaf(source.name))return BadParcel;
  memcpy(h,"SHEEP001",8);memcpy(h+8,source.name,source.name[0]+1);
  put32(h+40,f->ioFlFndrInfo.fdType);put32(h+44,f->ioFlFndrInfo.fdCreator);
  put32(h+48,f->ioFlFndrInfo.fdFlags&0xfeff);put32(h+52,f->ioFlCrDat);put32(h+56,f->ioFlMdDat);
  put32(h+60,f->ioFlLgLen);put32(h+64,f->ioFlRLgLen);put32(h+68,version);
 }else{
  e=FSpOpenDF(&a->source,fsRdPerm,&a->stream);if(e)return e;
  e=readExact(a->stream,h,ParcelHeader);if(e)return parcelEnd(a,e);
 }
 a->size[0]=read32(h+60);a->size[1]=read32(h+64);
 uint64_t full=(uint64_t)a->size[0]+a->size[1]+ParcelHeader+32;
 if(memcmp(h,"SHEEP001",8)||!validLeaf(h+8)||full>0x7fffffff||
    read32(h+48)>65535||(mode!=PackOne&&full!=(uint32_t)f->ioFlLgLen))
  return parcelEnd(a,BadParcel);
 digestInit(&a->digest);digestAdd(&a->digest,h,ParcelHeader);
 if(mode!=CheckOne){
  a->target.vRefNum=dest.vol;a->target.parID=dest.id;
  memcpy(a->target.name,h+8,h[8]+1);
  if(mode==PackOne&&packedName){
   if(!validLeaf(packedName))return BadParcel;
   memcpy(a->target.name,packedName,packedName[0]+1);
  }else if(mode==PackOne){
   unsigned n=h[8]>27?27:h[8];
   memcpy(a->target.name+1+n,".shp",4);a->target.name[0]=n+4;
  }
  CInfoPBRec pb;e=fileInfo(&a->target,&pb);
  if(e!=fnfErr)return parcelEnd(a,e?e:dupFNErr);
  a->temp=a->target;char name[32];sprintf(name,"Parcel %08lx.part",TickCount());
  a->temp.name[0]=strlen(name);memcpy(a->temp.name+1,name,strlen(name));
  e=FSpCreate(&a->temp,'ShA1','TEMP',smSystemScript);if(e)return parcelEnd(a,e);
  a->created=1;
  e=rememberFile(&a->owner,&a->temp);if(e)return parcelEnd(a,e);
  if(mode==PackOne){
   e=FSpOpenDF(&a->temp,fsWrPerm,&a->stream);
   if(!e)e=writeExact(a->stream,h,ParcelHeader);
   if(e)return parcelEnd(a,e);
  }
 }
 a->left=a->size[0];a->active=1;return 0;
}
static inline OSErr parcelStart(Parcel *a,int mode,FSSpec source,Folder dest,uint32_t version){
 return parcelStartNamed(a,mode,source,dest,version,NULL);
}
static OSErr parcelPublish(Parcel *a){
 CInfoPBRec info;OSErr e=checkFileOwner(&a->owner,&a->temp);if(e)return e;
 e=fileInfo(&a->temp,&info);if(e)return e;
 HFileInfo *f=&info.hFileInfo;
 if(a->mode==PackOne){
  f->ioFlFndrInfo.fdType='Shp1';f->ioFlFndrInfo.fdCreator='ShA1';
 }else{
  if((uint32_t)f->ioFlLgLen!=a->size[0]||(uint32_t)f->ioFlRLgLen!=a->size[1])return ioErr;
  f->ioFlFndrInfo.fdType=read32(a->head+40);f->ioFlFndrInfo.fdCreator=read32(a->head+44);
  f->ioFlFndrInfo.fdFlags=read32(a->head+48)&0xfeff;
  f->ioFlCrDat=read32(a->head+52);f->ioFlMdDat=read32(a->head+56);
 }
 f->ioDirID=a->temp.parID;e=PBSetCatInfoSync(&info);
 if(!e)e=renameOwned(&a->owner,&a->temp,a->target.name);
 if(!e)a->created=0;
 return e;
}
/* Hash the exact streamed bytes. No executable type or final name is assigned
   until the complete trailer matches. This detects damage, not authorship. */
static OSErr parcelStep(Parcel *a){
 static unsigned char scratch[32768];
 OSErr e=0;int pack=a->mode==PackOne;
 if(a->left){
  if(!a->forkRef&&a->mode!=CheckOne){
   e=pack?checkFileOwner(&a->sourceOwner,&a->source):checkFileOwner(&a->owner,&a->temp);
   if(!e)e=openFork(pack?&a->source:&a->temp,a->phase,pack?fsRdPerm:fsWrPerm,&a->forkRef);
   if(e)return parcelEnd(a,e);
  }
  LONGINT n=a->left>sizeof scratch?sizeof scratch:a->left;
  e=readExact(pack?a->forkRef:a->stream,scratch,n);
  if(!e&&a->mode!=CheckOne)e=writeExact(pack?a->stream:a->forkRef,scratch,n);
  if(e)return parcelEnd(a,e);
  digestAdd(&a->digest,scratch,n);a->done+=n;a->left-=n;
  if(a->left)return 0;
 }
 e=closeRef(&a->forkRef,0);if(e)return parcelEnd(a,e);
 if(++a->phase==1){a->left=a->size[1];return 0;}
#ifdef PARCEL_PREVIEW
 Digest whole=a->digest;
#endif
 digestEnd(&a->digest,a->hash);
 if(pack)e=writeExact(a->stream,a->hash,32);
 else{
  unsigned char saved[32];e=readExact(a->stream,saved,32);
  if(!e&&memcmp(saved,a->hash,32))e=BadDigest;
#ifdef PARCEL_PREVIEW
  if(!e&&a->expectedFile){
   unsigned char bytes[32];char value[65];
   digestAdd(&whole,saved,32);digestEnd(&whole,bytes);digestHex(value,bytes);
   if(strcmp(value,a->expectedFile))e=SourceChanged;
  }
  /* A replacement can carry its own valid trailer. Compare the streamed
     result before assigning Finder metadata or publishing the temp file. */
  if(!e&&a->mode==ExtractOne&&a->expected&&memcmp(a->expected,a->hash,32))e=SourceChanged;
#endif
 }
 e=closeRef(&a->stream,e);
 CInfoPBRec now;
 if(!e)e=checkFileOwner(&a->sourceOwner,&a->source);
 if(!e)e=fileInfo(&a->source,&now);
 if(!e&&(now.hFileInfo.ioFlMdDat!=a->original.hFileInfo.ioFlMdDat||
     now.hFileInfo.ioFlLgLen!=a->original.hFileInfo.ioFlLgLen||
     now.hFileInfo.ioFlRLgLen!=a->original.hFileInfo.ioFlRLgLen))e=SourceChanged;
 if(!e&&a->mode!=CheckOne)e=parcelPublish(a);
 return parcelEnd(a,e);
}

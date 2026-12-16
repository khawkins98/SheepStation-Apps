#pragma once
#include "Parcel.h"
enum { Unmanaged=-31883, WrongVersion=-31884, Interrupted=-31885, TooLarge=-31886 };
typedef struct {unsigned char head[96],hash[32];} RecordV1;
static FSSpec childSpec(Folder parent,const char *name){
 FSSpec f={0};f.vRefNum=parent.vol;f.parID=parent.id;
 size_t n=strlen(name);
 if(n&&n<=31){f.name[0]=n;memcpy(f.name+1,name,n);}
 return f;
}
static OSErr openDirectory(FSSpec *f,Folder *dir){
 CInfoPBRec pb;OSErr e=fileInfo(f,&pb);if(e)return e;
 if(!is_directory(&pb))return Unmanaged;
 *dir=(Folder){f->vRefNum,pb.dirInfo.ioDrDirID};return 0;
}
static int appHeader(const unsigned char *h){
 if(memcmp(h,"SHEEP001",8)||!validLeaf(h+8)||h[8]>22||memcmp(h+40,"APPL",4)||!read32(h+68))return 0;
 for(unsigned i=9;i<9u+h[8];++i){
  unsigned c=h[i];
  if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c==' '))return 0;
 }
 return h[9]!=' '&&h[8+h[8]]!=' '&&!(read32(h+48)&0xc000);
}
static void appName(char *out,const unsigned char *h){
 memcpy(out,h+9,h[8]);out[h[8]]=0;
}
static int receiptText(RecordV1 *r,char *txt){
 char name[32],hash[65],head[193];appName(name,r->head);
 digestHex(hash,r->hash);
 for(int j=0;j<3;j++)digestHex(head+64*j,r->head+32*j);
 return sprintf(txt,"SheepPkg 1\rApplication %s\rVersion %lu\rSHA256 %s\rHeader %s\r",name,(unsigned long)read32(r->head+68),hash,head);
}
static OSErr writeReceipt(Folder dir,RecordV1 *r){
 FSSpec file=childSpec(dir,"SheepPkg Receipt");char text[512];short ref=0;
 int n=receiptText(r,text);OSErr e=FSpCreate(&file,'ttxt','TEXT',smSystemScript);if(e)return e;
 e=FSpOpenDF(&file,fsWrPerm,&ref);if(!e)e=writeExact(ref,text,n);
 e=closeRef(&ref,e);if(e)FSpDelete(&file);return e;
}
static int unhexBytes(const char *s,unsigned char *out,int n){
 const char *hex="0123456789abcdef";
 for(int i=0;i<n;i++){
  const char *a=strchr(hex,s[2*i]),*b=strchr(hex,s[2*i+1]);
  if(!a||!b||!*a||!*b)return 0;
  out[i]=(unsigned char)((a-hex)*16+(b-hex));
 }
 return 1;
}
static OSErr receipt(Folder dir,const char *name,RecordV1 *r){
 FSSpec file=childSpec(dir,"SheepPkg Receipt");short ref=0;char buf[512],canonical[512];LONGINT n=0;
 OSErr e=FSpOpenDF(&file,fsRdPerm,&ref);
 if(!e)e=GetEOF(ref,&n);
 if(!e&&(n<=0||n>=512))e=Unmanaged;
 if(!e)e=readExact(ref,buf,n);
 e=closeRef(&ref,e);if(e)return Unmanaged;
 buf[n]=0;
 const char *header=strstr(buf,"\rHeader "),*hash=strstr(buf,"\rSHA256 ");
 if(!header||!hash||strlen(header)!=201||strlen(hash)<72||
    !unhexBytes(header+8,r->head,96)||!unhexBytes(hash+8,r->hash,32)||
    !appHeader(r->head)||strlen(name)!=r->head[8]||memcmp(name,r->head+9,r->head[8])||
    receiptText(r,canonical)!=n||memcmp(buf,canonical,n))return Unmanaged;
 return 0;
}
/* Receipt reads only cover a managed, local application. Keep the synchronous
   readback bounded. Extraction itself remains cooperative and cancellable. */
static OSErr validateApp(Folder dir,const char *name,RecordV1 *r){
 static unsigned char buf[32768];unsigned char hash[32];Digest d;
 FSSpec app=childSpec(dir,name);CInfoPBRec pb;
 OSErr e=fileInfo(&app,&pb);if(e||is_directory(&pb))return Unmanaged;
 HFileInfo *f=&pb.hFileInfo;
 if((uint32_t)f->ioFlLgLen!=read32(r->head+60)||(uint32_t)f->ioFlRLgLen!=read32(r->head+64)||
    f->ioFlFndrInfo.fdType!='APPL'||(uint32_t)f->ioFlFndrInfo.fdCreator!=read32(r->head+44)||
    ((f->ioFlFndrInfo.fdFlags^read32(r->head+48))&0xfeff))return Unmanaged;
 if((uint64_t)read32(r->head+60)+read32(r->head+64)>4*1024*1024)return TooLarge;
 digestInit(&d);digestAdd(&d,r->head,96);
 for(int j=0;j<2;j++){
  uint32_t left=read32(r->head+60+4*j);short ref=0;
  if(left)e=openFork(&app,j,fsRdPerm,&ref);
  while(left&&!e){
   uint32_t n=left>sizeof buf?sizeof buf:left;
   e=readExact(ref,buf,n);if(!e)digestAdd(&d,buf,n);left-=n;
  }
  e=closeRef(&ref,e);if(e)return e;
 }
 digestEnd(&d,hash);return memcmp(hash,r->hash,32)?BadDigest:0;
}
static OSErr installed(Folder root,const char *name,int previous,RecordV1 *rec,int verify){
 char leaf[40];snprintf(leaf,sizeof leaf,"%s%s",name,previous?" Previous":"");
 FSSpec spec=childSpec(root,leaf);Folder dir;
 OSErr e=openDirectory(&spec,&dir);if(e)return e;
 e=receipt(dir,name,rec);
 return !e&&verify?validateApp(dir,name,rec):e;
}
static OSErr promote(Folder root,const char *name,FSSpec *incoming,int rollback,RecordV1 *r){
 char leaf[40];snprintf(leaf,sizeof leaf,"%s Previous",name);
 FSSpec active=childSpec(root,name),previous=childSpec(root,leaf);
 RecordV1 now;
 OSErr e=installed(root,name,0,&now,1);
 if(e==fnfErr&&!rollback)return FSpRename(incoming,active.name);
 if(e)return e;
 if(memcmp(now.head+44,r->head+44,4)||
    (rollback?read32(r->head+68)>=read32(now.head+68):read32(r->head+68)<=read32(now.head+68)))return WrongVersion;
 /* Retain every displaced folder. Never erase a prior version to make room. */
 char keep[32];sprintf(keep,"Retained %08lx",TickCount());
 FSSpec kept=childSpec(root,keep);int rotated=0;
 if(!rollback){
  RecordV1 older;e=installed(root,name,1,&older,1);
  if(!e){e=FSpRename(&previous,kept.name);if(e)return e;rotated=1;}
  else if(e!=fnfErr)return e;
 }
 FSSpec moved=rollback?kept:previous;
 e=FSpRename(&active,moved.name);
 if(!e){
  e=FSpRename(incoming,active.name);
  if(e&&FSpRename(&moved,active.name))return Interrupted;
 }
 if(e&&rotated&&FSpRename(&kept,previous.name))return Interrupted;
 return e;
}

/* Both installers use the same readback, receipt format and folder rotation.
   The caller still owns staging cleanup until promotion succeeds. */
static OSErr commitStaged(const Parcel *job,Folder stage,Folder root,const char *name,
                          FSSpec *pending,int *written){
 RecordV1 rec,check;
 memcpy(rec.head,job->head,96);memcpy(rec.hash,job->hash,32);
 OSErr e=checkStage(stage,root,pending);
 FSSpec app=childSpec(stage,name);
 if(!e)e=checkFileOwner(&job->owner,&app);
 if(!e)e=validateApp(stage,name,&rec);
 if(!e){e=writeReceipt(stage,&rec);*written=!e;}
 if(!e)e=receipt(stage,name,&check);
 if(!e&&memcmp(&check,&rec,sizeof rec))e=Unmanaged;
 if(!e)e=checkStage(stage,root,pending);
 if(!e)e=promote(root,name,pending,0,&rec);
 return e;
}

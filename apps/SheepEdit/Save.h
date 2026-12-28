#pragma once
/* Keep the exact on-disk bytes, including CRLF, separate from the
   normalized TextEdit buffer. Remember only this session's file locations. */
typedef struct {FSSpec file;LONGINT id;} Location;
static Location current,recent[3];
static char original[DocCap+1];
static int originalSize;
static void recentMenu(void){
 for(int i=0;i<3;i++){
  unsigned char *p=recent[i].file.name;
  char label[80];
  snprintf(label,sizeof label,"Recent %d: %.*s",i+1,p[0],p+1);
  LabRenameCommand(Recent1+i,label);
  LabEnable(Recent1+i,recent[i].id!=0);
 }
}
static void trackFile(FSSpec *file,LONGINT id,const char *bytes,int n){
 current=(Location){*file,id};
 memcpy(original,bytes,n);originalSize=n;
 int i=0;
 while(i<2&&(recent[i].id!=id||recent[i].file.vRefNum!=file->vRefNum))i++;
 for(;i>0;i--)recent[i]=recent[i-1];
 recent[0]=current;recentMenu();
}
static OSErr readSource(FSSpec *f,char *dst,LONGINT *size){
 short ref=0;
 OSErr e=FSpOpenDF(f,fsRdPerm,&ref);
 if(!e)e=GetEOF(ref,size);
 if(!e&&(*size<0||*size>DocCap))e=paramErr;
 if(!e&&*size)e=readExact(ref,dst,*size);
 return closeRef(&ref,e);
}
enum {StaleSource=-31001,NotPlain=-31002,CheckExchange=-31003};
static char backupLeaf[32];
static char initialTarget[DocCap+1];
static LONGINT initialLength;
static OSErr inspectTarget(FSSpec *f,int direct,CInfoPBRec *pb,int stage){
 OSErr e=fileInfo(f,pb);
 if(e)return e;
 FInfo info=pb->hFileInfo.ioFlFndrInfo;
 if(is_directory(pb)||pb->hFileInfo.ioFlRLgLen||info.fdFlags&0x8000||
    (info.fdType!='TEXT'&&info.fdType!=0&&info.fdType!='????'))return NotPlain;
 LONGINT n=0;
 e=readSource(f,scratch,&n);if(e)return e;
 if(direct||(current.id&&f->vRefNum==current.file.vRefNum&&
   (pb->hFileInfo.ioDirID==current.id||(f->parID==current.file.parID&&EqualString(f->name,current.file.name,false,true))))){
  if(pb->hFileInfo.ioDirID!=current.id||n!=originalSize||memcmp(scratch,original,n))return StaleSource;
 }
 if(stage==1){memcpy(initialTarget,scratch,n);initialLength=n;}
 if(stage==2&&(n!=initialLength||memcmp(initialTarget,scratch,n)))return StaleSource;
 return normalizeText(scratch,n)<0?NotPlain:0;
}
static OSErr checkTarget(FSSpec *f,int direct,CInfoPBRec *pb){
 return inspectTarget(f,direct,pb,0);
}
/* Write a complete sibling before publishing. Never fall back to
   truncation, even on a volume that cannot exchange two files. */
static int ownTemp(FSSpec *f,LONGINT id){
 CInfoPBRec pb;
 return id&&!fileInfo(f,&pb)&&!is_directory(&pb)&&pb.hFileInfo.ioDirID==id;
}
static OSErr publishText(FSSpec *f,int replacing,int direct,int length){
 CInfoPBRec old,now;
 OSErr e=0;
 if(replacing&&(e=inspectTarget(f,direct,&old,1)))return e;
 FSSpec temp=*f;
 unsigned long stamp=TickCount();
 for(int i=0;i<64;i++){
  char leaf[32];sprintf(leaf,"SheepEdit %08lx-%d",stamp,i);
  temp.name[0]=strlen(leaf);memcpy(temp.name+1,leaf,temp.name[0]);
  if(EqualString(f->name,temp.name,false,true))continue;
  e=FSpCreate(&temp,replacing?old.hFileInfo.ioFlFndrInfo.fdCreator:'ttxt','TEXT',smSystemScript);
  if(e!=dupFNErr)break;
 }
 if(e)return e;
 CInfoPBRec staged;
 if(fileInfo(&temp,&staged)||is_directory(&staged)||!staged.hFileInfo.ioDirID)return ioErr;
 LONGINT tempID=staged.hFileInfo.ioDirID;
 short ref=0;
 e=FSpOpenDF(&temp,fsWrPerm,&ref);
 if(!e&&length)e=writeExact(ref,text,length);
 e=closeRef(&ref,e);
 LONGINT written=0;
 if(!e)e=readSource(&temp,scratch,&written);
 if(!e&&(written!=length||memcmp(text,scratch,length)||!ownTemp(&temp,tempID)))e=ioErr;
 if(!e&&replacing){
  /* TN1041: exchange ignores Finder locks. Hold exclusive write access
     to both files through publication; never use exchange as a bypass.
     https://leopard-adc.pepas.com/technotes/tn/tn1041.html */
  short stagedRef=0,targetRef=0;
  e=FSpOpenDF(&temp,fsRdWrPerm,&stagedRef);
  if(!e)e=FSpOpenDF(f,fsRdWrPerm,&targetRef);
  if(!e)e=inspectTarget(f,direct,&now,2);
  if(!e&&(now.hFileInfo.ioDirID!=old.hFileInfo.ioDirID||
          now.hFileInfo.ioFlMdDat!=old.hFileInfo.ioFlMdDat||!sameMetadata(&old,&now)))e=StaleSource;
  if(!e&&!ownTemp(&temp,tempID))e=StaleSource;
  int exchanged=0;
  if(!e){e=FSpExchangeFiles(&temp,f);exchanged=!e;}
  /* References follow the exchanged contents. Close both without using
     either by name, and retain the displaced file if a close fails. */
  e=closeRef(&targetRef,e);
  e=closeRef(&stagedRef,e);
  if(exchanged){
   /* Verify both published and displaced bytes before deleting the
      backup. Exclusive opens do not replace these identity checks. */
   CInfoPBRec displaced;
   LONGINT n=0;
   if(e||readSource(f,scratch,&n)||n!=length||memcmp(scratch,text,n)||
      fileInfo(&temp,&displaced)||is_directory(&displaced)||
      displaced.hFileInfo.ioDirID!=tempID||displaced.hFileInfo.ioFlRLgLen||
      readSource(&temp,scratch,&n)||n!=initialLength||memcmp(scratch,initialTarget,n)||
      !ownTemp(&temp,tempID)||FSpDelete(&temp)){
    snprintf(backupLeaf,sizeof backupLeaf,"%.*s",temp.name[0]>31?31:(int)temp.name[0],temp.name+1);
    return CheckExchange;
   }
   return 0;
  }
 }else if(!e)e=FSpRename(&temp,f->name);
 if(e&&ownTemp(&temp,tempID))FSpDelete(&temp);
 return e;
}

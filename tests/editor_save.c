/* A File Manager double for replacement saves. Only the staged file is written; replacement requires exclusive opens
   of both files, including on volumes without exchange. */
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include "../kit/SheepKit/SourceText.h"

typedef int OSErr,LONGINT;
typedef struct {short vRefNum;long parID;unsigned char name[64];} FSSpec;
typedef struct {int fdType,fdCreator,fdFlags;} FInfo;
typedef struct {struct {int ioDirID,ioFlMdDat,ioFlRLgLen;FInfo ioFlFndrInfo;} hFileInfo;} CInfoPBRec;
enum {fsRdPerm=1,fsWrPerm,fsRdWrPerm,ioErr=-36,paramErr=-50,dupFNErr=-48};
enum {Document=1,Other,Temp};
static char files[4][32]={"","a\r\n","old",""};
static char text[DocCap+1]="new",scratch[DocCap+1];
static int hasTemp,resource,race,exchangeError,exchanges,changedTemp;
static int denyTarget,denyTemp,exclusive[4],exclusiveCloses,closeError;
static OSErr closeRef(short *ref,OSErr error){
 if(!*ref)return error;
 int id=*ref;*ref=0;
 if(id>4){id-=4;assert(exclusive[id]);}
 else return error;
 if(exclusive[id]){exclusive[id]=0;exclusiveCloses++;if(closeError&&!error)error=ioErr;}
 return error;
}
#define LabRenameCommand(i,s) ((void)(s))
#define LabEnable(i,b) ((void)(b))
#define EqualString(a,b,c,d) (!memcmp(a,b,(a)[0]+1))
#define is_directory(pb) false
#define sameMetadata(a,b) true
#define TickCount() 42
#define FSpRename(f,n) (assert(0),ioErr)
static int slot(FSSpec *f){
 if(f->name[1]=='A')return Document;
 if(f->name[1]=='B')return Other;
 assert(f->name[1]=='S');
 return Temp;
}
static OSErr fileInfo(FSSpec *f,CInfoPBRec *pb){
 int id=slot(f);
 if(id==Temp&&!hasTemp)return ioErr;
 *pb=(CInfoPBRec){{id==Temp&&changedTemp?4:id,42,id==Other?resource:0,{'TEXT','ttxt',0}}};
 return 0;
}
static OSErr create(FSSpec *f,int creator){
 assert(!hasTemp&&slot(f)==Temp&&creator=='ttxt');
 hasTemp=1;files[Temp][0]=0;return 0;
}
#define FSpCreate(f,c,t,s) create(f,c)
#define FSpDelete(f) (assert(hasTemp&&slot(f)==Temp),hasTemp=0)
static OSErr FSpOpenDF(FSSpec *f,int mode,short *ref){
 *ref=slot(f);
 if(mode==fsRdWrPerm){
  if((*ref==Temp&&denyTemp)||(*ref!=Temp&&denyTarget)){
   OSErr error=*ref==Temp?-54:denyTarget;*ref=0;return error;
  }
  assert(!exclusive[*ref]);exclusive[*ref]=1;*ref+=4;
 }else assert(mode==fsRdPerm||(*ref==Temp&&hasTemp));
 return 0;
}
static OSErr GetEOF(short ref,LONGINT *n){*n=strlen(files[ref]);return 0;}
static OSErr readExact(short ref,char *s,int n){
 memcpy(s,files[ref],n);
 if(race==2&&ref==Document&&hasTemp)changedTemp=1;
 return 0;
}
static OSErr writeExact(short ref,const char *s,int n){
 assert(ref==Temp&&n<(int)sizeof files[Temp]);
 memcpy(files[ref],s,n);files[ref][n]=0;
 if(race==1)strcpy(files[Other],"alt"); /* same size, ID and modification time */
 return 0;
}
static OSErr FSpExchangeFiles(FSSpec *tmp,FSSpec *dst){
 assert(slot(tmp)==Temp&&hasTemp);
 assert(exclusive[Temp]&&exclusive[slot(dst)]);
 exchanges++;
 if(exchangeError)return exchangeError;
 if(race==3)strcpy(files[slot(dst)],"alt");
 if(race==4)strcpy(files[Temp],"bad");
 char old[32];strcpy(old,files[slot(dst)]);
 strcpy(files[slot(dst)],files[Temp]);strcpy(files[Temp],old);
 return 0;
}
#include "../apps/SheepEdit/Save.h"

int main(void){
 FSSpec a={1,2,{1,'A'}},b={1,2,{1,'B'}};
 CInfoPBRec pb;
 trackFile(&a,Document,files[Document],3);
 assert(!checkTarget(&a,1,&pb));
 strcpy(files[Document],"b\r\n");
 assert(publishText(&a,1,1,3)==StaleSource&&!strcmp(files[Document],"b\r\n"));
 resource=1;
 assert(publishText(&b,1,0,3)==NotPlain&&!strcmp(files[Other],"old"));
 resource=0;race=1;
 assert(publishText(&b,1,0,3)==StaleSource&&!strcmp(files[Other],"alt"));
 assert(!hasTemp&&!exchanges);
 race=2;
 strcpy(files[Document],"a\r\n");
 assert(publishText(&a,1,1,3)!=0&&hasTemp&&!exchanges);
 assert(!strcmp(files[Document],"a\r\n"));
 hasTemp=changedTemp=0;
 race=0;exchangeError=ioErr;
 strcpy(files[Document],"a\r\n");
 assert(publishText(&a,1,1,3)==ioErr&&!strcmp(files[Document],"a\r\n"));
 assert(!hasTemp&&exchanges==1);
 exchangeError=0;
 int beforeExchanges=exchanges,closed=exclusiveCloses;
 denyTarget=-45; /* Locked target: exchange itself ignores its lock. */
 assert(publishText(&a,1,1,3)==-45&&!strcmp(files[Document],"a\r\n"));
 assert(exchanges==beforeExchanges&&!hasTemp&&!exclusive[Temp]&&!exclusive[Document]);
 assert(exclusiveCloses==closed+1);
 denyTarget=-54; /* Another writer denies exclusive acquisition. */
 assert(publishText(&a,1,1,3)==-54&&!strcmp(files[Document],"a\r\n"));
 assert(exchanges==beforeExchanges&&!hasTemp&&exclusiveCloses==closed+2);
 denyTarget=0;denyTemp=1;
 assert(publishText(&a,1,1,3)==-54&&exchanges==beforeExchanges&&!hasTemp);
 assert(exclusiveCloses==closed+2);
 denyTemp=0;
 assert(!publishText(&a,1,1,3)&&!strcmp(files[Document],"new"));
 assert(!hasTemp&&exchanges==2&&!strcmp(files[Other],"alt"));
 strcpy(files[Other],"old");race=3;
 assert(publishText(&b,1,0,3)==CheckExchange&&hasTemp&&exchanges==3);
 assert(!strcmp(backupLeaf,"SheepEdit 0000002a-0"));
 assert(!strcmp(files[Temp],"alt"));
 hasTemp=0;race=4;strcpy(files[Other],"old");
 assert(publishText(&b,1,0,3)==CheckExchange&&hasTemp&&exchanges==4);
 assert(!strcmp(files[Temp],"old"));
 hasTemp=0;race=0;closeError=1;strcpy(files[Other],"old");
 closed=exclusiveCloses;
 assert(publishText(&b,1,0,3)==CheckExchange&&hasTemp);
 assert(!strcmp(files[Other],"new")&&!strcmp(files[Temp],"old"));
 assert(exclusiveCloses==closed+2&&!exclusive[Temp]&&!exclusive[Other]);
}

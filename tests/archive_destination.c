/* Compile the actual SheepArchive guards against a small File Manager double.
   This checks return paths and reuse rules. The guest trial exercises HFS. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef short OSErr;
typedef unsigned char Str255[256];
typedef struct {short vol;long id;} Folder;
typedef struct {struct {short ioVRefNum;uint32_t ioVCrDate;uint16_t ioVAtrb;} volumeParam;} HParamBlockRec;
typedef struct {
 long ioDirID;
 uint32_t ioFlCrDat,ioFlMdDat,ioFlLgLen,ioFlRLgLen;
 struct {uint32_t fdType,fdCreator;uint16_t fdFlags;} ioFlFndrInfo;
} HFileInfo;
typedef struct {struct {uint32_t ioDrCrDat;long ioDrParID,ioDrDirID;} dirInfo;HFileInfo hFileInfo;int dir;} CInfoPBRec;
enum { noErr=0, fnfErr=-43, wPrErr=-44, nsvErr=-35, permErr=-54, dirNFErr=-120 };

static uint16_t locks;
static uint32_t volumeDate=123,folderDate=138;
static long parent=2;
static const char *leaf="Projects";
static OSErr volumeError,folderError,receiptError=fnfErr;

static void LabPString(Str255 s,const char *name){
 s[0]=(unsigned char)strlen(name);
 memcpy(s+1,name,s[0]);
}
static OSErr PBHGetVInfoSync(HParamBlockRec *v){
 assert(v->volumeParam.ioVRefNum==-9);
 v->volumeParam.ioVCrDate=volumeDate;
 v->volumeParam.ioVAtrb=locks;
 return volumeError;
}
static OSErr catalog(short volume,long id,Str255 name,short index,CInfoPBRec *pb){
 assert(volume==-9&&id==472);
 if(index==-1){
  pb->dirInfo.ioDrCrDat=folderDate;
  pb->dirInfo.ioDrParID=parent;
  LabPString(name,leaf);
  return folderError;
 }
 assert(index==0&&name[0]==16&&!memcmp(name+1,"SheepPkg Receipt",16));
 return receiptError;
}
typedef struct {short vRefNum;long parID;Str255 name;} FSSpec;
static long object=77;
static int directory,deletes,renames;
static int is_directory(const CInfoPBRec *pb){return pb->dir;}
static OSErr fileInfo(FSSpec *file,CInfoPBRec *pb){
 if(file->name[0]==1&&file->name[1]=='B')return fnfErr;
 memset(pb,0,sizeof *pb);
 pb->hFileInfo.ioFlLgLen=file->name[0]==1?129:1;
 pb->dir=directory;
 pb->dirInfo.ioDrDirID=pb->hFileInfo.ioDirID=object;
 return noErr;
}
static OSErr FSpDelete(FSSpec *file){(void)file;deletes++;return noErr;}
static OSErr FSpRename(FSSpec *file,unsigned char *name){(void)file;(void)name;renames++;return noErr;}
#include "../kit/SheepKit/Owned.h"

static void substitutions(void){
 FSSpec file={-9,472,{1,'A'}};
 OwnedFile owner;
 assert(!rememberFile(&owner,&file));
 ++object;
 assert(deleteOwned(&owner,&file)==ChangedFolder);
 assert(renameOwned(&owner,&file,file.name)==ChangedFolder);
 --object;
 directory=1;
 assert(deleteOwned(&owner,&file)==ChangedFolder);
 Folder stage={-9,77},root={-9,472};
 assert(!checkStage(stage,root,&file));
 ++object;assert(checkStage(stage,root,&file)==ChangedFolder);--object;
 directory=0;assert(checkStage(stage,root,&file)==ChangedFolder);
 ++volumeDate;assert(deleteOwned(&owner,&file)==ChangedFolder);--volumeDate;
 ++file.parID;assert(deleteOwned(&owner,&file)==ChangedFolder);--file.parID;
 assert(!deletes&&!renames);
 assert(!renameOwned(&owner,&file,file.name)&&renames==1);
 assert(!deleteOwned(&owner,&file)&&deletes==1);
}

/* Stream a one-byte parcel through the production read, hash and publish
   path. Both inputs have a valid trailer and the same catalog metadata. */
typedef long LONGINT;
enum {paramErr=-50,dupFNErr=-48,ioErr=-36,smSystemScript=0,fsRdPerm=1,fsWrPerm=2};
static unsigned char parcelBytes[129];
static size_t cursor;
static int metadataWrites;
static OSErr closeRef(short *ref,OSErr err){*ref=0;return err;}
static OSErr readExact(short ref,void *buf,LONGINT n){
 assert(ref==1&&cursor+n<=sizeof parcelBytes);
 memcpy(buf,parcelBytes+cursor,n);cursor+=n;return 0;
}
static OSErr writeExact(short ref,const void *buf,LONGINT n){
 assert(ref==2&&buf&&n==1);return 0;
}
static OSErr PBSetCatInfoSync(CInfoPBRec *pb){(void)pb;metadataWrites++;return 0;}
#define TickCount() 1UL
#define FSpCreate(path,creator,type,script) 0
#define FSpOpenDF(path,perm,ref) (*(ref)=1,0)
#define openFork(path,phase,perm,ref) (*(ref)=2,0)
#define PARCEL_FILE_MANAGER_DOUBLE
#define PARCEL_PREVIEW
#include "../kit/SheepKit/Parcel.h"

static OSErr streamParcel(int mode,int payload,const unsigned char *expected,unsigned char *hash,const char *download){
 Parcel job;
 FSSpec src={-9,472,{1,'A'}};
 Folder dest={-9,472};
 memcpy(parcelBytes,"SHEEP001",8);
 parcelBytes[8]=1;parcelBytes[9]='B';put32(parcelBytes+60,1);
 parcelBytes[96]=payload;
 Digest digest;digestInit(&digest);digestAdd(&digest,parcelBytes,97);digestEnd(&digest,parcelBytes+97);
 cursor=0;
 assert(!parcelStart(&job,mode,src,dest,1));
 job.expected=expected;job.expectedFile=download;
 OSErr e=0;
 while(job.active&&!e)e=parcelStep(&job);
 assert(!job.active&&!job.cleanup&&cursor==sizeof parcelBytes);
 if(hash)memcpy(hash,job.hash,32);
 return e;
}
static void previewSubstitution(void){
 unsigned char expected[32];char hex[65],replacement[65];
 deletes=renames=0;
 assert(!streamParcel(CheckOne,1,NULL,expected,NULL));
 /* Fetch hashes the trailer too. Reject an internally valid replacement
    and a payload digest passed where the full-file digest is required. */
 Digest file;unsigned char full[32];char download[65];
 digestInit(&file);digestAdd(&file,parcelBytes,sizeof parcelBytes);digestEnd(&file,full);
 digestHex(download,full);digestHex(hex,expected);
 assert(!streamParcel(CheckOne,1,NULL,NULL,download));
 assert(streamParcel(CheckOne,1,NULL,NULL,hex)==SourceChanged);
 assert(streamParcel(CheckOne,2,NULL,NULL,download)==SourceChanged);
 assert(streamParcel(ExtractOne,2,expected,NULL,NULL)==SourceChanged);
 digestHex(replacement,parcelBytes+97);assert(strcmp(hex,replacement));
 assert(deletes==1&&!renames&&!metadataWrites);
 assert(!streamParcel(ExtractOne,1,expected,NULL,NULL));
 assert(deletes==1&&renames==1&&metadataWrites==1);
 assert(!streamParcel(ExtractOne,2,NULL,NULL,NULL));
 assert(deletes==1&&renames==2&&metadataWrites==2);
}

int main(void){
 previewSubstitution();
 deletes=renames=0;
 substitutions();
 RestoreTarget saved;
 Folder dir={-9,472};
 assert(inspectDestination(dir,&saved)==noErr);
 assert(checkDestination(&saved)==noErr);
 locks=0x80;assert(checkDestination(&saved)==wPrErr);
 locks=0x8000;assert(checkDestination(&saved)==wPrErr);
 assert(checkLocation(&saved,0)==noErr);
 locks=0;
 receiptError=noErr;assert(checkDestination(&saved)==PackageFolder);
 receiptError=permErr;assert(checkDestination(&saved)==permErr);
 receiptError=fnfErr;
 volumeError=nsvErr;assert(checkDestination(&saved)==nsvErr);
 volumeError=noErr;
 folderError=dirNFErr;assert(checkDestination(&saved)==dirNFErr);
 folderError=noErr;
 ++volumeDate;assert(checkDestination(&saved)==ChangedFolder);--volumeDate;
 ++folderDate;assert(checkDestination(&saved)==ChangedFolder);--folderDate;
 ++parent;assert(checkDestination(&saved)==ChangedFolder);--parent;
 leaf="Projects 2";assert(checkDestination(&saved)==ChangedFolder);
 leaf="projects";assert(checkDestination(&saved)==ChangedFolder);
 leaf="Projects";assert(checkDestination(&saved)==noErr);
 puts("Archive destination passed parcel substitutions, locks, receipts, lookup errors, moves and reused IDs.");
}

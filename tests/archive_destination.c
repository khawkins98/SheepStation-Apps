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
typedef struct {struct {uint32_t ioDrCrDat;long ioDrParID,ioDrDirID;} dirInfo;struct {long ioDirID;} hFileInfo;int dir;} CInfoPBRec;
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
 (void)file;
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

int main(void){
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
 puts("Archive destination passed locks, receipts, lookup errors, moves and reused IDs.");
}

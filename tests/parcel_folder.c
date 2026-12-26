/* In-memory File Manager. Exercise the same streamed Parcel and folder
   operations as the app, including final rename and nested empty folders. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef short OSErr;
typedef long LONGINT;
typedef unsigned char Str255[256];
typedef struct {short vol;long id;} Folder;
typedef struct {short vRefNum;long parID;Str255 name;} FSSpec;
typedef struct {struct {short ioVRefNum;uint32_t ioVCrDate;uint16_t ioVAtrb;} volumeParam;} HParamBlockRec;
typedef struct {
 long ioDirID;
 uint32_t ioFlCrDat,ioFlMdDat,ioFlLgLen,ioFlRLgLen;
 struct {uint32_t fdType,fdCreator;uint16_t fdFlags;} ioFlFndrInfo;
} HFileInfo;
typedef struct {struct {uint32_t ioDrCrDat;long ioDrParID,ioDrDirID;} dirInfo;HFileInfo hFileInfo;int dir;} CInfoPBRec;
enum {noErr=0,fnfErr=-43,wPrErr=-44,paramErr=-50,dupFNErr=-48,ioErr=-36,smSystemScript=0,
      fsRdPerm=1,fsWrPerm=2,false=0,true=1,PackTree=100,InspectTree,RestoreTree};
static struct {
 FSSpec path;
 CInfoPBRec pb;
 unsigned char bytes[2][9000];
 long pos[2];
} disk[64];
static int last=1;
static void LabPString(unsigned char *s,const char *name){s[0]=strlen(name);memcpy(s+1,name,s[0]);}
/* Minimal MacRoman collation for the case and accent fixtures. */
static int folded(int ch,int cs,int ds){
 if(!cs&&ch>='A'&&ch<='Z')ch+='a'-'A';
 return !ds&&ch==0x8e?'e':ch;
}
static int EqualString(unsigned char *a,unsigned char *b,int cs,int ds){
 if(a[0]!=b[0])return 0;
 for(int i=1;i<=a[0];i++)if(folded(a[i],cs,ds)!=folded(b[i],cs,ds))return 0;
 return 1;
}
static int lookup(long parent,unsigned char *name){
 for(int i=2;i<=last;i++)if(parent==disk[i].path.parID&&EqualString(name,disk[i].path.name,false,true))return i;
 return 0;
}
static int add(long parent,const char *name,int dir){
 int i=++last;assert(i<64);
 disk[i].path=(FSSpec){1,parent,{0}};
 LabPString(disk[i].path.name,name);
 disk[i].pb.dir=dir;
 disk[i].pb.dirInfo.ioDrDirID=disk[i].pb.hFileInfo.ioDirID=i;
 disk[i].pb.dirInfo.ioDrParID=parent;
 return i;
}
static OSErr catalog(short volume,long parent,Str255 name,short index,CInfoPBRec *pb){
 assert(volume==1);
 int id=0;
 if(index==-1)id=parent;
 else if(!index)id=lookup(parent,name);
 else for(int i=2;i<=last;i++)if(disk[i].path.parID==parent&&!--index){id=i;memcpy(name,disk[id].path.name,disk[id].path.name[0]+1);break;}
 if(!id)return fnfErr;
 if(index==-1)memcpy(name,disk[id].path.name,disk[id].path.name[0]+1);
 *pb=disk[id].pb;return 0;
}
static int is_directory(const CInfoPBRec *pb){return pb->dir;}
static OSErr fileInfo(FSSpec *s,CInfoPBRec *pb){return catalog(1,s->parID,s->name,0,pb);}
static OSErr PBHGetVInfoSync(HParamBlockRec *v){(void)v;return 0;}
static OSErr PBSetCatInfoSync(CInfoPBRec *pb){(void)pb;return 0;}
static OSErr FSpDelete(FSSpec *s){disk[lookup(s->parID,s->name)].path.parID=-1;return 0;}
static OSErr FSpRename(FSSpec *s,unsigned char *name){
 if(lookup(s->parID,name))return dupFNErr;
 int id=lookup(s->parID,s->name);assert(id);
 memcpy(disk[id].path.name,name,name[0]+1);return 0;
}
static OSErr create(FSSpec *s,long *id){
 if(lookup(s->parID,s->name))return dupFNErr;
 int i=add(s->parID,"",id!=NULL);disk[i].path=*s;
 if(id)*id=i;
 return 0;
}
#define FSpDirCreate(s,script,id) create(s,id)
#define FSpCreate(s,creator,type,script) create(s,NULL)
#define TickCount() ((unsigned long)last)
static OSErr openFork(FSSpec *s,int fork,int perm,short *ref){
 (void)perm;
 int id=lookup(s->parID,s->name);if(!id)return fnfErr;
 disk[id].pos[fork]=0;*ref=2*id+fork;return 0;
}
#define FSpOpenDF(s,perm,ref) openFork(s,0,perm,ref)
static OSErr closeRef(short *ref,OSErr err){*ref=0;return err;}
static OSErr readExact(short ref,void *buf,LONGINT n){
 int i=ref/2,f=ref%2;long *pos=&disk[i].pos[f];
 assert(*pos+n<=9000);memcpy(buf,disk[i].bytes[f]+*pos,n);*pos+=n;return 0;
}
static OSErr writeExact(short ref,const void *buf,LONGINT n){
 int i=ref/2,f=ref%2;long *pos=&disk[i].pos[f];
 assert(*pos+n<=9000);memcpy(disk[i].bytes[f]+*pos,buf,n);*pos+=n;
 if(f)disk[i].pb.hFileInfo.ioFlRLgLen=*pos;else disk[i].pb.hFileInfo.ioFlLgLen=*pos;
 return 0;
}
#define PARCEL_FILE_MANAGER_DOUBLE
#define PARCEL_PREVIEW
#include "../kit/SheepKit/Parcel.h"
static RestoreTarget target;
static Folder input;
static int treeMode;
#include "../apps/SheepArchive/Folder.h"

static OSErr run(int mode){
 treeMode=mode;
 OSErr e=treeBegin(mode);
 while(!e&&slot<tree.count)e=treeStep();
 if(piece.active)parcelEnd(&piece,e);
 return e?e:finishTree();
}
static int find(int parent,const char *s){
 Str255 name;LabPString(name,s);return lookup(parent,name);
}
int main(void){
 int root=add(1,"Disk",1),source=add(root,"Notes",1),sub=add(source,"Sub",1);
 add(sub,"Empty",1);
 add(sub,"cafe",1);add(sub,"caf\216",1);
 int file=add(sub,"Letter",0);
 writeExact(file*2,"Hi",2);writeExact(file*2+1,"Icon",4);
 input=(Folder){1,source};
 assert(!inspectDestination((Folder){1,sub},&target));
 assert(run(PackTree)==InsideSource);
 int out=add(root,"Out",1);
 assert(!inspectDestination((Folder){1,out},&target));
 /* Moving Sub after inventory must stop the pack before a byte from
    its new location is included in an Incomplete folder. */
 treeMode=PackTree;
 assert(!treeBegin(PackTree));
 while(slot<5)assert(!treeStep());
 disk[sub].path.parID=root;disk[sub].pb.dirInfo.ioDrParID=root;
 int before=last;
 assert(treeStep()!=noErr&&!piece.active&&last==before);
 disk[sub].path.parID=source;disk[sub].pb.dirInfo.ioDrParID=source;
 /* Substituting another Letter with the same size and timestamp
    cannot be hidden by swapping the original back before finishTree. */
 assert(!treeBegin(PackTree));
 while(slot<5)assert(!treeStep());
 disk[file].pb.hFileInfo.ioDirID++;
 before=last;
 assert(treeStep()==SourceChanged&&!piece.active&&last==before);
 disk[file].pb.hFileInfo.ioDirID--;
 assert(!run(PackTree));
 int packed=find(out,"Notes Packed");assert(packed);
 assert(run(PackTree)==dupFNErr);
 input.id=packed;
 assert(!run(InspectTree)&&tree.count==6);
 int part=find(packed,"Piece 005.shp");assert(part);
 disk[part].bytes[0][96]^=1;
 assert(run(RestoreTree)==BadDigest&&!find(out,"Notes"));
 disk[part].bytes[0][96]^=1;
 assert(!run(InspectTree));
 assert(!run(RestoreTree));
 int restored=find(out,"Notes");assert(restored);
 int nested=find(restored,"Sub");assert(nested&&find(nested,"Empty"));
 int plain=find(nested,"cafe"),accent=find(nested,"caf\216");
 assert(plain&&accent&&plain!=accent);
 int copy=find(nested,"Letter");assert(copy);
 assert(!memcmp(disk[copy].bytes[0],"Hi",2)&&!memcmp(disk[copy].bytes[1],"Icon",4));
 assert(run(RestoreTree)==dupFNErr);
 disk[part].path.parID=-1;
 assert(run(InspectTree)==fnfErr);
 LabPString(tree.nodes[4].name,"Cafe");
 treeHash(&tree,tree.hash);assert(validateTree(&tree)==BadParcel);
 LabPString(tree.nodes[4].name,"Other");
 treeHash(&tree,tree.hash);assert(!validateTree(&tree));
 tree.nodes[1].parent=1;
 assert(validateTree(&tree)==BadDigest);
 treeHash(&tree,tree.hash);assert(validateTree(&tree)==BadParcel);
 tree.nodes[1].parent=0;tree.nodes[2].name[1]=':';
 treeHash(&tree,tree.hash);assert(validateTree(&tree)==BadParcel);
 puts("Folder archive passed hierarchy, both forks, collisions, damage, missing parts and invalid index.");
}

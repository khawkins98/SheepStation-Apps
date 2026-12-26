#pragma once
#include "FolderIndex.h"

static TreeIndex tree,readBack;
static RestoreTarget treeSource;
static Folder stage;
static FSSpec stagePath,output;
static Parcel piece;
static int slot;
static char stageName[32];
typedef struct {long id;uint32_t date,data,resource;} Witness;
static Witness original[TreeLimit],written[TreeLimit],parts[TreeLimit];

static FSSpec treePath(Folder parent,const unsigned char *name){
 FSSpec s={0};s.vRefNum=parent.vol;s.parID=parent.id;
 memcpy(s.name,name,name[0]+1);return s;
}
static FSSpec partPath(Folder folder,int i){
 Str255 name;char s[32];
 if(i)sprintf(s,"Piece %03d.shp",i);else strcpy(s,"Folder Index");
 LabPString(name,s);return treePath(folder,name);
}
static OSErr treeIndexIO(Folder folder,TreeIndex *t,int writing){
 FSSpec path=partPath(folder,0);
 short ref=0;OSErr e;
 if(writing){
  e=FSpCreate(&path,'ShA1','ShIx',smSystemScript);
  if(!e)e=FSpOpenDF(&path,fsWrPerm,&ref);
  if(!e)e=writeExact(ref,t,sizeof *t);
 }else{
  CInfoPBRec pb;e=fileInfo(&path,&pb);
  if(!e&&(is_directory(&pb)||pb.hFileInfo.ioFlLgLen!=sizeof *t||pb.hFileInfo.ioFlRLgLen))e=BadParcel;
  if(!e)e=FSpOpenDF(&path,fsRdPerm,&ref);
  if(!e)e=readExact(ref,t,sizeof *t);
 }
 e=closeRef(&ref,e);
 return e?e:validateTree(t);
}
static OSErr checkParts(Folder folder){
 int count=1;
 for(int i=1;i<tree.count;i++)if(!tree.nodes[i].dir)count++;
 Str255 name;CInfoPBRec pb;
 OSErr e=catalog(folder.vol,folder.id,name,count+1,&pb);
 if(!e)return BadParcel;
 return e==fnfErr?0:e;
}
static int changed(Witness a,Witness b){
 return a.id!=b.id||a.date!=b.date||a.data!=b.data||a.resource!=b.resource;
}
static Witness observe(CInfoPBRec *pb){
 HFileInfo *f=&pb->hFileInfo;
 return is_directory(pb)?(Witness){pb->dirInfo.ioDrDirID,0,0,0}:
        (Witness){f->ioDirID,f->ioFlMdDat,f->ioFlLgLen,f->ioFlRLgLen};
}
/* Repeat the full enumeration before publication. Missing files, new
   children, moves and changed catalog order all abort the pack. */
static OSErr inventory(int again){
 int next=1;
 original[0].id=input.id;
 if(!again){
  memset(&tree,0,sizeof tree);memcpy(tree.magic,"SHEEPT01",8);
  tree.nodes[0].dir=1;
  if(!validLeaf(treeSource.name))return BadParcel;
  memcpy(tree.nodes[0].name,treeSource.name,treeSource.name[0]+1);
 }
 for(int i=0;i<next;i++)if(tree.nodes[i].dir){
  for(int j=1;;j++){
   CInfoPBRec pb;Str255 name;
   OSErr e=catalog(input.vol,original[i].id,name,j,&pb);
   if(e==fnfErr)break;
   if(e)return e;
   if(next>=TreeLimit)return TooLarge;
   if(!validLeaf(name))return BadParcel;
   TreeNode *n=tree.nodes+next;Witness w=observe(&pb);
   if(again){
    if(next>=tree.count||n->parent!=i||n->dir!=!!is_directory(&pb)||
       memcmp(n->name,name,name[0]+1)||changed(original[next],w))return SourceChanged;
   }else{
    n->parent=i;n->dir=!!is_directory(&pb);
    memcpy(n->name,name,name[0]+1);original[next]=w;
   }
   next++;
  }
 }
 if(again)return next==tree.count?0:SourceChanged;
 tree.count=next;treeHash(&tree,tree.hash);return validateTree(&tree);
}
static OSErr outsideSource(void){
 Folder f=target.folder;
 if(f.vol!=input.vol)return 0;
 for(int i=0;i<256;i++){
  if(f.id==input.id)return InsideSource;
  if(f.id==2)return 0;
  Str255 name;CInfoPBRec pb;
  OSErr e=catalog(f.vol,f.id,name,-1,&pb);if(e)return e;
  f.id=pb.dirInfo.ioDrParID;
 }
 return ChangedFolder;
}
static OSErr treeBegin(int id){
 stage.id=0;slot=1;
 OSErr e;
 if(id==RestoreTree){
  e=checkLocation(&treeSource,0);
  if(!e)e=treeIndexIO(input,&readBack,0);
  if(!e&&memcmp(&tree,&readBack,sizeof tree))e=SourceChanged;
 }else{
  e=inspectLocation(input,&treeSource,0);
  if(!e)e=id==PackTree?inventory(0):treeIndexIO(input,&tree,0);
 }
 if(!e&&id!=PackTree)e=checkParts(input);
 if(e||id==InspectTree)return e;
 e=checkDestination(&target);if(!e)e=outsideSource();if(e)return e;
 output=treePath(target.folder,tree.nodes[0].name);
 if(id==PackTree){
  int len=output.name[0]>24?24:output.name[0];
  memcpy(output.name+1+len," Packed",7);output.name[0]=len+7;
 }
 CInfoPBRec pb;e=fileInfo(&output,&pb);
 if(e!=fnfErr)return e?e:dupFNErr;
 Str255 name;sprintf(stageName,"Incomplete %08lx",TickCount());
 LabPString(name,stageName);stagePath=treePath(target.folder,name);
 if(!EqualString(name,output.name,false,false)){
  LONGINT created;
  e=FSpDirCreate(&stagePath,smSystemScript,&created);
  if(!e){stage=(Folder){target.folder.vol,created};written[0].id=created;}
  return e;
 }
 return dupFNErr;
}
static Folder nodeParent(int i){
 return (Folder){stage.vol,written[tree.nodes[i].parent].id};
}
/* A directory ID survives a move. Resolve each inventoried child
   under its expected parent before reading it or writing through it. */
static OSErr checkParents(int i,short volume,const Witness *nodes){
 while(i){
  int parent=tree.nodes[i].parent;
  Folder dir={volume,nodes[parent].id};
  FSSpec path=treePath(dir,tree.nodes[i].name);
  OSErr e=checkStage((Folder){volume,nodes[i].id},dir,&path);
  if(e)return e;
  i=parent;
 }
 return 0;
}
static OSErr guardTree(void){
 OSErr e=checkLocation(&treeSource,0);
 if(!e&&stage.id)e=checkDestination(&target);
 if(!e&&stage.id)e=checkStage(stage,target.folder,&stagePath);
 if(!e&&slot<tree.count){
  int parent=tree.nodes[slot].parent;
  if(treeMode==RestoreTree)e=checkParents(parent,stage.vol,written);
  if(treeMode==PackTree&&checkParents(parent,input.vol,original))e=SourceChanged;
 }
 return e;
}
static OSErr treeStep(void){
 OSErr e=guardTree();if(e)return e;
 int packing=treeMode==PackTree,restoring=treeMode==RestoreTree;
 TreeNode *n=tree.nodes+slot;
 if(n->dir){
  if(restoring){
   FSSpec path=treePath(nodeParent(slot),n->name);LONGINT id;
   e=FSpDirCreate(&path,smSystemScript,&id);if(e)return e;
   written[slot].id=id;
  }
 }else{
  if(!piece.active){
   Folder src={input.vol,original[n->parent].id};
   FSSpec path=packing?treePath(src,n->name):partPath(input,slot);
   if(packing){
    CInfoPBRec pb;e=fileInfo(&path,&pb);
    if(e)return e;
    if(is_directory(&pb)||changed(original[slot],observe(&pb)))return SourceChanged;
   }
   FSSpec part=partPath(stage,slot);
   e=parcelStartNamed(&piece,packing?PackOne:restoring?ExtractOne:CheckOne,
                 path,restoring?nodeParent(slot):stage,1,packing?part.name:NULL);
   if(e)return e;
   if(!packing){
    if(piece.original.hFileInfo.ioFlRLgLen||memcmp(n->name,piece.head+8,n->name[0]+1))return BadParcel;
    parts[slot]=observe(&piece.original);
    piece.expected=n->hash;
   }
  }
  e=parcelStep(&piece);if(e||piece.active)return e;
  if(packing)memcpy(n->hash,piece.hash,32);
  else if(memcmp(n->hash,piece.hash,32))return BadDigest;
  if(treeMode==InspectTree){original[slot].data=piece.size[0];original[slot].resource=piece.size[1];}
  if(treeMode!=InspectTree){
   CInfoPBRec pb;e=fileInfo(&piece.target,&pb);if(e)return e;
   written[slot]=observe(&pb);
  }
 }
 slot++;return 0;
}
static OSErr finishTree(void){
 int packing=treeMode==PackTree;
 OSErr e=guardTree();if(e)return e;
 if(packing){
  e=inventory(1);if(e)return e;
  treeHash(&tree,tree.hash);
  e=treeIndexIO(stage,&tree,1);if(e)return e;
 }
 e=treeIndexIO(packing?stage:input,&readBack,0);if(e)return e;
 if(memcmp(&readBack,&tree,sizeof tree))return SourceChanged;
 if(!packing){
  e=checkParts(input);if(e)return e;
  for(int i=1;i<tree.count;i++)if(!tree.nodes[i].dir){
   FSSpec path=partPath(input,i);CInfoPBRec pb;
   e=fileInfo(&path,&pb);if(e)return e;
   if(is_directory(&pb)||changed(parts[i],observe(&pb)))return SourceChanged;
  }
 }
 if(!stage.id)return 0;
 int children[TreeLimit]={0};
 for(int i=1;i<tree.count;i++){
  TreeNode *n=tree.nodes+i;
  if(packing&&n->dir)continue;
  FSSpec path=packing?partPath(stage,i):treePath(nodeParent(i),n->name);
  CInfoPBRec pb;e=fileInfo(&path,&pb);if(e)return e;
  Witness now=observe(&pb);
  if(n->dir!=!!is_directory(&pb)||changed(written[i],now))return ChangedFolder;
  children[packing?0:n->parent]++;
 }
 if(packing)children[0]++;
 for(int i=0;i<tree.count;i++)if(tree.nodes[i].dir&&(!packing||!i)){
  CInfoPBRec pb;Str255 name;
  e=catalog(stage.vol,written[i].id,name,children[i]+1,&pb);
  if(e!=fnfErr)return e?e:ChangedFolder;
 }
 e=outsideSource();if(!e)e=guardTree();
 return e?e:FSpRename(&stagePath,output.name);
}

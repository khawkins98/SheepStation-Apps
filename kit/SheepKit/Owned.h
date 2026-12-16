#pragma once
#include "Destination.h"

/* A name can be reused between cooperative event-loop turns. Capture the
   containing directory and catalog ID while creating the file. If either
   disappears, leave the path alone, even on cancellation. */
typedef struct {RestoreTarget parent;long id;} OwnedFile;
static inline OSErr rememberFile(OwnedFile *owner,FSSpec *path){
 owner->id=0;
 Folder folder={path->vRefNum,path->parID};
 OSErr e=inspectLocation(folder,&owner->parent,0);
 CInfoPBRec pb;
 if(!e)e=fileInfo(path,&pb);
 if(e)return e;
 if(is_directory(&pb)||!pb.hFileInfo.ioDirID)return ChangedFolder;
 owner->id=pb.hFileInfo.ioDirID;
 return noErr;
}
static inline OSErr checkFileOwner(const OwnedFile *owner,FSSpec *path){
 if(!owner->id||owner->parent.folder.vol!=path->vRefNum||
    owner->parent.folder.id!=path->parID)return ChangedFolder;
 OSErr e=checkLocation(&owner->parent,0);
 CInfoPBRec pb;
 if(!e)e=fileInfo(path,&pb);
 if(e)return e;
 return !is_directory(&pb)&&pb.hFileInfo.ioDirID==owner->id?noErr:ChangedFolder;
}
static inline OSErr deleteOwned(const OwnedFile *owner,FSSpec *path){
 OSErr e=checkFileOwner(owner,path);
 return e?e:FSpDelete(path);
}
static inline OSErr renameOwned(const OwnedFile *owner,FSSpec *path,unsigned char *name){
 OSErr e=checkFileOwner(owner,path);
 return e?e:FSpRename(path,name);
}
static inline OSErr checkStage(Folder stage,Folder root,FSSpec *path){
 if(!stage.id||stage.vol!=root.vol||root.vol!=path->vRefNum||
    root.id!=path->parID)return ChangedFolder;
 CInfoPBRec pb;
 OSErr e=fileInfo(path,&pb);
 if(e)return e;
 return is_directory(&pb)&&pb.dirInfo.ioDrDirID==stage.id?noErr:ChangedFolder;
}

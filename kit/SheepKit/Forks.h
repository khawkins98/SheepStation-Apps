// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "LabSave.h"
typedef struct {short vol;long id;} Folder;
/* Adapted from SheepStation classic_software_copy.c. */
enum { kDirectoryAttribute=16,kHasBeenInited=256 };
static OSErr catalog(short volume, long parent, StringPtr name, short index, CInfoPBRec *info)
{
    memset(info, 0, sizeof *info);
    info->hFileInfo.ioVRefNum = volume;
    info->hFileInfo.ioNamePtr = name;
    info->hFileInfo.ioDirID = parent;
    info->hFileInfo.ioFDirIndex = index;
    return PBGetCatInfoSync(info);
}
static Boolean is_directory(const CInfoPBRec *info)
{
    return (info->hFileInfo.ioFlAttrib & kDirectoryAttribute) != 0;
}
static OSErr copy_finder_info(const CInfoPBRec *from, FSSpec *dest)
{
    CInfoPBRec to;
    OSErr err = catalog(dest->vRefNum, dest->parID, dest->name, 0, &to);
    if (err != noErr) return err;

    /* Clear kHasBeenInited so Classic Mac OS Finder registers BNDL/icons in
     * the Desktop DB and assigns fresh positions instead of preserving stale ones. */
    if (is_directory(from)) {
        to.dirInfo.ioDrUsrWds = from->dirInfo.ioDrUsrWds;
        to.dirInfo.ioDrUsrWds.frFlags &= (uint16_t)~kHasBeenInited;
        to.dirInfo.ioDrFndrInfo = from->dirInfo.ioDrFndrInfo;
        to.dirInfo.ioDrCrDat = from->dirInfo.ioDrCrDat;
        to.dirInfo.ioDrMdDat = from->dirInfo.ioDrMdDat;
    } else {
        to.hFileInfo.ioFlFndrInfo = from->hFileInfo.ioFlFndrInfo;
        to.hFileInfo.ioFlFndrInfo.fdFlags &= (uint16_t)~kHasBeenInited;
        to.hFileInfo.ioFlXFndrInfo = from->hFileInfo.ioFlXFndrInfo;
        to.hFileInfo.ioFlCrDat = from->hFileInfo.ioFlCrDat;
        to.hFileInfo.ioFlMdDat = from->hFileInfo.ioFlMdDat;
    }
    /* With a name supplied PBSetCatInfo expects the parent ID, while the
     * preceding lookup returned the item's ID in the same field. */
    to.hFileInfo.ioDirID = dest->parID;
    return PBSetCatInfoSync(&to);
}
static OSErr fileInfo(FSSpec *s,CInfoPBRec *pb){
 return catalog(s->vRefNum,s->parID,s->name,0,pb);
}
/* Only explicit user actions may create a folder. A file with the same
   name (including a Finder alias) is never followed or replaced. */
static OSErr childFolder(Folder base,const char *name,int create,Folder *out){
 FSSpec child={0};child.vRefNum=base.vol;child.parID=base.id;
 size_t n=strlen(name);if(!n||n>31||strchr(name,':'))return paramErr;
 child.name[0]=n;memcpy(child.name+1,name,n);
 LONGINT id=0;CInfoPBRec pb;
 OSErr e=fileInfo(&child,&pb);
 if(e==fnfErr&&create)e=FSpDirCreate(&child,smSystemScript,&id);
 else if(!e){
  if(!is_directory(&pb))return dupFNErr;
  id=pb.dirInfo.ioDrDirID;
 }
 if(!e)*out=(Folder){base.vol,id};
 return e;
}
static OSErr appFolder(Folder *dir){
 ProcessSerialNumber me={0,kCurrentProcess};ProcessInfoRec pi;FSSpec file;
 memset(&pi,0,sizeof pi);pi.processInfoLength=sizeof pi;pi.processAppSpec=&file;
 OSErr e=GetProcessInformation(&me,&pi);
 if(!e)*dir=(Folder){file.vRefNum,file.parID};
 return e;
}
static OSErr chooseFolderSpec(FSSpec *file,const char *label){
 NavDialogOptions options={0};LabReply reply={0};GrafPtr port;
 OSErr e=NavGetDefaultDialogOptions(&options);if(e)return e;
 options.dialogOptionFlags&=~kNavAllowMultipleFiles;LabPString(options.windowTitle,label);
 GetPort(&port);e=NavChooseFolder(NULL,&reply.api,&options,NULL,NULL,NULL);SetPort(port);
 if(e)return e;
 e=reply.api.validRecord?LabSelection(&reply,file):userCanceledErr;NavDisposeReply(&reply.api);
 return e;
}
static inline OSErr chooseFolder(Folder *dir,const char *label){
 FSSpec file;OSErr e=chooseFolderSpec(&file,label);
 if(!e){
  CInfoPBRec pb;e=fileInfo(&file,&pb);if(e)return e;
  if(!(pb.hFileInfo.ioFlAttrib&16))return dirNFErr;
  *dir=(Folder){file.vRefNum,pb.dirInfo.ioDrDirID};
 }
 return e;
}
static OSErr readExact(short ref,void *buf,LONGINT count){
 LONGINT n=count;OSErr e=FSRead(ref,&n,buf);return e?e:n==count?0:eofErr;
}
static OSErr writeExact(short ref,void *buf,LONGINT count){
 LONGINT n=count;OSErr e=FSWrite(ref,&n,buf);return e?e:n==count?0:ioErr;
}
static OSErr openFork(FSSpec *file,int rf,int perm,short *ref){
 return rf?FSpOpenRF(file,perm,ref):FSpOpenDF(file,perm,ref);
}
static OSErr closeRef(short *ref,OSErr e){
 if(*ref){OSErr c=FSClose(*ref);*ref=0;if(!e)e=c;}
 return e;
}
static int sameMetadata(CInfoPBRec *a,CInfoPBRec *b){
 FInfo *x=&a->hFileInfo.ioFlFndrInfo,*y=&b->hFileInfo.ioFlFndrInfo;
 return x->fdType==y->fdType&&x->fdCreator==y->fdCreator&&!((x->fdFlags^y->fdFlags)&0xfeff);
}

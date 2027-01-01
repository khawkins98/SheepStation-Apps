#pragma once
#include "Usage.h"
#include "Volume.h"
/* PBGetCatInfo enumerates alias files themselves. Resolving their targets
   here would double-count and could lead outside the selected folder. */
static int catalogItem(short volume,long parent,int index,UsageNode *item){
 /* Index -1 has a different meaning. Never wrap the signed catalog index. */
 if(index>32767)return -1;
 CInfoPBRec pb;Str255 name;
 memset(&pb,0,sizeof pb);
 HFileInfo *f=&pb.hFileInfo;
 f->ioVRefNum=volume;f->ioNamePtr=name;f->ioDirID=parent;f->ioFDirIndex=index;
 OSErr e=PBGetCatInfoSync(&pb);
 if(e)return e==fnfErr?0:-1;
 if(name[0]>=sizeof item->name)return -1;
 memcpy(item->name,name+1,name[0]);item->name[name[0]]=0;
 item->dir=(f->ioFlAttrib&16)!=0;
 if(item->dir)item->id=pb.dirInfo.ioDrDirID;
 else{
  item->id=f->ioDirID;item->modified=f->ioFlMdDat;
  usageLengths(item,f->ioFlLgLen,f->ioFlRLgLen);
 }
 return 1;
}

/* A vRefNum can change across mounts. Pair the root catalog ID with
   volume name and creation dates before comparing or revealing anything. */
static int catalogIdentity(Usage *s){
 HParamBlockRec vol={0};CInfoPBRec pb={0};Str255 disk,name;
 vol.volumeParam.ioNamePtr=disk;vol.volumeParam.ioVRefNum=s->volume;
 if(PBHGetVInfoSync(&vol)||sheepkit_is_ejected(&vol)||!disk[0]||disk[0]>63)return 0;
 pb.dirInfo.ioNamePtr=name;pb.dirInfo.ioVRefNum=s->volume;
 pb.dirInfo.ioDrDirID=s->items[0].id;pb.dirInfo.ioFDirIndex=-1;
 if(PBGetCatInfoSync(&pb)||name[0]>63)return 0;
 memcpy(s->disk,disk+1,disk[0]);s->disk[disk[0]]=0;
 memcpy(s->items[0].name,name+1,name[0]);s->items[0].name[name[0]]=0;
 s->volumeDate=vol.volumeParam.ioVCrDate;s->folderDate=pb.dirInfo.ioDrCrDat;
 return 1;
}

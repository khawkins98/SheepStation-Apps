#pragma once

/* A vRefNum can be reused after ejection. Keep a session-only witness for
   the chosen directory and require a new choice after a move or mismatch.
   Creation dates are a consistency check, not a way to distinguish clones. */
typedef struct {
 Folder folder;
 uint32_t volumeDate,folderDate;
 long parent;
 Str255 name;
} RestoreTarget;
enum { PackageFolder=-31883, ChangedFolder=-31884 };

static OSErr inspectLocation(Folder folder,RestoreTarget *out,int writing){
 HParamBlockRec volume={0};
 volume.volumeParam.ioVRefNum=folder.vol;
 OSErr e=PBHGetVInfoSync(&volume);
 if(e)return e;
 /* The HFS hardware and software lock bits cover optical and locked volumes.
    File Manager still checks per-folder access when Parcel creates its temp. */
 if(writing&&(volume.volumeParam.ioVAtrb&0x8080))return wPrErr;
 CInfoPBRec pb;
 e=catalog(folder.vol,folder.id,out->name,-1,&pb);
 if(e)return e;
 out->folder=folder;out->volumeDate=volume.volumeParam.ioVCrDate;
 out->folderDate=pb.dirInfo.ioDrCrDat;out->parent=pb.dirInfo.ioDrParID;

 if(!writing)return noErr;
 /* SheepPkg rotates the entire folder during an upgrade. Reject that
    directory even if the user can write to it. Never follow a receipt alias. */
 Str255 receipt;
 LabPString(receipt,"SheepPkg Receipt");
 e=catalog(folder.vol,folder.id,receipt,0,&pb);
 if(!e)return PackageFolder;
 return e==fnfErr?noErr:e;
}
static OSErr inspectDestination(Folder folder,RestoreTarget *out){
 return inspectLocation(folder,out,1);
}
static OSErr checkLocation(const RestoreTarget *saved,int writing){
 RestoreTarget now;
 OSErr e=inspectLocation(saved->folder,&now,writing);
 if(e)return e;
 if(saved->volumeDate!=now.volumeDate||saved->folderDate!=now.folderDate||
    saved->parent!=now.parent||saved->name[0]!=now.name[0]||
    memcmp(saved->name+1,now.name+1,now.name[0]))return ChangedFolder;
 return noErr;
}
static OSErr checkDestination(const RestoreTarget *saved){
 return checkLocation(saved,1);
}

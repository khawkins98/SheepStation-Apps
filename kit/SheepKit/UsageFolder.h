#pragma once
static OSErr usageFolder(FSSpec *file,long *id){
 if(file->name[0]>63)return paramErr;
 CInfoPBRec pb;memset(&pb,0,sizeof pb);
 pb.hFileInfo.ioVRefNum=file->vRefNum;pb.hFileInfo.ioDirID=file->parID;
 pb.hFileInfo.ioNamePtr=file->name;
 OSErr e=PBGetCatInfoSync(&pb);
 if(e)return e;
 if(!(pb.hFileInfo.ioFlAttrib&16))return dirNFErr;
 *id=pb.dirInfo.ioDrDirID;
 return noErr;
}

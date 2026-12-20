#pragma once


/* Absolute view choices survive replay from a different starting view. */
static const OSType forks[]={'both','data','rsrc'};
static const char *forkNames[]={"both","data","resource"};

static OSErr perform(OSType verb,FSSpec *folder){
 if(verb=='halt'){
  if(running){usageStop(&scan);finish();}
  return noErr;
 }
 if(verb=='rscn'||verb=='mapf'){
  if(running&&!(initialMap&&verb=='mapf'))return errAEEventNotHandled;
  if(verb=='mapf'){
   long id;Str255 canonical;
   if(!folder)return paramErr;
   OSErr e=usageFolder(folder,&id);
   if(e)return e;
   /* Navigation can supply an empty leaf for a root. Resolve the name by
      directory ID before replacing the current map. */
   CInfoPBRec pb={0};pb.dirInfo.ioNamePtr=canonical;
   pb.dirInfo.ioVRefNum=folder->vRefNum;pb.dirInfo.ioDrDirID=id;pb.dirInfo.ioFDirIndex=-1;
   e=PBGetCatInfoSync(&pb);
   if(e)return e;
   volume=folder->vRefNum;home=id;
   memcpy(rootName,canonical+1,canonical[0]);rootName[canonical[0]]=0;
  }else if(offline)return nsvErr;
  begin();return noErr;
 }
 /* Scripts may set the view while the new catalog is still arriving. The
    final list is computed once in finish(), regardless of the scan speed. */
 int keep=showing?scope:selected;
 if(verb=='name'||verb=='size')alphabetic=verb=='name';
 else{
  int next=0;
  while(next<3&&forks[next]!=verb)next++;
  if(next==3)return errAEEventNotHandled;
  mode=next;
 }
 showing=0;
 if(!running){list();selectNode(keep);}
 LabRefresh();return noErr;
}
static OSErr commitView(OSType verb,FSSpec *folder){
 OSErr e=recordCommand(verb,folder,perform);
 if(e){snprintf(notice,sizeof notice,"Disk command failed (%d). Check the current map.",e);LabRefresh();}
 return e;
}

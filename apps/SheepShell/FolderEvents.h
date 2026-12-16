/* Version 1 read-only direct-child report. No path strings or commands cross
   this interface. A missing direct parameter uses the shell's current folder.
   Refuse the entire result on errors or >256 children: never claim a partial
   catalog is complete. Signed Classic lengths cannot establish >2 GiB sizes. */
static pascal OSErr folderReport(const AppleEvent *event,AppleEvent *reply,long ref){
 (void)ref;
 short volume;int32_t directory;FSSpec folder;DescType type;Size bytes;
 OSErr e=AEGetParamPtr((AppleEvent*)event,'----',typeFSS,&type,(Ptr)&folder,sizeof folder,&bytes);
 if(e==errAEDescNotFound)e=ShellFolder(&volume,&directory);
 else if(!e){
  if(type!=typeFSS||bytes!=sizeof folder||folder.name[0]>63)return paramErr;
  CInfoPBRec pb;memset(&pb,0,sizeof pb);
  pb.hFileInfo.ioVRefNum=folder.vRefNum;pb.hFileInfo.ioDirID=folder.parID;
  pb.hFileInfo.ioNamePtr=folder.name;
  e=PBGetCatInfoSync(&pb);
  if(!e&&!(pb.hFileInfo.ioFlAttrib&16))e=dirNFErr;
  if(!e){volume=folder.vRefNum;directory=pb.dirInfo.ioDrDirID;}
 }
 if(e)return e;
 AEDescList list={typeNull,NULL};e=AECreateList(NULL,0,false,&list);
 for(short index=1;!e&&index<=257;index++){
  CInfoPBRec pb;Str255 name;memset(&pb,0,sizeof pb);name[0]=0;
  pb.hFileInfo.ioNamePtr=name;pb.hFileInfo.ioVRefNum=volume;
  pb.hFileInfo.ioDirID=directory;pb.hFileInfo.ioFDirIndex=index;
  e=PBGetCatInfoSync(&pb);
  if(e==fnfErr){e=0;break;}
  if(e)break;
  if(index==257){e=-32010;break;}
  if(name[0]>63){e=paramErr;break;}
  FSSpec file;memset(&file,0,sizeof file);file.vRefNum=volume;file.parID=directory;
  memcpy(file.name,name,name[0]+1);
  Boolean isFolder=(pb.hFileInfo.ioFlAttrib&16)!=0;
  int32_t data=isFolder?0:pb.hFileInfo.ioFlLgLen;
  int32_t resource=isFolder?0:pb.hFileInfo.ioFlRLgLen;
  Boolean known=isFolder||(data>=0&&resource>=0&&data!=0x7fffffff&&resource!=0x7fffffff);
  if(!known)data=resource=-1;
  AEDesc record={typeNull,NULL};e=AECreateList(NULL,0,true,&record);
  if(!e)e=AEPutParamPtr(&record,'file',typeFSS,&file,sizeof file);
  if(!e)e=AEPutParamPtr(&record,'pnam',typeChar,name+1,name[0]);
  if(!e)e=AEPutParamPtr(&record,'isdr',typeBoolean,&isFolder,sizeof isFolder);
  if(!e)e=AEPutParamPtr(&record,'dbyt',typeSInt32,&data,sizeof data);
  if(!e)e=AEPutParamPtr(&record,'rbyt',typeSInt32,&resource,sizeof resource);
  if(!e)e=AEPutParamPtr(&record,'know',typeBoolean,&known,sizeof known);
  if(!e)e=AEPutDesc(&list,0,&record);
  AEDisposeDesc(&record);
 }
 int32_t version=1;
 if(!e)e=AEPutParamPtr(reply,'vers',typeSInt32,&version,sizeof version);
 if(!e)e=AEPutParamDesc(reply,'----',&list);
 AEDisposeDesc(&list);return e;
}

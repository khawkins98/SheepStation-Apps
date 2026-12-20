#pragma once
static OSErr receiveTree(const AppleEvent *event){
 Size n=0,actual=0;DescType type;
 OSErr e=AESizeOfParam((AppleEvent*)event,keyDirectObject,&type,&n);
 if(e||type!='SDU1'||n<=0||n>SnapshotMax)return paramErr;
 unsigned char *data=malloc(n);
 Usage *tree=malloc(sizeof *tree);
 if(!data||!tree)e=memFullErr;
 if(!e)e=AEGetParamPtr((AppleEvent*)event,keyDirectObject,'SDU1',&type,(Ptr)data,n,&actual);
 if(!e&&(actual!=n||!unpackUsage(tree,data,n)))e=paramErr;
 if(!e)adoptTree(tree,0);
 free(tree);free(data);return e;
}
static pascal OSErr investigation(const AppleEvent *event,AppleEvent *reply,long id){
 /* A launch by SheepShell may immediately supply the map. Only the automatic
    startup scan can be superseded without an explicit cancellation. */
 if(running&&!initialMap&&(id=='scan'||id=='show'))return errAEEventNotHandled;
 if(id=='show')return receiveTree(event);
 FSSpec f;char text[192];
 OSErr e=noErr;
 if(id=='scan'||id=='diff'||id=='mapf'){
  e=recordFile(event,&f);if(e)return e;
 }
 if(id=='scan'){
  long folder;e=usageFolder(&f,&folder);if(e)return e;
  volume=f.vRefNum;home=folder;begin();
  /* Script requests return the measured result in one reply. The UI path
     remains cooperative and cancellable between catalog batches. */
  while(!scan.state)usageStep(&scan,catalogItem,64);
  finish();usageText(&scan,text,sizeof text);
 }else if(id=='diff'){
  if(running)return errAEEventNotHandled;
  e=importFile(&f,1);if(e)return e;
  changeSummary(text,sizeof text);
 }else if(id=='bigg'){
  if(running||offline||!completeUsage(&scan)||!scan.largest)return paramErr;
  showing=0;scope=nodes[scan.largest].parent;list();selectNode(scan.largest);
  /* A slow Finder can select the file but time out confirming it. Preserve
     the Apple Event error instead of inferring success from translated UI. */
  e=revealSelected();if(e)return e;
  snprintf(text,sizeof text,"%s",nodes[selected].name);
 }else{
  if(id!='stat'){
   e=perform(id,id=='mapf'?&f:NULL);
   if(e)return e;
  }
  snprintf(text,sizeof text,"%s / %s / %s / %d entries",
           running?"Scanning":offline?"Snapshot":scan.state,forkNames[mode],
           alphabetic?"name":"size",size-1);
 }
 return recordResult(reply,text);
}
static const OSType verbs[]={'show','scan','diff','bigg','mapf','rscn','halt','both','data','rsrc','name','size','stat'};

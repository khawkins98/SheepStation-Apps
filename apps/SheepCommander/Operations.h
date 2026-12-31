#pragma once
/* Live File Manager lookup catches case and accent equivalents the exact
   comparison listing deliberately keeps separate. Never replace a file. */
static FSSpec named(Folder dir,const char *name){
 FSSpec f={0};f.vRefNum=dir.vol;f.parID=dir.id;
 f.name[0]=strlen(name);memcpy(f.name+1,name,f.name[0]);return f;
}
static OSErr checkTarget(Folder dir,const char *name){
 FSSpec f=named(dir,name);CInfoPBRec pb;
 OSErr e=fileInfo(&f,&pb);
 return e==fnfErr?noErr:e?e:dupFNErr;
}
static void nameMode(int id){
 naming=id;
 for(int i=LeftPane;i<=CancelCopy;i++)LabVisible(i,!id);
 LabVisible(ConfirmName,!!id);LabVisible(CancelName,!!id);
 if(!id)EditEnd();
 buttons();
}
static void beginName(int id){
 Pane *p=panes+side;
 if(task.active||naming||!p->parent||(id==RenameItem&&(!p->count||p->group.count)))return;
 if(!EditBegin(165,15,W-375,31)){
  strcpy(message,"Cannot open the name field. Close other applications and retry.");LabRefresh();return;
 }
 LabTitle(ConfirmName,id==NewFolder?"Create":"Rename");
 if(id==RenameItem){
  EditSet(p->rows[p->sel].name);EditMenu(4);
 }
 EditFocus(1);message[0]=0;nameMode(id);
}
static void finishName(void){
 Pane *p=panes+side;char leaf[32];strcpy(leaf,EditRead());
 if(!legalName(leaf)){
  strcpy(message,"Use 1 to 31 characters. Avoid colons and leading or trailing spaces.");LabRefresh();return;
 }
 if(!currentPane(p)){
  strcpy(message,"Folder changed. Cancel and choose the folder again.");LabRefresh();return;
 }
 Entry *v=p->rows+p->sel;
 if(naming==RenameItem&&!strcmp(leaf,v->name)){nameMode(0);return;}
 OSErr e=checkTarget(p->dir,leaf);
 if(!e){
  FSSpec dest=named(p->dir,leaf);
  if(naming==NewFolder){
   LONGINT id;e=FSpDirCreate(&dest,smSystemScript,&id);
  }else{
   FSSpec from=named(p->dir,v->name);
   CInfoPBRec pb;
   int same=v->dir?(!fileInfo(&from,&pb)&&is_directory(&pb)&&pb.dirInfo.ioDrDirID==v->dir):
                    unchanged(v,from);
   if(!same){
    strcpy(message,"Item changed. Cancel, refresh and select it again.");LabRefresh();return;
   }
   e=FSpRename(&from,dest.name);
  }
 }
 if(e){
  if(e==dupFNErr)strcpy(message,"Name in use. Choose a different name.");
  else snprintf(message,sizeof message,"Cannot save name (%d). Check folder access or cancel and refresh.",e);
  LabRefresh();return;
 }
 int created=naming==NewFolder;
 refresh();Entry *found=findEntry(p->rows,p->count,leaf);
 if(found){
  p->sel=found-p->rows;single(&p->group,p->sel);
  p->top=p->sel>=Page?p->sel-Page+1:0;
 }
 snprintf(message,sizeof message,"%s %s%s",created?"Created":"Renamed to",leaf,
          found?".":". Outside the visible list. Check in Finder.");
 nameMode(0);
}

/* No rescan until the group stops. That keeps the selected catalog snapshots
   stable between cooperative transfers. A failure leaves earlier files intact. */
static OSErr nextFile(void){
 Pane *p=panes+side;
 while(batchNext<p->count&&!p->group.mark[batchNext])batchNext++;
 p->sel=batchNext++;
 if(p->sel<p->top||p->sel>=p->top+Page)p->top=p->sel>=Page?p->sel-Page+1:0;
 Entry *v=p->rows+p->sel;
 FSSpec from=named(p->dir,v->name);
 if(!unchanged(v,from))return Different;
 snprintf(message,sizeof message,"Copying %d of %d   %s",batchDone+1,p->group.count,v->name);
 return startTransfer(&task,from,panes[1-side].dir,1);
}
static void advanceBatch(OSErr e){
 Pane *p=panes+side;
 if(!e&&++batchDone<p->group.count){
  e=nextFile();
  if(!e){buttons();return;}
 }
 if(!e)snprintf(message,sizeof message,"Copied and verified %d files. Both folders refreshed.",batchDone);
 else{
  const char *why=task.cleanup?"Check for a partial file":e==userCanceledErr?"Canceled":
   e==ChangedFolder?"Choose both folders again":e==dupFNErr?"Name in use":e==Different?"Source changed":e==dskFulErr?"Disk full":"Check folder access";
  snprintf(message,sizeof message,"%d of %d copied. %s (%d) at %.31s.",batchDone,p->group.count,why,e,p->rows[p->sel].name);
 }
 batching=0;
 if(e!=ChangedFolder)refresh();
 buttons();
}
static void beginBatch(void){
 Pane *p=panes+side,*other=panes+1-side;
 if(sameFolder()||other->err)return;
 for(int i=0;i<p->count;i++)if(p->group.mark[i]){
  Entry *v=p->rows+i;
  OSErr e=checkTarget(other->dir,v->name);
  if(e||!unchanged(v,named(p->dir,v->name))){
   snprintf(message,sizeof message,"Nothing copied. %.31s %s",v->name,
       e==dupFNErr?"already exists. Rename or deselect it.":"needs a refresh. Check both folders.");
   LabRefresh();return;
  }
 }
 batching=copying=1;batchNext=batchDone=0;
 OSErr e=nextFile();
 if(e)advanceBatch(e);else buttons();
}

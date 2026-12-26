#include "LabKit.h"
#include "Family.h"
#include "Selection.h"
#include "Transfer.h"
#include "Destination.h"
#include "Comparison.h"
#include <stdlib.h>
#include "Edit.h"
#include "Actions.h"
enum {LeftPane=1,RightPane,Parent,Refresh,CopyOne,CompareOne,CancelCopy,ScrollLeft,ScrollRight,NewFolder,RenameItem,ConfirmName,CancelName};
static short W=756,H=480;
static int Page,span;
static LabPalette inspector;
typedef struct {Folder dir;RestoreTarget location;long parent;char title[256];Entry rows[Limit];int count,sel,top,err;Group group;} Pane;
static Pane panes[2];static int side,copying,naming,batching,batchNext,batchDone;
static Transfer task;static char message[180];
static int alphabet(const void *a,const void *b){return strcmp(((Entry*)a)->name,((Entry*)b)->name);}
static void readDetails(Entry *v,CInfoPBRec *pb){
 HFileInfo *f=&pb->hFileInfo;
 v->d=f->ioFlLgLen;v->r=f->ioFlRLgLen;
 v->file=f->ioDirID;v->modified=f->ioFlMdDat;
 v->type=f->ioFlFndrInfo.fdType;v->creator=f->ioFlFndrInfo.fdCreator;
 v->flags=f->ioFlFndrInfo.fdFlags;
}
static void invalidatePeer(Pane *p){
 /* A collision is a fact about a particular destination. Opening either
    folder invalidates it, including on the side that was not rescanned. */
 Pane *other=p==panes?panes+1:panes;
 for(int k=0;k<other->count;k++)other->rows[k].check=Unchecked;
}
static void listPane(Pane *p){
 Str255 name;CInfoPBRec pb;
 single(&p->group,0);
 p->count=p->top=p->sel=0;p->title[0]=0;p->parent=0;
 p->err=inspectLocation(p->dir,&p->location,0);if(p->err)return;
 p->parent=p->location.parent;
 memcpy(p->title,p->location.name+1,p->location.name[0]);p->title[p->location.name[0]]=0;
 for(int k=1;k<=Limit+1;k++){
  OSErr e=catalog(p->dir.vol,p->dir.id,name,k,&pb);
  if(e){if(e!=fnfErr)p->err=e;break;}
  if(k>Limit||name[0]>63){p->err=1;break;}
  Entry *v=&p->rows[p->count++];memset(v,0,sizeof *v);memcpy(v->name,name+1,name[0]);
  if(is_directory(&pb))v->dir=pb.dirInfo.ioDrDirID;
  else readDetails(v,&pb);
 }
 qsort(p->rows,p->count,sizeof(Entry),alphabet);
}
static void readPane(Pane *p){
 invalidatePeer(p);listPane(p);
}
static void refresh(void){
 for(int s=0;s<2;s++){
  Pane *p=panes+s;char name[64]="";
  if(p->count)strcpy(name,p->rows[p->sel].name);
  readPane(p);
  Entry *keep=findEntry(p->rows,p->count,name);
  if(keep)p->sel=keep-p->rows;
  single(&p->group,p->sel);
  if(p->sel>=Page)p->top=p->sel-Page+1;
 }
}
static Entry *otherEntry(int side,const char *name){
 Pane *p=panes+1-side;
 return findEntry(p->rows,p->count,name);
}
static Comparison resultFor(int side,Entry *v){
 return comparison(v,otherEntry(side,v->name),panes[1-side].err);
}
static int sameFolder(void){
 return panes[0].dir.vol==panes[1].dir.vol&&panes[0].dir.id==panes[1].dir.id;
}
static int currentPane(const Pane *p){
 return p->parent&&!checkLocation(&p->location,0);
}
static OSErr checkTarget(Folder,const char *);
static void syncPanes(void){
 Pane *p=panes+side,*other=panes+1-side;
 Entry *a=p->count?p->rows+p->sel:NULL;
 Entry *b=a?otherEntry(side,a->name):NULL;
 if(naming)return;
 if(!task.active&&a&&!a->dir&&!b&&!other->err&&!p->group.count&&
    checkTarget(other->dir,a->name)==dupFNErr)a->check=NameTaken;
 LabEnable(NewFolder,!task.active&&p->parent);
 LabEnable(RenameItem,!task.active&&a&&!p->group.count);
 int file=!task.active&&!sameFolder()&&a&&!a->dir;
 LabEnable(Parent,!task.active&&p->parent>1);
 LabEnable(CopyOne,file&&(p->group.count?!other->err:comparison(a,b,other->err)==OnlyHere));
 LabEnable(CompareOne,file&&!p->group.count&&b&&!b->dir&&a->d==b->d&&a->r==b->r);
 for(int i=0;i<2;i++){
  Pane *p=panes+i;
  LabRange(ScrollLeft+i,p->top,p->count>Page?p->count-Page:0);
 }
 LabPaletteRefresh(&inspector);LabRefresh();
}
enum { RowsY=96, RowH=17, PanelH=46 };

static void rightText(int x,int y,const char *s){
 label(x-TextWidth((Ptr)s,0,strlen(s)),y,s);
}

/* Small catalog symbols, independent of the Desktop database. Never
   open a listed file or its resource fork to paint a row. */
static void symbol(int x,int y,int folder){
 if(folder){
  boxFill(x+1,y+2,7,3,FamilyGrid);
  boxFill(x+2,y+3,5,2,FamilyBlue);
  boxFill(x,y+4,16,11,FamilyGrid);
  boxFill(x+1,y+5,14,9,0x6799ba);
  boxFill(x+1,y+5,13,8,FamilyBlue);
  boxFill(x+1,y+5,14,1,0xe4f6ff);
  boxFill(x+1,y+6,1,8,0xc0e2f5);
 }else{
  boxFill(x+2,y,9,16,FamilyGrid);
  for(int j=1;j<=3;j++)boxFill(x+10+j,y+j,1,16-j,FamilyGrid);
  boxFill(x+3,y+1,7,14,paper);
  boxFill(x+10,y+4,3,11,paper);
  boxFill(x+3,y+6,8,1,shade);
  boxFill(x+3,y+8,8,1,shade);
  boxFill(x+3,y+10,6,1,shade);
 }
}
static void drawPane(int s,Entry *peer){
 Pane *p=panes+s;
 int x=12+s*(span+8),w=span-16;
 int data=x+w-126,res=x+w-60,result=x+w-52;
 char buf[64];
 LabFieldFrame(x,51,span,RowsY-51+Page*RowH,s==side&&!task.active);
 boxFill(x,RowsY,w,Page*RowH,paper);
 boxFill(x,51,span,25,s==side?FamilySky:FamilyNight);
 font(10,bold,s==side?paper:FamilyBlue);
 label(x+7,68,s==side?"Source":"Destination");
 int icon=x+(s==side?55:79);
 symbol(icon,55,1);
 int start=icon+20;
 font(11,bold,paper);clipped(start,68,x+span-78-start,p->title);
 sprintf(buf,"%d%s",p->count,p->err?" partial":p->count==1?" item":" items");
 font(10,0,paper);rightText(x+span-7,68,buf);
 boxFill(x,76,span,20,FamilyMist);
 font(10,bold,ink);
 label(x+24,90,"Name");rightText(data,90,"Data");
 rightText(res,90,"Resource");label(result,90,"Result");
 for(int j=0;j<Page&&j+p->top<p->count;j++){
  int i=j+p->top,y=RowsY+RowH*j;
  Entry *v=p->rows+i;
  int sel=side==s&&(p->group.count?p->group.mark[i]:i==p->sel);
  Comparison c=resultFor(s,v);
  unsigned long fg=sel?labSelection(1):ink;
  boxFill(x,y,w,RowH,sel?labSelection(0):j%2?0xf0f4f7:paper);
  /* The peer marker follows the exact name, never the other pane's cursor. */
  if(v==peer)boxFill(x,y,3,RowH,FamilySky);
  symbol(x+5,y,v->dir);
  font(10,v->dir?bold:0,fg);
  clipped(x+24,y+12,data-x-88,v->name);
  font(9,0,sel?fg:muted);
  if(v->dir)rightText(data,y+12,"Folder >");
  else{
   sprintf(buf,"%lu",v->d);rightText(data,y+12,buf);
   sprintf(buf,"%lu",v->r);rightText(res,y+12,buf);
  }
  unsigned long tint=c==CheckedEqual?FamilySage:
    c==Unchecked||c==BothFolders?muted:FamilyRust;
  font(10,0,sel?fg:tint);
  label(result,y+12,comparisonLabel(c));
 }
 if(!p->count){font(11,0,muted);label(x+14,RowsY+26,p->err?"Folder unavailable":"Empty folder");}
}

/* Each fork has its own scale, shared by left and right. Length alone
   cannot earn a byte match. A data failure stops before resource checks. */
static const char *forkStatus(Comparison c,int resource,int equal){
 switch(c){
  case CheckedEqual:case InfoMismatch:return "Bytes match";
  case DataMismatch:return resource?"Unchecked":"Bytes differ";
  case ResourceMismatch:return resource?"Bytes differ":"Bytes match";
  default:return equal?"Same size":"Size differs";
 }
}
static const char *decision(Entry *a,Comparison c){
 static char prompt[144];
 Pane *p=panes+side;
 if(naming)return naming==NewFolder?"Create a folder in the source pane. Return creates it. Escape cancels.":
   "Rename the selected item. Return saves the name. Escape cancels.";
 if(p->group.count){
  if(task.active)snprintf(prompt,sizeof prompt,"Copying %d of %d. Stop keeps completed files.",batchDone+1,p->group.count);
  else if(sameFolder()||panes[1-side].err)return "Choose a different destination with a complete listing.";
  else snprintf(prompt,sizeof prompt,"%d files selected. Command-K copies the group. Command-click to add or remove a file.",p->group.count);
  return prompt;
 }
 if(task.active)return copying?"Copying and verifying. Stop cancels the copy.":"Verifying both forks and Finder details. Stop cancels the check.";
 if(sameFolder())return "Both panes show the same folder. Choose a different folder to copy or verify.";
 if(!a)return "Choose a source folder with Left or Right, then select a file.";
 if(a->dir)return "Return opens this folder. Copy and Verify work on individual files.";
 switch(c){
  case CheckedEqual:return "Verified at last check. Both forks, type, creator and Finder flags matched.";
  case DataMismatch:return "Data bytes differed at last check. Resource bytes were not checked.";
  case ResourceMismatch:return "Resource bytes differed at last check. Data bytes matched.";
  case InfoMismatch:return "Both forks matched at last check. Finder details differed.";
  case LengthMismatch:return "Name in use. Verify requires equal fork sizes. Copy never replaces files.";
  case KindMismatch:return "A folder has this name at the destination. Copy never replaces it.";
  case NameTaken:return "Name in use. Choose another destination or refresh after renaming in Finder.";
  case OnlyHere:return "Copy (Command-K) checks the destination name first. Existing files are kept.";
  case OffList:return "Destination list incomplete. Copy is disabled and no exact match is visible to verify.";
  default:return "Only sizes match so far. Verify (Command-V) checks bytes and Finder details.";
 }
}

#include "Inspector.h"
static void drawCmd(void){
 Pane *p=panes+side;
 Entry *a=p->count?p->rows+p->sel:NULL;
 Entry *b=a?otherEntry(side,a->name):NULL;
 Comparison c=a?comparison(a,b,panes[1-side].err):Unchecked;
 int y=H-PanelH;
 boxFill(0,0,W,H,LabSurface());
 if(naming){
  font(12,bold,LabText());label(15,29,naming==NewFolder?"New folder name":"Rename to");
  LabFieldFrame(161,13,W-367,22,1);
 }else familyBar(W,W==624?154:190,"SheepCommander",side?"Right to left":"Left to right");
 drawPane(0,b);drawPane(1,b);
 font(10,bold,LabText());
 clipped(13,y+13,W-26,(char *)decision(a,c));
 familyRule(0,H-26,W);
 font(10,0,LabText());
 clipped(13,H-11,W-160,*message?message:"Select a name to compare it with the opposite folder.");
 rightText(W-13,H-11,naming?"Return or Escape":"Tab switches panes");
}
static void buttons(void){
 if(naming){
  for(int i=1;i<=RenameItem;i++)LabEnable(i,0);
  LabPaletteRefresh(&inspector);LabRefresh();return;
 }
 for(int i=1;i<=ScrollRight;i++)
  if(i!=Parent&&i!=CopyOne&&i!=CompareOne)LabEnable(i,i==CancelCopy?task.active:!task.active);
 syncPanes();
}
static int unchanged(Entry *v,FSSpec file){
 CInfoPBRec pb;Entry now={0};
 if(fileInfo(&file,&pb)||is_directory(&pb))return 0;
 readDetails(&now,&pb);
 return sameSnapshot(v,&now);
}
#include "Operations.h"
static void done(OSErr e){
 if(batching){advanceBatch(e);return;}
 Entry *a=&panes[side].rows[panes[side].sel];
 Entry *b=otherEntry(side,a->name);
 if(!copying&&(e==noErr||e==Different)){
  if(!b||!unchanged(a,task.source)||!unchanged(b,task.target)){
   refresh();strcpy(message,"Folder contents changed. Select the file and verify again.");
  }else{
   /* Transfer reports Different on a failed byte comparison in phases
      2 and 3. Phase 4 is the final identity and Finder metadata check. */
   Comparison result=!e?CheckedEqual:task.phase==2?DataMismatch:
                     task.phase==3?ResourceMismatch:InfoMismatch;
   if(result==InfoMismatch&&sameDetails(a,b)){
    refresh();strcpy(message,"The file changed during verification. Please try again.");
   }else{
    a->check=b->check=result;
    snprintf(message,sizeof message,"%s   /   %s",a->name,comparisonLabel(result));
   }
  }
 }else if(copying&&!e){
  Entry source=*a;
  refresh();
  a=&panes[side].rows[panes[side].sel];b=otherEntry(side,source.name);
  if(panes[side].count&&sameSnapshot(&source,a)&&b&&!b->dir&&b->file==task.tempID&&
     a->d==b->d&&a->r==b->r&&sameDetails(a,b)){
   a->check=b->check=CheckedEqual;
   strcpy(message,"Copied and verified both forks and Finder details.");
  }else strcpy(message,"Copy completed. Refresh and verify the current listing.");
 }else if(task.cleanup==ChangedFolder){
  strcpy(message,"Destination changed. Check the original folder for a partial copy.");
 }else if(task.cleanup){
  refresh();snprintf(message,sizeof message,"Cleanup error %d. Check the destination for a partial copy.",task.cleanup);
 }else if(e==ChangedFolder)strcpy(message,"Folder changed. Choose both folders again before retrying.");
 else if(e==userCanceledErr)strcpy(message,copying?"Copy canceled. No file published.":"Verification canceled.");
 else if(copying&&(e==wPrErr||e==vLckdErr))
  strcpy(message,"Destination disk is locked. Choose a writable folder.");
 else if(copying&&e==dupFNErr){
  /* The File Manager can equate names that the exact-name list does not. */
  CInfoPBRec existing;
  if(!fileInfo(&task.target,&existing)){
   a->check=NameTaken;
   strcpy(message,"Copy stopped. Existing file preserved.");
  }else strcpy(message,"Copy stopped. Refresh the folders and try again.");
 }
 else{
  refresh();
  if(e==Different||e==eofErr)strcpy(message,"File changed or copy failed verification. Check both folders.");
  else snprintf(message,sizeof message,"File Manager error %d. Check both folders.",e);
 }
 buttons();
}
#include "Events.h"
#include "Guard.h"
static OSErr transferTurn(int cancel){
 return continueTransfer(&task,currentPane(panes+side),currentPane(panes+1-side),cancel);
}
static unsigned idle(void){
 static int prepared;
 if(!prepared){prepared=1;prepareInspector();}
 recordIdle();
 if(!task.active)return 30;
 OSErr e=transferTurn(0);
 if(!task.active){done(e);return 30;}
 sprintf(message,"%s %s fork     %lu KiB processed",task.phase>=2?"Checking":"Copying",task.phase&1?"resource":"data",(unsigned long)(task.bytes/1024));
 LabInvalidate(12,H-26,W-24,25);return 1;
}
static int canEdit(int id){
 return naming?EditAvailable(id):!task.active&&id==FieldSelect&&panes[side].count;
}
static void command(int id){
 if(naming){
  if(id==ConfirmName)finishName();
  else if(id==CancelName){message[0]=0;nameMode(0);}
  else if(id>=FieldCut&&id<=FieldClear)EditCommand(id);
  return;
 }
 if(task.active){if(id==CancelCopy)done(transferTurn(1));return;}
 if(id==CancelCopy||id==ConfirmName||id==CancelName)return;
 if(id==NewFolder||id==RenameItem){beginName(id);return;}
 if(id==FieldSelect){
  Pane *p=panes+side;single(&p->group,p->sel);
  for(int i=0;i<p->count;i++)if(!p->rows[i].dir){
   if(!p->group.count)p->sel=p->group.anchor=i;
   p->group.mark[i]=1;p->group.count++;
  }
  if(p->group.count==1)single(&p->group,p->sel);
  p->top=p->sel>=Page?p->sel-Page+1:0;
  message[0]=0;syncPanes();return;
 }
 if((id==CopyOne||id==CompareOne)&&(!currentPane(panes)||!currentPane(panes+1))){
  strcpy(message,"Folder changed. Choose both folders again before retrying.");LabRefresh();return;
 }
 if(id==CopyOne&&panes[side].group.count){beginBatch();return;}
 if(id==CompareOne&&panes[side].group.count)return;
 if(id==ScrollLeft||id==ScrollRight){
  side=id-ScrollLeft;Pane *p=panes+side;
  p->top=LabValue(id);
  if(p->group.count){syncPanes();return;}
  if(p->sel<p->top)p->sel=p->top;
  if(p->sel>=p->top+Page)p->sel=p->top+Page-1;
  single(&p->group,p->sel);message[0]=0;syncPanes();return;
 }
 if(id==LeftPane||id==RightPane){
  int s=id-1;FSSpec file;OSErr e=chooseFolderSpec(&file,s?"Choose right folder":"Choose left folder");
  if(e){sprintf(message,"Folder unchanged (%d).",e);LabRefresh();return;}
  paneCommand(s?'rfol':'lfol',&file);return;
 }else if(id==Refresh){paneCommand('rfsh',NULL);return;}
 else{
  Pane *p=panes+side;
  if(id==Parent){if(p->parent>1){p->dir.id=p->parent;readPane(p);}message[0]=0;}
  else if(p->count){
   Entry *v=&p->rows[p->sel];
   if(v->dir){strcpy(message,"Select one file to copy or verify. Return opens this folder.");LabRefresh();return;}
   if(sameFolder()){
    strcpy(message,"Both panes show the same folder. Choose a different folder first.");LabRefresh();return;
   }
   if(id==CopyOne&&resultFor(side,v)!=OnlyHere)return;
   if(id==CompareOne){
    Entry *b=otherEntry(side,v->name);
    if(!b||b->dir||resultFor(side,v)==LengthMismatch){
     strcpy(message,"Select two files with the same name and fork lengths.");LabRefresh();return;
    }
    v->check=b->check=Unchecked;
   }
   FSSpec f=named(p->dir,v->name);
   if(!unchanged(v,f)){
    strcpy(message,"Source changed. Refresh and select the file again.");LabRefresh();return;
   }
   copying=id==CopyOne;OSErr e=startTransfer(&task,f,panes[1-side].dir,copying);
   if(e){done(e);return;}
   strcpy(message,copying?"Starting copy...":"Starting verification...");
   buttons();
  }
 }
 syncPanes();
}
static void key(int c){
 if(naming){
  if(c==13||c==3)command(ConfirmName);
  else if(c==27)command(CancelName);
  else EditType(c);
  return;
 }
 if(c==27){command(CancelCopy);return;}if(task.active)return;
 if(c==9||c==28||c==29){
  int next=c==9?!side:c==29;
  if(next!=side)paneCommand(next?'rght':'left',NULL);
  return;
 }
 if(c==8){command(Parent);return;}
 Pane *p=panes+side;if(!p->count)return;
 if(c==30||c==31){
  int row=p->sel+(c==30?-1:1);
  if(row>=0&&row<p->count)p->sel=selectFile(&p->group,p->rows,p->sel,row,LabModifiers()&shiftKey,0);
 }
 if(c==13&&p->rows[p->sel].dir){p->dir.id=p->rows[p->sel].dir;readPane(p);}
 if(p->sel<p->top)p->top=p->sel;
 if(p->sel>=p->top+Page)p->top=p->sel-Page+1;
 message[0]=0;syncPanes();
}
static void click(Point pt){
 if(naming){EditClick(pt);return;}
 if(task.active||pt.v<51||pt.v>=RowsY+Page*RowH)return;
 int s=pt.h>=12+span+8,x=12+s*(span+8);
 if(pt.h<x||pt.h>=x+span)return;
 Pane *p=panes+s;
 if(pt.v<RowsY){paneCommand(s?'rght':'left',NULL);return;}
 if(pt.v>=RowsY){
  int i=(pt.v-RowsY)/RowH+p->top;
  if(i>=p->count)return;
  p->sel=selectFile(&p->group,p->rows,p->sel,i,LabModifiers()&shiftKey,LabModifiers()&cmdKey);
 }
 side=s;message[0]=0;syncPanes();
}
int main(void){
 static const LabItem menu[]={{"Left Folder...",'L',LeftPane},{"Right Folder...",'R',RightPane},{"New Folder...",'N',NewFolder},{"Rename...",'M',RenameItem},{"Copy Files",'K',CopyOne},{"Verify File",'V',CompareOne},{"Refresh",'U',Refresh},{"Stop",'.',CancelCopy},{"Quit",'Q',LabQuit},{NULL,0,0}};
 if(!LabBeginSized("SheepCommander",&W,&H,624,408,menu))return 1;
 Page=(H-PanelH-RowsY-6)/RowH;span=(W-32)/2;
 for(int i=0;i<2;i++)if(!LabScroll(ScrollLeft+i,12+i*(span+8)+span-16,RowsY,Page*RowH,Page))return 1;
 Folder base;if(appFolder(&base))return 1;
 for(int s=0;s<2;s++){
  Str255 name;CInfoPBRec pb;LabPString(name,s?"Right":"Left");panes[s].dir=base;
  if(!catalog(base.vol,base.id,name,0,&pb)&&is_directory(&pb))panes[s].dir.id=pb.dirInfo.ioDrDirID;
 }
 const char *titles[]={"Left...","Right...","Up","Refresh","Copy","Verify","Stop"};
 for(int i=0;i<7;i++)if(!LabButton(i+1,titles[i],W==624?154+i*66:190+i*80,12,W==624?62:74))return 1;
 if(!LabButton(ConfirmName,"Create",W-194,12,84)||!LabButton(CancelName,"Cancel",W-100,12,84)||
    !EditCommands(canEdit))return 1;
 LabVisible(ConfirmName,0);LabVisible(CancelName,0);
 refresh();buttons();strcpy(message,"Command-J shows or hides the comparison.");
 if(recordBegin('CmD1',verbs,sizeof verbs/sizeof verbs[0],paneEvent))
  strcpy(message,"Apple Events unavailable. Recording disabled.");
 LabRun((LabActions){drawCmd,command,click,key,idle});recordEnd();
 if(task.active)transferTurn(1);
 return 0;
}

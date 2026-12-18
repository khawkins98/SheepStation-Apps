#include "LabKit.h"
#include "Family.h"
#include "Selection.h"
#include "Transfer.h"
#include "Comparison.h"
#include <stdlib.h>
enum {LeftPane=1,RightPane,Parent,Refresh,CopyOne,CompareOne,CancelCopy,ScrollLeft,ScrollRight,Limit=512};
static short W=756,H=480;
static int Page,span;
typedef struct {Folder dir;long parent;char title[256];Entry rows[Limit];int count,sel,top,err;} Pane;
static Pane panes[2];static int side,copying;
static Transfer task;static char message[180];
static int alphabet(const void *a,const void *b){return strcmp(((Entry*)a)->name,((Entry*)b)->name);}
static void readDetails(Entry *v,CInfoPBRec *pb){
 HFileInfo *f=&pb->hFileInfo;
 v->d=f->ioFlLgLen;v->r=f->ioFlRLgLen;
 v->file=f->ioDirID;v->modified=f->ioFlMdDat;
 v->type=f->ioFlFndrInfo.fdType;v->creator=f->ioFlFndrInfo.fdCreator;
 v->flags=f->ioFlFndrInfo.fdFlags;
}
static void readPane(Pane *p){
 Str255 name;CInfoPBRec pb;
 p->count=p->top=p->sel=0;p->title[0]=0;p->parent=0;
 p->err=catalog(p->dir.vol,p->dir.id,name,-1,&pb);if(p->err)return;
 p->parent=pb.dirInfo.ioDrParID;memcpy(p->title,name+1,name[0]);p->title[name[0]]=0;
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
static void refresh(void){
 for(int s=0;s<2;s++){
  Pane *p=panes+s;char name[64]="";
  if(p->count)strcpy(name,p->rows[p->sel].name);
  readPane(p);
  Entry *keep=findEntry(p->rows,p->count,name);
  if(keep)p->sel=keep-p->rows;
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
static const char *explanation(Comparison c){
 switch(c){
  case CheckedEqual:return "Verified both forks, type, creator and Finder flags at last check.";
  case DataMismatch:return "Data bytes differed at last check.";
  case ResourceMismatch:return "Resource bytes differed at last check.";
  case InfoMismatch:return "Both forks matched, but Finder details differed.";
  case LengthMismatch:return "The data or resource fork lengths differ.";
  case KindMismatch:return "A folder and a file share this name.";
  case BothFolders:return "Return opens this folder. Contents have not been compared.";
  case OnlyHere:return "No exact match. Copy never replaces an existing file.";
  case OffList:return "The other list is partial. No match visible.";
  default:return "Fork lengths match. Press Command-V to compare the bytes and Finder details.";
 }
}
static int sameFolder(void){
 return panes[0].dir.vol==panes[1].dir.vol&&panes[0].dir.id==panes[1].dir.id;
}
static void syncPanes(void){
 Pane *p=panes+side,*other=panes+1-side;
 Entry *a=p->count?p->rows+p->sel:NULL;
 Entry *b=a?otherEntry(side,a->name):NULL;
 int file=!task.active&&!sameFolder()&&a&&!a->dir;
 LabEnable(Parent,!task.active&&p->parent>1);
 LabEnable(CopyOne,file&&!b&&!other->err);
 LabEnable(CompareOne,file&&b&&!b->dir&&a->d==b->d&&a->r==b->r);
 for(int i=0;i<2;i++){
  Pane *p=panes+i;
  LabRange(ScrollLeft+i,p->top,p->count>Page?p->count-Page:0);
 }
 LabRefresh();
}
static void drawCmd(void){
 unsigned long fg=LabText();char buf[120];
 boxFill(0,0,W,H,LabSurface());
 familyBar(W,W==624?154:190,"SheepCommander",side?"Right to left":"Left to right");
 for(int s=0;s<2;s++){
  Pane *p=panes+s;int x=12+s*(span+8),w=span-16;
  bevel(x-1,50,span+2,53+Page*20,paper,1);
  boxFill(x,51,span,28,s==side?FamilySky:FamilyNight);
  font(12,bold,paper);clipped(x+9,70,span-105,p->title);
  sprintf(buf,"%d%s",p->count,p->err?" partial":" items");
  font(10,0,paper);label(x+span-84,69,buf);
  boxFill(x,79,span,23,FamilyMist);font(10,bold,ink);
  label(x+8,95,"Name");label(x+w-186,95,"Data");
  label(x+w-119,95,"Resource");label(x+w-49,95,"Result");
  for(int j=0;j<Page&&j+p->top<p->count;j++){
   int i=j+p->top,y=102+20*j;Entry *v=p->rows+i;
   int sel=i==p->sel&&side==s;
   Comparison result=resultFor(s,v);
   boxFill(x,y,w,20,sel?labSelection(0):j%2?0xeff4f7:paper);
   font(10,v->dir?bold:0,sel?labSelection(1):ink);clipped(x+7,y+14,w-212,v->name);
   font(9,0,sel?labSelection(1):muted);
   if(v->dir)label(x+w-184,y+14,"Folder >");
   else{number(x+w-132,y+14,v->d);number(x+w-57,y+14,v->r);}
   unsigned long tint=result==CheckedEqual?FamilySage:
     result==Unchecked||result==BothFolders?muted:FamilyRust;
   font(10,0,sel?labSelection(1):tint);
   label(x+w-49,y+14,comparisonLabel(result));
  }
  if(!p->count){font(11,0,muted);label(x+14,131,p->err?"Folder unavailable":"Empty folder");}
 }
 Pane *p=panes+side;
 font(11,bold,fg);clipped(14,H-63,W-28,*message?message:p->count?p->rows[p->sel].name:"Select a file.");
 font(10,0,fg);
 const char *hint=p->count?explanation(resultFor(side,p->rows+p->sel)):"Choose Left or Right to open a folder.";
 if(task.active)hint="Stop cancels the current transfer.";
 else if(sameFolder())hint="Copy and Verify need two different folders.";
 else if(p->count&&p->rows[p->sel].dir)hint="Return opens the selected folder.";
 label(14,H-41,hint);
 Pane *dest=panes+1-side;
 if(sameFolder())
  strcpy(buf,"Same folder. Choose a different destination.");
 else snprintf(buf,sizeof buf,"Destination    %.63s",dest->title);
 familyRule(0,H-31,W);
 font(10,bold,fg);clipped(14,H-11,W-164,buf);
 font(10,0,fg);label(W-136,H-11,"Tab switches panes");
}
static void buttons(void){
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
static void done(OSErr e){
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
 }else if(task.cleanup){
  refresh();snprintf(message,sizeof message,"Cleanup error %d. Check the destination for a partial copy.",task.cleanup);
 }else if(e==userCanceledErr)strcpy(message,copying?"Copy canceled. No file published.":"Verification canceled.");
 else if(copying&&(e==wPrErr||e==vLckdErr))
  strcpy(message,"Destination disk is locked. Choose a writable folder.");
 else if(e==dupFNErr)strcpy(message,"Name already in use. Existing file preserved.");
 else{
  refresh();
  if(e==Different||e==eofErr)strcpy(message,"File changed or copy failed verification. Check both folders.");
  else snprintf(message,sizeof message,"File Manager error %d. Check both folders.",e);
 }
 buttons();
}
#include "Events.h"
static unsigned idle(void){
 recordIdle();
 if(!task.active)return 30;
 OSErr e=stepTransfer(&task);
 if(!task.active){done(e);return 30;}
 sprintf(message,"%s %s fork     %lu KiB processed",task.phase>=2?"Checking":"Copying",task.phase&1?"resource":"data",(unsigned long)(task.bytes/1024));
 LabInvalidate(12,H-78,W-24,20);return 1;
}
static void command(int id){
 if(task.active){if(id==CancelCopy)done(finishTransfer(&task,userCanceledErr));return;}
 if(id==CancelCopy)return;
 if(id==ScrollLeft||id==ScrollRight){
  side=id-ScrollLeft;Pane *p=panes+side;
  p->top=LabValue(id);
  if(p->sel<p->top)p->sel=p->top;
  if(p->sel>=p->top+Page)p->sel=p->top+Page-1;
  message[0]=0;syncPanes();return;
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
   Pane *other=panes+1-side;
   if(sameFolder()){
    strcpy(message,"Both panes show the same folder. Choose a different folder first.");LabRefresh();return;
   }
   if(id==CopyOne&&(other->err||otherEntry(side,v->name)))return;
   if(id==CompareOne){
    Entry *b=otherEntry(side,v->name);
    if(!b||b->dir||resultFor(side,v)==LengthMismatch){
     strcpy(message,"Select two files with the same name and fork lengths.");LabRefresh();return;
    }
    v->check=b->check=Unchecked;
   }
   FSSpec f={0};f.vRefNum=p->dir.vol;f.parID=p->dir.id;f.name[0]=strlen(v->name);memcpy(f.name+1,v->name,strlen(v->name));
   copying=id==CopyOne;OSErr e=startTransfer(&task,f,panes[1-side].dir,copying);
   if(e){done(e);return;}
   buttons();
  }
 }
 syncPanes();
}
static void key(int c){
 if(c==27){command(CancelCopy);return;}if(task.active)return;
 if(c==9||c==28||c==29){
  int next=c==9?!side:c==29;
  if(next!=side)paneCommand(next?'rght':'left',NULL);
  return;
 }
 if(c==8){command(Parent);return;}
 Pane *p=panes+side;if(!p->count)return;
 if(c==30&&p->sel)p->sel--;
 if(c==31&&p->sel+1<p->count)p->sel++;
 if(c==13&&p->rows[p->sel].dir){p->dir.id=p->rows[p->sel].dir;readPane(p);}
 if(p->sel<p->top)p->top=p->sel;
 if(p->sel>=p->top+Page)p->top=p->sel-Page+1;
 message[0]=0;syncPanes();
}
static void click(Point pt){
 if(task.active||pt.v<51||pt.v>=102+Page*20)return;
 int s=pt.h>=12+span+8,x=12+s*(span+8);
 if(pt.h<x||pt.h>=x+span)return;
 Pane *p=panes+s;
 if(pt.v<102){paneCommand(s?'rght':'left',NULL);return;}
 if(pt.v>=102){
  int i=(pt.v-102)/20+p->top;
  if(i>=p->count)return;
  p->sel=i;
 }
 side=s;message[0]=0;syncPanes();
}
int main(void){
 static const LabItem menu[]={{"Left Folder...",'L',LeftPane},{"Right Folder...",'R',RightPane},{"Copy File",'K',CopyOne},{"Verify File",'V',CompareOne},{"Refresh",'U',Refresh},{"Stop",'.',CancelCopy},{"Quit",'Q',LabQuit},{NULL,0,0}};
 if(!LabBeginSized("SheepCommander",&W,&H,624,408,menu))return 1;
 Page=(H-184)/20;span=(W-32)/2;
 for(int i=0;i<2;i++)if(!LabScroll(ScrollLeft+i,12+i*(span+8)+span-16,102,Page*20,Page))return 1;
 Folder base;if(appFolder(&base))return 1;
 for(int s=0;s<2;s++){
  Str255 name;CInfoPBRec pb;LabPString(name,s?"Right":"Left");panes[s].dir=base;
  if(!catalog(base.vol,base.id,name,0,&pb)&&is_directory(&pb))panes[s].dir.id=pb.dirInfo.ioDrDirID;
 }
 const char *titles[]={"Left...","Right...","Up","Refresh","Copy","Verify","Stop"};
 for(int i=0;i<7;i++)if(!LabButton(i+1,titles[i],W==624?154+i*66:190+i*80,12,W==624?62:74))return 1;
 refresh();buttons();strcpy(message,"Choose the left and right folders, then select a file.");
 if(recordBegin('CmD1',verbs,sizeof verbs/sizeof verbs[0],paneEvent))
  strcpy(message,"Apple Events unavailable. Recording disabled.");
 LabRun((LabActions){drawCmd,command,click,key,idle});recordEnd();
 if(task.active)finishTransfer(&task,userCanceledErr);
 return 0;
}

#include "Selection.h"
#include "LabKit.h"
#include "Platinum.h"
#include "LabSave.h"
#include <stdio.h>
#include <stdlib.h>
enum { Refresh=1,Pause,Order,Export,Scroll,Limit=128 };
enum { MaxPage=11 };
static int Page=MaxPage;
static short W=700,H=430;
typedef struct {ProcessSerialNumber psn;char name[256];unsigned long size,free,active,signature;} Row;
static Row rows[Limit];
static int count,top,paused,bySize,skipped,capped;
static OSErr error;
static unsigned long samples,stamp,duration,next;
static char notice[140];
static int compare(const void *a,const void *b){
 const Row *x=a,*y=b;
 if(bySize&&x->size!=y->size)return x->size>y->size?-1:1;
 return strcmp(x->name,y->name);
}
static void sortRows(void){
 qsort(rows,count,sizeof(Row),compare);
 if(top>count-Page)top=count>Page?count-Page:0;
 LabRange(Scroll,top,count>Page?count-Page:0);
}
#ifdef LIVE_MONITOR
#include "Changes.h"
#include "Inspect.h"
#endif
static void arrange(void){
 sortRows();
#ifdef LIVE_MONITOR
 revealSelection(selectedIndex());
#endif
 LabRefresh();
}
static void sample(void){
#ifdef LIVE_MONITOR
 static Row old[MaxPage];
 int visible=count-top<Page?count-top:Page;
 unsigned long scale=largestPartition(rows,count);
 if(visible)memcpy(old,rows+top,visible*sizeof(Row));
#endif
 ProcessSerialNumber psn={0,kNoProcess};unsigned long start=TickCount();
 count=skipped=capped=0;error=0;
 /* Process Manager enumeration is bounded. An exiting app can disappear between
    calls: keep the successful rows and expose the skipped count. Reported free
    bytes may exceed the reported partition on this OS: do not subtract them
    to invent used RAM. Active time is cumulative, not a CPU percentage. */
 for(int attempts=0;attempts<=Limit;attempts++){
  OSErr e=GetNextProcess(&psn);
  if(e){if(e!=procNotFound)error=e;break;}
  if(attempts==Limit){capped=1;break;}
  ProcessInfoRec pi;Str255 name;memset(&pi,0,sizeof pi);name[0]=0;
  pi.processInfoLength=sizeof pi;pi.processName=name;
  e=GetProcessInformation(&psn,&pi);
  if(e){skipped++;continue;}
  Row *r=rows+count++;r->psn=psn;
  memcpy(r->name,name+1,name[0]);r->name[name[0]]=0;
  r->size=pi.processSize;r->free=pi.processFreeMem;
  r->active=pi.processActiveTime;r->signature=pi.processSignature;
 }
 stamp=TickCount();duration=stamp-start;next=stamp+60;samples++;
#ifdef LIVE_MONITOR
 sortRows();
 if(samples==1){
  ProcessSerialNumber me;
  if(!GetCurrentProcess(&me)){
   selected=(MonitorID){me.highLongOfPSN,me.lowLongOfPSN};
   tracked=1;revealSelection(selectedIndex());
  }
 }
 followSample();
 if(samples==1)LabRefresh();
 else refreshReadings(old,visible,scale);
#else
 arrange();
#endif
}
#ifdef LIVE_MONITOR
#include "Family.h"
static void draw(void){
 char b[160];unsigned long largest=largestPartition(rows,count),fg=LabText();
 boxFill(0,0,W,H,LabSurface());
 familyBar(W,W-430,"SheepMonitor",paused?"Paused":"Live / 1 second");
 sprintf(b,"%d processes    /    Sample %lu    /    Sorted by %s",count,samples,bySize?"partition":"name");
 font(10,bold,fg);label(16,63,b);
 familyKey(W-214,63,FamilySky,"Relative to largest partition");
 boxFill(15,73,W-54,23,FamilyNight);
 font(10,bold,paper);label(22,89,"Application");label(W-410,89,"Relative");label(W-328,89,"Partition bytes");
 label(W-205,89,"Reported free");label(W-115,89,"Active ticks");
 for(int j=0;j<Page;j++){
  int i=top+j,y=96+j*23;
  int focus=i<count&&tracked&&sameID(identity(rows+i),selected);
  boxFill(15,y,W-54,23,focus?labSelection(0):j%2?FamilyMist:paper);
  if(i>=count)continue;
  Row *r=rows+i;font(12,0,focus?labSelection(1):ink);clipped(22,y+16,W-440,r->name);
  boxFill(W-410,y+7,76,9,0xcbd6dc);
  if(largest&&r->size)boxFill(W-410,y+7,1+(int)(75.0*r->size/largest),9,focus?FamilyHoney:FamilySky);
  font(10,0,focus?labSelection(1):ink);number(W-246,y+16,r->size);number(W-136,y+16,r->free);number(W-46,y+16,r->active);
 }
 sprintf(b,"Read in %lu tick%s    /    Skipped %d    /    %s    /    Error %d",duration,duration==1?"":"s",skipped,capped?"128 row limit":error||skipped?"Partial":"Complete",error);
 font(10,0,fg);label(16,H-60,b);
 label(16,H-42,"Free bytes are reported separately. Active ticks are cumulative.");
 familyFooter(W,H,notice,error||skipped||capped?FamilyRust:paused?FamilyHoney:FamilySage);
}
#else
static void draw(void){
 char buf[180];unsigned long fg=LabText();
 boxFill(0,0,W,H,LabSurface());familyHeading("SheepMonitor",W-430,fg);
 font(10,0,fg);label(16,61,"Raw Process Manager values. No used-RAM or CPU-percent estimate.");
 font(10,bold,fg);label(16,86,"Application");label(W-400,86,"Partition bytes");label(W-250,86,"Reported free");label(W-115,86,"Active ticks");
 for(int j=0;j<Page;j++){
  int i=top+j,y=96+j*23;
  boxFill(16,y,W-55,22,LabSurface());
  if(i>=count)continue;
  Row *r=rows+i;font(12,0,fg);clipped(21,y+16,W-435,r->name);
  font(10,0,fg);number(W-287,y+16,r->size);number(W-146,y+16,r->free);number(W-46,y+16,r->active);
 }
 font(10,0,fg);
 snprintf(buf,sizeof buf,"%s / sample %lu / %d apps / %lu ticks to read / %s order",paused?"Paused":"Live (1 second)",samples,count,duration,bySize?"partition":"name");clipped(16,H-56,W-32,buf);
 snprintf(buf,sizeof buf,"Snapshot tick %lu / %d skipped / %s / enumeration error %d",stamp,skipped,capped?"128-call limit":error||skipped?"partial":"complete",error);clipped(16,H-37,W-32,buf);
 clipped(16,H-15,W-32,notice);
}
#endif
static void export(void){
 /* Reserve for a fully escaped 255-byte name plus every numeric field. */
 char *text=malloc((size_t)count*640+1024),*p=text;
 if(!text){strcpy(notice,"Not enough memory to export.");LabRefresh();return;}
 p+=sprintf(p,"SheepMonitor snapshot v1\rSample: %lu\rTick: %lu\rRead ticks: %lu\rRows: %d\rSkipped: %d\rCapped: %d\rError: %d\rOrder: %s\rName\tPSN high\tPSN low\tSignature hex\tPartition bytes\tFree partition bytes\tActive ticks\r",samples,stamp,duration,count,skipped,capped,error,bySize?"partition":"name");
 for(int i=0;i<count;i++){
  Row *r=rows+i;
  for(const char *s=r->name;*s;s++){
   if(*s=='\\'||*s=='\t'||*s=='\r'||*s=='\n'){*p++='\\';*p++=*s=='\t'?'t':*s=='\r'?'r':*s=='\n'?'n':'\\';}else *p++=*s;
  }
  p+=sprintf(p,"\t%lu\t%lu\t%08lx\t%lu\t%lu\t%lu\r",(unsigned long)r->psn.highLongOfPSN,(unsigned long)r->psn.lowLongOfPSN,r->signature,r->size,r->free,r->active);
 }
 *p=0;
 /* Freeze this already collected snapshot before the modal save dialog. Live
    refresh resumes afterwards; exported fields all belong to one sample. */
 OSErr e=LabSaveText("Monitor report",text);free(text);
 if(!e)strcpy(notice,"Snapshot saved. Active ticks are cumulative, not CPU percent.");
 else if(e==userCanceledErr)strcpy(notice,"Save canceled. Snapshot retained.");
 else if(e==dupFNErr)strcpy(notice,"Name exists. Choose a new name; the old file is unchanged.");
 else snprintf(notice,sizeof notice,"Save failed: File Manager error %d.",e);
 LabRefresh();
}
#include "Events.h"
static void command(int id){
 if(id==Refresh)monitorCommand('samp');
 if(id==Pause)monitorCommand(paused?'live':'paus');
 if(id==Order)monitorCommand(bySize?'name':'part');
 if(id==Scroll){top=LabValue(Scroll);LabRefresh();}
 if(id==Export)export();
}
#ifdef PKG_UPDATE
/* A slower sample interval lowers idle overhead for the update trial. */
#define INTERVAL 30
#else
#define INTERVAL 10
#endif
static unsigned idle(void){
#ifdef LIVE_MONITOR
 static int prepared;
 if(!prepared){prepared=1;prepareViews();}
#endif
 recordIdle();if(!paused&&(long)(TickCount()-next)>=0)sample();return INTERVAL;}
static void key(int c){
 if(c==' ')command(Pause);
#ifdef LIVE_MONITOR
 if(c==30||c==31){
  int i=selectedIndex();
  chooseRow(i<top||i>=top+Page?top:i+(c==30?-1:1));
 }
#else
 if(c==30&&top){top--;arrange();}if(c==31&&top+Page<count){top++;arrange();}
#endif
}
#ifndef LIVE_MONITOR
#define clickRow NULL
#endif
int main(void){
 const LabItem items[]={{"Refresh",'R',Refresh},{"Pause or resume",'P',Pause},{"Sort",'T',Order},{"Export snapshot",'S',Export},{"Quit",'Q',LabQuit},{NULL,0,0}};
 #ifdef LIVE_MONITOR
 if(!LabBeginSized("SheepMonitor 7",&W,&H,624,407,items))return 1;
 #elif defined(PKG_UPDATE)
 if(!LabBeginSized("SheepMonitor 2",&W,&H,624,407,items))return 1;
 #else
 if(!LabBeginSized("SheepMonitor 1",&W,&H,624,407,items))return 1;
 #endif
 if(W==624)Page=10;
 LabButton(Refresh,"Refresh",W-430,12,84);LabButton(Pause,"Pause / Live",W-338,12,110);
 LabButton(Order,"Sort",W-220,12,84);LabButton(Export,"Export...",W-128,12,110);
 LabScroll(Scroll,W-32,96,Page*23,Page);
 strcpy(notice,"Command-P pauses. Command-R refreshes. Command-S exports all rows.");sample();
 if(recordBegin('MnL1',verbs,sizeof verbs/sizeof verbs[0],monitorEvent))
  strcpy(notice,"Apple Events unavailable. Recording disabled.");
 LabRun((LabActions){draw,command,clickRow,key,idle});recordEnd();return 0;
}

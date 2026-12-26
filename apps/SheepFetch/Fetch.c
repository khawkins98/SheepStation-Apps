#include "Selection.h"
#include "LabKit.h"
#include "Family.h"
#include "URLClient.h"
#include "FetchList.h"
#include "Digest.h"
#include "Inbox.h"
#include "Queue.h"
#include "Owned.h"
#include "Rate.h"
#include "Handoff.h"
static Rate rate;
static LabPalette transfer,rateView;
static void prepareViews(void);
static OwnedFile tempOwner;
#include <stdio.h>
enum {List=1,Target,Download,Check,Stop,Refresh,Depot,Next,Scroll,Toggle,Inspect=50,Page=9,RowHeight=20,RowsY=90,
      WrongHash=-31700,WrongSize=-31701,Timeout=-31702,Network=-31703,ExistingCopy=-31704,MissingSource=-31705};
static short W=728,H=306;
static URLClient client;
static int online,count,sel,top,running,created,checking;
static FetchItem items[FetchMax],pending[FetchMax];
static Folder directory;
static RestoreTarget chosen;
static FSSpec list,final,temp;
static short file,discFile;
static int depot,custom;
static TransferRow rows[FetchMax];
static unsigned long began,last;
static UInt32 state;
static void *ref;
static Digest digest;
static char status[180],folderName[256];
static void spec(FSSpec *f,Folder dir,const char *s){
 f->vRefNum=dir.vol;f->parID=dir.id;f->name[0]=strlen(s);memcpy(f->name+1,s,f->name[0]);
}
static void reveal(void){
 if(sel<top)top=sel;
 if(sel>=top+Page)top=sel-Page+1;
}
static int canInspect(void){
 if(running||!count||(rows[sel].outcome!=QSaved&&rows[sel].outcome!=QVerified))return 0;
 size_t n=strlen(items[sel].name);
 return n>=5&&!strcmp(items[sel].name+n-4,".shp");
}
static void controls(void){
 LabEnable(Inspect,canInspect());
 LabPaletteRefresh(&transfer);LabPaletteRefresh(&rateView);
 LabRange(Scroll,top,count>Page?count-Page:0);
 LabEnable(Scroll,!running&&count>Page);
 LabEnable(Next,!running&&nextWaiting(rows,count,sel)>=0);
 LabEnable(Depot,!running);LabEnable(Refresh,!running);
 LabTitle(Download,retryAction(rows+sel,0)?"Retry":depot?"Import":"Download");
 LabTitle(Check,retryAction(rows+sel,1)?"Retry Verify":"Verify");
 LabEnable(List,!running);LabEnable(Target,!running);LabEnable(Download,!running&&count&&(online||depot));
 LabEnable(Check,!running&&count);LabEnable(Stop,running);LabRefresh();
}
static void readList(FSSpec *candidate,int fromDisc){
 static char buf[16385];short in=0;LONGINT n=0;int found=0;
 OSErr e=FSpOpenDF(candidate,fsRdPerm,&in);
 if(!e)e=GetEOF(in,&n);
 if(!e&&(n<=0||n>16384))e=paramErr;
 if(!e)e=readExact(in,buf,n);
 e=closeRef(&in,e);
 FetchProblem problem={0};
 if(!e)found=parseList(pending,buf,n,fromDisc,&problem);
 if(n>16384)strcpy(status,"List too large. Split it into files of 16 KiB or less.");
 else if(e&&e!=paramErr)snprintf(status,sizeof status,"Cannot read list (%d). Check the file and try again.",e);
 else if(found<0)snprintf(status,sizeof status,"Line %d. %s",problem.line,problem.reason);
 else if(!found)strcpy(status,"No files listed. Add a row with name, bytes, SHA-256 and URL.");
 else{
  depot=fromDisc;
  list=*candidate;memcpy(items,pending,found*sizeof *items);count=found;top=sel=0;
  memset(rows,0,sizeof rows);
  strcpy(status,custom?"Custom folder. In SheepPkg use Catalog to open it.":depot?"Import a trusted release. In SheepPkg press Command-H to review it.":online?"Select an item, then Download. Existing files are never replaced.":"URL Access unavailable. Local verification still works.");
 }
 controls();
}
static void openList(void){
 LabOptions opts={0};LabReply reply={0};FSSpec fileSpec;GrafPtr port;
 OSErr e=NavGetDefaultDialogOptions(&opts.api);
 if(!e){
  opts.api.dialogOptionFlags&=~(1UL<<7);LabPString(opts.api.windowTitle,"Choose a trusted Fetch List");
  GetPort(&port);e=NavGetFile(NULL,&reply.api,&opts.api,NULL,NULL,NULL,NULL,NULL);SetPort(port);
  if(!e){e=reply.api.validRecord?LabSelection(&reply,&fileSpec):userCanceledErr;NavDisposeReply(&reply.api);}
 }
 if(!e)readList(&fileSpec,0);else{strcpy(status,"List unchanged.");LabRefresh();}
}
static void describe(void){
 CInfoPBRec pb;Str255 n;
 if(!custom)strcpy(folderName,"Documents:SheepFetch:Downloads");
 else if(catalog(directory.vol,directory.id,n,-1,&pb))strcpy(folderName,"Unavailable");
 else{memcpy(folderName,n+1,n[0]);folderName[n[0]]=0;}
}
static void openDepot(void){
 short match=0;
 for(int i=1;i<=64;i++){
  HParamBlockRec pb={0};Str255 name;
  pb.volumeParam.ioNamePtr=name;pb.volumeParam.ioVolIndex=i;
  OSErr e=PBHGetVInfoSync(&pb);
  if(e==nsvErr)break;
  if(e||i==64){match=0;break;}
  if(name[0]!=11||memcmp(name+1,"Sheep Depot",11))continue;
  if(match){match=0;break;}
  match=pb.volumeParam.ioVRefNum;
 }
 if(!match){strcpy(status,"Insert one trusted Sheep Depot disc, then press Command-H.");LabRefresh();return;}
 FSSpec manifest;spec(&manifest,(Folder){match,2},"Fetch List");
 readList(&manifest,1);describe();LabRefresh();
}
static void locationError(LONGINT err){
 if(err==wPrErr||err==vLckdErr||err==permErr||err==wrPermErr)
  strcpy(status,"Read-only or locked folder. Choose a writable folder with Save in.");
 else if(err==PackageFolder)strcpy(status,"Use Save in to choose a folder outside the installed app.");
 else if(err==ChangedFolder)strcpy(status,"Folder moved or changed. Choose it again with Save in.");
 else if(err==dskFulErr)strcpy(status,"Disk full. Free space or use Save in to choose another folder.");
 else strcpy(status,"Folder unavailable. Reconnect the disk and choose Save in.");
}
static void finish(LONGINT err,int closing){
 TransferRow *row=rows+sel;
 if(!checking)rateReceive(&rate,TickCount(),row->bytes);
 char *actual=row->actual;
 unsigned long bytes=row->bytes;
 OSErr readError=closeRef(&discFile,0);if(!err)err=readError;
 if(ref){
  if(err&&state!=9)client.abort(ref);
  LONGINT de=client.dispose(ref);ref=NULL;
  if(!err)err=de;
 }
 OSErr closeError=closeRef(&file,0);if(!err)err=closeError;
 if(!err){
  unsigned char result[32];digestEnd(&digest,result);digestHex(actual,result);
  if(bytes!=items[sel].size)err=WrongSize;
  else if(strcmp(actual,items[sel].hash))err=WrongHash;
 }
 if(!err&&!checking){
  err=renameOwned(&tempOwner,&temp,final.name);if(!err)created=0;
 }
 int cleanup=created?deleteOwned(&tempOwner,&temp):0;
 created=running=0;
 if(cleanup)sprintf(status,"Cleanup failed (%d). Inspect the temporary file.",cleanup);
 else if(err==ExistingCopy)strcpy(status,"File already here. Click Verify to check it, or use Save in for another folder.");
 else if(err==dupFNErr)strcpy(status,"Name in use. Choose another folder with Save in.");
 else if(err==MissingSource)strcpy(status,"Missing from Sheep Depot. Check the disc and open the correct list.");
 else if(checking&&err==fnfErr)strcpy(status,"No local copy here. Check Save in or transfer the file first.");
 else if(err==WrongHash)strcpy(status,checking?
   "Do not use this copy. Check the source and trusted list.":
   "File not saved. Check the source and trusted list before retrying.");
 else if(err==WrongSize)strcpy(status,checking?
   "Do not use this copy. Check its size against the trusted list.":
   "File not saved. Check the expected size and source before retrying.");
 else if(err==userCanceledErr)strcpy(status,"Stopped. Retry starts again from the beginning.");
 else if(err==Timeout)strcpy(status,"Transfer timed out. No file published.");
 else if(err==wPrErr||err==vLckdErr||err==dskFulErr||err==nsvErr||err==dirNFErr)locationError(err);
 else if(err)sprintf(status,"Transfer error %ld at state %lu. No file published.",(long)err,(unsigned long)state);
 else{
  unsigned long ticks=TickCount()-began;
  sprintf(status,"%s  /  %lu byte%s  /  %lu tick%s",checking?"Verified local file":depot?"Imported and verified":"Downloaded and verified",bytes,bytes==1?"":"s",ticks,ticks==1?"":"s");
 }
 /* Only a preflight collision identifies an existing destination file.
    A name collision during staging may refer to a temporary file. */
 Outcome result=QFailed;
 if(!cleanup){
  if(!err)result=checking?QVerified:QSaved;
  else if(err==ExistingCopy)result=QExists;
  else if(err==MissingSource||(checking&&err==fnfErr))result=QMissing;
  else if(err==WrongSize)result=QLength;
  else if(err==WrongHash)result=QDigest;
  else if(err==userCanceledErr)result=QStopped;
  else if(err==Timeout)result=QTimeout;
 }
 recordAttempt(row,result,status);
 /* LabRun disposes the controls before quit cleanup. */
 if(!closing)controls();
}
static void start(int local){
 if(!count||(!local&&!online&&!depot))return;
 reveal();
 /* Listing and verifying must never create a workspace. A custom
    destination stays selected across reloads, even if it goes offline. */
 OSErr folderError=noErr;
 if(!custom){
  Folder resolved={0};
  folderError=fetchWorkspace("Downloads",!local,&resolved);
  bindDownloads(rows,count,&directory,folderError?NULL:&resolved);
 }
 beginAttempt(rows+sel,local);
 if(local&&folderError==fnfErr){
  strcpy(status,"No downloads folder yet. Transfer a file or choose Save in.");
  recordAttempt(rows+sel,QMissing,status);controls();return;
 }
 if(folderError){
  strcpy(status,"Cannot open Documents:SheepFetch:Downloads. Use Save in to choose a folder.");
  recordAttempt(rows+sel,QFailed,status);controls();return;
 }
 /* Verification is safe on locked media. Reject stale session choices
    before reading as well as writing, without falling back to Documents. */
 if(custom){
  OSErr error=checkLocation(&chosen,!local);
  if(error){locationError(error);recordAttempt(rows+sel,QFailed,status);controls();return;}
 }
 FetchItem *item=items+sel;state=0;began=last=TickCount();checking=local;running=1;
 if(!checking)rateBegin(&rate,began);
 spec(&final,directory,item->name);digestInit(&digest);
 LONGINT e=0;
 if(local){
  e=FSpOpenDF(&final,fsRdPerm,&file);
  if(!e){LONGINT len=0;e=GetEOF(file,&len);if(!e&&(len<0||(unsigned long)len!=item->size))e=WrongSize;}
 }else{
  CInfoPBRec pb;e=fileInfo(&final,&pb);
  if(!e)e=is_directory(&pb)?dupFNErr:ExistingCopy;
  else if(e==fnfErr){
   char leaf[32];sprintf(leaf,"Fetch %08lx.part",began);spec(&temp,directory,leaf);
   e=FSpCreate(&temp,'ShF1','BINA',smSystemScript);
   if(!e){created=1;e=rememberFile(&tempOwner,&temp);if(!e)e=FSpOpenDF(&temp,fsWrPerm,&file);}
   if(!e&&depot){
    FSSpec src;spec(&src,(Folder){list.vRefNum,2},item->name);
    e=FSpOpenDF(&src,fsRdPerm,&discFile);
    if(e==fnfErr)e=MissingSource;
    LONGINT length=0;if(!e)e=GetEOF(discFile,&length);
    if(!e&&(length<0||(uint32_t)length!=item->size))e=WrongSize;
   }
   if(!e&&!depot)e=client.create(item->url,&ref);
   if(!e&&!depot&&!ref)e=Network;
   /* Memory delivery only. No expansion, credentials UI or auto-redirect. */
   if(!e&&!depot)e=client.open(ref,NULL,1UL<<10,NULL,0,NULL);
  }
 }
 if(e){finish(e,0);return;}
 strcpy(status,local?"Reading the existing file...":depot?"Reading Sheep Depot...":"Connecting through Mac OS URL Access...");controls();
}
static unsigned idle(void){
 static int prepared;
 if(!prepared){prepared=1;prepareViews();}
 uint32_t now=TickCount();
 if(running&&!checking)rateReceive(&rate,now,rows[sel].bytes);
 if(rateSample(&rate,now)){
  LabPaletteRefresh(&rateView);
  if(!running&&now-rate.progress>=(RateSlots+1)*RateTicks){
   /* Once history scrolls away, stop scheduling idle graph repaints. */
   memset(&rate,0,sizeof rate);
  }
 }
 if(!running)return rateView.visible&&rate.started?15:20;
 static uint32_t lastInfo;
 if(now-lastInfo>=15){lastInfo=now;LabPaletteRefresh(&transfer);}
 FetchItem *item=items+sel;
 if(checking||discFile){
  static unsigned char buf[32768];uint32_t n=item->size-rows[sel].bytes;
  if(n>sizeof buf)n=sizeof buf;
  OSErr e=readExact(checking?file:discFile,buf,n);
  if(!e&&!checking)e=writeExact(file,buf,n);
  if(e){finish(e,0);return 20;}
  digestAdd(&digest,buf,n);rows[sel].bytes+=n;
  if(rows[sel].bytes==item->size){finish(0,0);return 20;}
 }else{
  if(TickCount()-last>900||TickCount()-began>7200){finish(Timeout,0);return 20;}
  client.idle();LONGINT e=client.state(ref,&state),remote=0;Size available=0;
  if(!e)e=client.error(ref,&remote);
  if(!e&&remote)e=remote;
  if(!e&&state==7)e=Network;
  if(!e)e=client.available(ref,&available);
  if(e){finish(e,0);return 20;}
  if(available>0){
   void *data=NULL;Size n=0;e=client.buffer(ref,&data,&n);
   if(!e){
    /* On 9.2.2 availability can precede a nonempty buffer. An empty
       delivery must neither fail nor extend the idle deadline. */
    if(n<0||(n>0&&!data)||(uint32_t)n>item->size-rows[sel].bytes)e=WrongSize;
    else if(n>0){
     e=writeExact(file,data,n);
     if(!e){digestAdd(&digest,data,n);rows[sel].bytes+=n;last=TickCount();}
    }
    if(data){LONGINT release=client.release(ref,data);if(!e)e=release;}
   }
   if(e){finish(e,0);return 20;}
  }else if(state==9||state==6){finish(0,0);return 20;}
 }
 if(checking||depot)
  sprintf(status,"%s  /  %lu of %lu bytes",checking?"Checking":"Importing",rows[sel].bytes,(unsigned long)item->size);
 else
  sprintf(status,"Receiving  /  %lu of %lu bytes  /  state %lu",rows[sel].bytes,(unsigned long)item->size,(unsigned long)state);
 LabInvalidate(32,RowsY+(sel-top)*RowHeight,W-52,RowHeight);
 LabInvalidate(4,273,W-8,32);return 1;
}
static void selectRow(int i){
 if(running||i<0||i>=count)return;
 sel=i;reveal();strcpy(status,rows[sel].message);controls();
}
/* Each shortcut moves through the original queue, preserving the manifest
   order and the selection used by the transfer commands. */
enum { WaitingGroup,ActiveGroup,SavedGroup,VerifiedGroup,HereGroup,ReviewGroup,Groups };
static int groupFor(Outcome o){
 switch(o){
  case QWaiting:return WaitingGroup;
  case QActive:return ActiveGroup;
  case QSaved:return SavedGroup;
  case QVerified:return VerifiedGroup;
  case QExists:return HereGroup;
  default:return ReviewGroup;
 }
}
static int folded;
static int queueX(void){return folded?32:132;}
static void jumpTo(int group){
 for(int n=1;n<=count;n++){
  int i=(sel+n)%count;
  if(groupFor(rows[i].outcome)==group){selectRow(i);return;}
 }
}
static void action(int id){
 if(id==Toggle){
  folded=!folded;LabRenameCommand(Toggle,folded?"Show Summary":"Collapse Summary");
  LabRefresh();return;
 }
 if(running){if(id==Stop)finish(userCanceledErr,0);return;}
 if(id==Inspect){
  if(!canInspect())return;
  Folder current={0};
  OSErr e=custom?checkLocation(&chosen,0):fetchWorkspace("Downloads",0,&current);
  if(e||(!custom&&(directory.vol!=current.vol||directory.id!=current.id))){
   strcpy(status,"Downloads changed. Choose Destination and Verify Local again.");
  }else{
   FSSpec f={0};spec(&f,directory,items[sel].name);
   e=sendSiblingPick("SheepArchive",'ShA1','pkgF',&f,items[sel].hash);
   if(e)snprintf(status,sizeof status,"Cannot inspect (%d). Check SheepArchive and Verify Local again.",e);
   else strcpy(status,"SheepArchive is checking the selected package.");
  }
  controls();return;
 }
 if(id==Next)selectRow(nextWaiting(rows,count,sel));
 if(id==Scroll){top=LabValue(Scroll);LabRefresh();}
 if(id==Depot)openDepot();
 if(id==List)openList();
 if(id==Target){
  Folder selected;RestoreTarget candidate;
  OSErr e=chooseFolder(&selected,"Choose download folder");
  if(!e)e=inspectLocation(selected,&candidate,0);
  if(!e){
   chosen=candidate;directory=selected;custom=1;describe();memset(rows,0,sizeof rows);
   strcpy(status,"Custom folder. In SheepPkg use Catalog to open it.");
  }else if(e==userCanceledErr)strcpy(status,"Destination unchanged.");
  else strcpy(status,"Cannot open that folder. Destination unchanged.");
  controls();
 }
 if(id==Refresh)readList(&list,depot);
 if(id==Download||id==Check)start(id==Check);
}
static void key(int c){if(c==27)action(Stop);if(c==30)selectRow(sel-1);if(c==31)selectRow(sel+1);}
static void click(Point p){
 if(p.h>=4&&p.h<queueX()-1){
  if(p.v>=69&&p.v<90)action(Toggle);
  if(!running&&p.v>=90&&p.v<240)jumpTo((p.v-90)/25);
 }
 if(p.h>=queueX()&&p.h<W-20&&p.v>=RowsY&&p.v<RowsY+Page*RowHeight)
  selectRow(top+(p.v-RowsY)/RowHeight);
}
static const char *resultName(Outcome result,int local){
 switch(result){
  case QActive:return local?"Checking":depot?"Importing":"Receiving";
  case QSaved:return "Saved";
  case QVerified:return "Verified";
  case QStopped:return "Stopped";
  case QExists:return "Exists";
  case QMissing:return "Missing";
  case QLength:return "Wrong size";
  case QDigest:return "Bad hash";
  case QTimeout:return "Timed out";
  case QFailed:return "Failed";
  default:return "Waiting";
 }
}
/* Small silhouettes repeat in the rail and in the queue. Distinct shapes
   keep the status legible on a monochrome or reduced-color display. */
static const unsigned long signals[Groups]={0x51677b,0x186ed1,0x1767ad,0x197649,0x774da2,0xb33e17};
static void symbol(int x,int y,int group,unsigned long fg){
 static const short bits[Groups][11]={
  {248,260,546,1057,1057,1081,1025,1025,514,260,248},
  {32,32,32,32,508,248,112,32,0,1025,2047},
  {2047,1539,1539,1539,2047,1025,1533,1533,1533,1533,2047},
  {0,3,7,14,28,1080,1648,992,448,128,0},
  {2032,1040,1040,1279,1169,1169,2033,129,129,129,255},
  {32,112,248,216,476,476,990,990,2047,2015,2047}
 };
 for(int i=0;i<11;i++)for(int j=0;j<11;j++)
  if(bits[group][i]&(1024>>j))boxFill(x+j,y+i,1,1,fg);
}
static void drawRail(void){
 static const char *names[Groups]={"Waiting","Active","Saved","Verified","Existing","Review"};
 int totals[Groups]={0},x=queueX();
 for(int i=0;i<count;i++)totals[groupFor(rows[i].outcome)]++;
 bevel(4,69,x-5,21,0xc0d4e6,0);
 for(int j=0;j<6;j++)boxFill(folded?13+j:18-j,74+j,1,11-2*j,ink);
 if(!folded){font(10,bold,ink);label(29,83,"Jump to");}
 boxFill(4,90,x-5,180,0xe1e7ee);
 for(int g=0;g<Groups;g++){
  int y=90+25*g;
  bevel(4,y,x-5,25,0xe1e7ee,0);
  symbol(12,y+7,g,totals[g]&&!running?signals[g]:0x87929e);
  if(!folded){
   font(10,0,totals[g]&&!running?ink:0x606977);label(29,y+16,names[g]);
   font(10,bold,ink);number(x-10,y+16,totals[g]);
  }
 }
 if(!folded){
  char b[50];sprintf(b,"%d of %d tried",count-totals[WaitingGroup],count);
  font(10,bold,muted);label(12,259,b);
 }else for(int y=247;y<264;y+=4)familyRule(11,y,12);
}
static void column(int x,int w,const char *name){
 bevel(x,69,w,21,0xd5d9de,0);font(10,bold,ink);label(x+7,83,name);
}
static void drawQueue(void){
 int x=queueX(),end=W-20,size=end-241,progress=end-159,stateX=end-78;
 drawRail();
 column(x,size-x,"File name");column(size,progress-size,"Bytes");
 column(progress,stateX-progress,"Processed");column(stateX,W-4-stateX,"Status");
 boxFill(x,RowsY,end-x,Page*RowHeight,paper);
 for(int i=top;i<count&&i<top+Page;i++){
  int y=RowsY+(i-top)*RowHeight;
  TransferRow *r=rows+i;
  int g=groupFor(r->outcome);
  unsigned long fg=i==sel?labSelection(1):ink;
  boxFill(x,y,end-x,RowHeight,i==sel?labSelection(0):i%2?0xf0f5fa:paper);
  symbol(x+7,y+4,g,i==sel?fg:signals[g]);
  font(10,i==sel?bold:0,fg);clipped(x+25,y+14,size-x-31,items[i].name);
  font(10,0,fg);number(progress-8,y+14,items[i].size);
  bevel(progress+7,y+5,67,10,0xd8dce2,1);
  int width=(int)(65.0*r->bytes/items[i].size);
  if(width){
   boxFill(progress+8,y+6,width,8,signals[g]);
   boxFill(progress+8,y+7,width,2,0xb4d5e7);
  }
  color(i==sel?fg:signals[g]);label(stateX+7,y+14,resultName(r->outcome,r->local));
 }
 if(!count){
  font(12,bold,ink);label(x+25,130,"Open a trusted source");
  font(10,0,muted);label(x+25,156,"Insert a Sheep Depot disc and click Open Depot.");
  label(x+25,174,"For web downloads, click Open List.");
  label(x+25,205,"Select a file, then click Import or Download.");
  label(x+25,223,"Verify checks a copy already in the destination folder.");
 }
}
#include "Views.h"
static void drawPage(void){
 unsigned long fg=LabText();Rect mark;
 boxFill(0,0,W,H,LabSurface());
 SetRect(&mark,5,3,37,35);PlotIconID(&mark,0,0,128);
 familyRule(0,37,W);
 font(10,bold,fg);label(12,57,"Save in");font(10,0,fg);clipped(63,57,W-315,folderName);
 label(W-238,57,depot?"Sheep Depot":online?"URL Access":"Offline");
 drawQueue();
 /* A command can replace the status without changing the selected row.
    Emphasize only the recovery message for that particular attempt. */
 int recovery=count&&groupFor(rows[sel].outcome)==ReviewGroup&&!strcmp(status,rows[sel].message);
 bevel(4,276,W-8,25,recovery?0xffeed9:LabSurface(),1);
 font(10,recovery?bold:0,recovery?0x67240d:fg);
 clipped(12,293,W-24,status[0]?status:"Choose a transfer or verify an existing copy.");
}
int main(void){
 static const LabItem menu[]={{"Open List...",'O',List},{"Open Depot",'H',Depot},{"Destination...",'D',Target},{"Download",'R',Download},{"Verify Local",'V',Check},{"Stop",'.',Stop},{"Next Waiting",'N',Next},{"Inspect in SheepArchive",'K',Inspect},{"Reload",'U',Refresh},{"Collapse Summary",'B',Toggle},{"Quit",'Q',LabQuit},{NULL,0,0}};
 if(!LabBeginSized("SheepFetch",&W,&H,624,306,menu))return 1;
 Folder base;if(appFolder(&base))return 1;
 describe();spec(&list,base,"Fetch List");
 if(!LabButton(List,"Open List...",41,7,92)||
    !LabButton(Depot,"Open Depot",139,7,105)||
    !LabButton(Target,"Save in...",250,7,90)||
    !LabButton(Download,"Download",W-271,7,98)||
    !LabButton(Check,"Verify",W-167,7,102)||
    !LabButton(Stop,"Stop",W-59,7,54)||
    !LabButton(Next,"Next Waiting",W-131,42,126)||
    !LabScroll(Scroll,W-20,RowsY,RowHeight*Page,Page))return 1;
 online=bindClient(&client);readList(&list,0);
 LabRun((LabActions){drawPage,action,click,key,idle});
 if(running)finish(userCanceledErr,1);
 /* Keep the one successful URLAccessLib connection until process teardown.
    Closing it here after NavGetFile and an HTTP transfer reproduced a
    type 10 quit on 9.2.2. Individual URL references still end in finish().
    Failed symbol binding releases its unused connection in bindClient. */
 return 0;
}

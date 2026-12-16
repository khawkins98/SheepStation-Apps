#include "LabKit.h"
#include "Family.h"
#include "URLClient.h"
#include "FetchList.h"
#include "Digest.h"
#include "Inbox.h"
#include "Owned.h"
static OwnedFile tempOwner;
#include <stdio.h>
enum {List=1,Target,Download,Check,Stop,Refresh,Depot,Page=10,
      WrongHash=-31700,WrongSize=-31701,Timeout=-31702,Network=-31703};
static short W=728,H=447;
static URLClient client;
static int online,count,sel,top,running,created,checking;
static FetchItem items[FetchMax],pending[FetchMax];
static Folder directory;
static RestoreTarget chosen;
static FSSpec list,final,temp;
static short file,discFile;
static int depot,custom;
static unsigned long bytes,began,last;
static UInt32 state;
static void *ref;
static Digest digest;
static char status[180],folderName[256],actual[65];
static void spec(FSSpec *f,Folder dir,const char *s){
 f->vRefNum=dir.vol;f->parID=dir.id;f->name[0]=strlen(s);memcpy(f->name+1,s,f->name[0]);
}
static void controls(void){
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
 if(!e)found=parseList(pending,buf,n);
 for(int i=0;i<found;i++)if((!strcmp(pending[i].url,"depot:package"))!=fromDisc)found=-1;
 if(found<=0)strcpy(status,"Choose a valid Fetch List with name, byte count, SHA-256 and URL.");
 else{
  depot=fromDisc;
  list=*candidate;memcpy(items,pending,found*sizeof *items);count=found;top=sel=0;
  actual[0]=0;bytes=state=0;
  strcpy(status,custom?"Custom folder. In SheepPkg use Catalog to open it.":depot?"Download a trusted release. In SheepPkg press Command-H to review it.":online?"Select an item, then Download. Existing files are never replaced.":"URL Access unavailable. Local verification still works.");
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
static void finish(LONGINT err){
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
 else if(err==dupFNErr)strcpy(status,"Name already in use. Verify the existing file or choose another folder.");
 else if(err==WrongHash)strcpy(status,"SHA-256 mismatch. No file published.");
 else if(err==WrongSize)strcpy(status,"Length mismatch. Check the expected byte count. No file published.");
 else if(err==userCanceledErr)strcpy(status,"Canceled. No file published.");
 else if(err==Timeout)strcpy(status,"Transfer timed out. No file published.");
 else if(err==wPrErr||err==vLckdErr||err==dskFulErr||err==nsvErr||err==dirNFErr)locationError(err);
 else if(err)sprintf(status,"Transfer error %ld at state %lu. No file published.",(long)err,(unsigned long)state);
 else{
  unsigned long ticks=TickCount()-began;
  sprintf(status,"%s  /  %lu byte%s  /  %lu tick%s",checking?"Verified local file":"Downloaded and verified",bytes,bytes==1?"":"s",ticks,ticks==1?"":"s");
 }
 controls();
}
static void start(int local){
 if(!count||(!local&&!online&&!depot))return;
 /* Listing and verifying must never create a workspace. A custom
    destination stays selected across reloads, even if it goes offline. */
 if(!custom&&fetchWorkspace("Downloads",!local,&directory)){
  strcpy(status,"Cannot open Documents:SheepFetch:Downloads. Use Save in to choose a folder.");
  LabRefresh();return;
 }
 /* Verification is safe on locked media. Reject stale session choices
    before reading as well as writing, without falling back to Documents. */
 if(custom){
  OSErr error=checkLocation(&chosen,!local);
  if(error){locationError(error);actual[0]=0;bytes=0;LabRefresh();return;}
 }
 FetchItem *item=items+sel;actual[0]=0;bytes=state=0;began=last=TickCount();checking=local;running=1;
 spec(&final,directory,item->name);digestInit(&digest);
 LONGINT e=0;
 if(local){
  e=FSpOpenDF(&final,fsRdPerm,&file);
  if(!e){LONGINT len=0;e=GetEOF(file,&len);if(!e&&(len<0||(unsigned long)len!=item->size))e=WrongSize;}
 }else{
  CInfoPBRec pb;e=fileInfo(&final,&pb);
  if(!e)e=dupFNErr;
  else if(e==fnfErr){
   char leaf[32];sprintf(leaf,"Fetch %08lx.part",began);spec(&temp,directory,leaf);
   e=FSpCreate(&temp,'ShF1','BINA',smSystemScript);
   if(!e){created=1;e=rememberFile(&tempOwner,&temp);if(!e)e=FSpOpenDF(&temp,fsWrPerm,&file);}
   if(!e&&depot){
    FSSpec src;spec(&src,(Folder){list.vRefNum,2},item->name);
    e=FSpOpenDF(&src,fsRdPerm,&discFile);
    LONGINT length=0;if(!e)e=GetEOF(discFile,&length);
    if(!e&&(length<0||(uint32_t)length!=item->size))e=WrongSize;
   }
   if(!e&&!depot)e=client.create(item->url,&ref);
   if(!e&&!depot&&!ref)e=Network;
   /* Memory delivery only. No expansion, credentials UI or auto-redirect. */
   if(!e&&!depot)e=client.open(ref,NULL,1UL<<10,NULL,0,NULL);
  }
 }
 if(e){finish(e);return;}
 strcpy(status,local?"Reading the existing file...":depot?"Reading Sheep Depot...":"Connecting through Mac OS URL Access...");controls();
}
static unsigned idle(void){
 if(!running)return 20;
 FetchItem *item=items+sel;
 if(checking||discFile){
  static unsigned char buf[32768];uint32_t n=item->size-bytes;
  if(n>sizeof buf)n=sizeof buf;
  OSErr e=readExact(checking?file:discFile,buf,n);
  if(!e&&!checking)e=writeExact(file,buf,n);
  if(e){finish(e);return 20;}
  digestAdd(&digest,buf,n);bytes+=n;
  if(bytes==item->size){finish(0);return 20;}
 }else{
  if(TickCount()-last>900||TickCount()-began>7200){finish(Timeout);return 20;}
  client.idle();LONGINT e=client.state(ref,&state),remote=0;Size available=0;
  if(!e)e=client.error(ref,&remote);
  if(!e&&remote)e=remote;
  if(!e&&state==7)e=Network;
  if(!e)e=client.available(ref,&available);
  if(e){finish(e);return 20;}
  if(available>0){
   void *data=NULL;Size n=0;e=client.buffer(ref,&data,&n);
   if(!e){
    /* On 9.2.2 availability can precede a nonempty buffer. An empty
       delivery must neither fail nor extend the idle deadline. */
    if(n<0||(n>0&&!data)||(uint32_t)n>item->size-bytes)e=WrongSize;
    else if(n>0){
     e=writeExact(file,data,n);
     if(!e){digestAdd(&digest,data,n);bytes+=n;last=TickCount();}
    }
    if(data){LONGINT release=client.release(ref,data);if(!e)e=release;}
   }
   if(e){finish(e);return 20;}
  }else if(state==9||state==6){finish(0);return 20;}
 }
 sprintf(status,"%s  /  %lu of %lu bytes  /  state %lu",checking?"Checking":"Receiving",bytes,(unsigned long)item->size,(unsigned long)state);
 LabInvalidate(13,330,W-26,49);return 1;
}
static void action(int id){
 if(running){if(id==Stop)finish(userCanceledErr);return;}
 if(id==Depot)openDepot();
 if(id==List)openList();
 if(id==Target){
  Folder selected;RestoreTarget candidate;
  OSErr e=chooseFolder(&selected,"Choose download folder");
  if(!e)e=inspectLocation(selected,&candidate,0);
  if(!e){
   chosen=candidate;directory=selected;custom=1;describe();actual[0]=0;bytes=0;
   strcpy(status,"Custom folder. In SheepPkg use Catalog to open it.");
  }else if(e==userCanceledErr)strcpy(status,"Destination unchanged.");
  else strcpy(status,"Cannot open that folder. Destination unchanged.");
  LabRefresh();
 }
 if(id==Refresh)readList(&list,depot);
 if(id==Download||id==Check)start(id==Check);
}
static void selectRow(int i){
 if(running||i<0||i>=count)return;
 sel=i;if(sel<top)top=sel;if(sel>=top+Page)top=sel-Page+1;
 status[0]=actual[0]=0;bytes=0;LabRefresh();
}
static void key(int c){if(c==27)action(Stop);if(c==30)selectRow(sel-1);if(c==31)selectRow(sel+1);}
static void click(Point p){if(p.h>=15&&p.h<282&&p.v>=97&&p.v<327)selectRow(top+(p.v-97)/23);}
static void showHash(int y,char *s){
 TextFont(4);TextFace(0);TextSize(10);MoveTo(315,y);DrawText(s,0,32);label(315,y+16,s+32);
}
static void drawPage(void){
 unsigned long fg=LabText();char b[100];
 boxFill(0,0,W,H,LabSurface());familyBar(W,157,"SheepFetch",depot?"Sheep Depot":"Fetch List");
 font(10,bold,fg);label(16,60,"Save in");clipped(74,60,W-322,folderName);label(W-238,60,depot?"Sheep Depot  /  optical":online?"URL Access  /  available":"URL Access  /  unavailable");
 boxFill(15,72,267,255,paper);boxFill(15,72,267,25,FamilyNight);font(10,bold,paper);
 sprintf(b,"%d download%s",count,count==1?"":"s");label(24,89,b);label(228,89,"Bytes");
 for(int j=top;j<count&&j<top+Page;j++){
  int y=97+23*(j-top);boxFill(15,y,267,23,j==sel?FamilySky:j%2?FamilyMist:paper);
  font(10,bold,j==sel?paper:ink);clipped(24,y+16,164,items[j].name);
  font(10,0,j==sel?paper:muted);number(271,y+16,items[j].size);
 }
 boxFill(292,72,W-308,255,FamilyMist);
 if(count){
  FetchItem *p=items+sel;
  font(14,bold,ink);clipped(312,101,W-346,p->name);font(10,0,muted);clipped(312,126,W-346,depot?"Sheep Depot  /  package":p->url);
  font(10,bold,sea);label(312,161,"Expected SHA-256");showHash(183,p->hash);
  font(10,bold,!actual[0]?muted:strcmp(actual,p->hash)?0x96281b:grape);label(312,238,"Received SHA-256");
  if(actual[0]){
   showHash(261,actual);
   int match=!strcmp(actual,p->hash)&&bytes==p->size;
   boxFill(292,294,W-308,33,match?FamilySage:FamilyRust);
   font(10,bold,paper);label(312,315,match?"Size and SHA-256 match":"Integrity check failed");
  }else label(312,261,"Awaiting verification");
 }else{font(12,bold,ink);label(310,115,"Choose a trusted Fetch List.");}
 font(12,bold,fg);clipped(15,347,W-34,status);
 unsigned long want=count?items[sel].size:0;
 bevel(15,358,W-31,13,0xc3cbd2,1);if(want&&bytes)boxFill(16,359,(int)((W-33.0)*(bytes>want?want:bytes)/want),11,FamilySky);
 font(10,0,fg);label(16,383,"Download checks before saving. Verify checks a file already in the selected folder.");
 familyFooter(W,H,"Command-H opens Sheep Depot. Use only trusted sources.",FamilySky);
}
int main(void){
 static const LabItem menu[]={{"Open List...",'O',List},{"Open Sheep Depot",'H',Depot},{"Destination...",'D',Target},{"Download",'R',Download},{"Verify Local",'V',Check},{"Stop",'.',Stop},{"Reload",'U',Refresh},{"Quit",'Q',LabQuit},{NULL,0,0}};
 if(!LabBeginSized("SheepFetch",&W,&H,624,415,menu))return 1;
 Folder base;if(appFolder(&base))return 1;
 describe();spec(&list,base,"Fetch List");
 const char *names[]={"Open List...","Save in...","Download","Verify","Stop"};
 int stride=(W-165)/5;
 for(int i=0;i<5;i++)if(!LabButton(i+1,names[i],157+stride*i,12,stride-6))return 1;
 online=bindClient(&client);readList(&list,0);
 LabRun((LabActions){drawPage,action,click,key,idle});
 if(running)finish(userCanceledErr);
 /* Keep the one successful URLAccessLib connection until process teardown.
    Closing it here after NavGetFile and an HTTP transfer reproduced a
    type 10 quit on 9.2.2. Individual URL references still end in finish().
    Failed symbol binding releases its unused connection in bindClient. */
 return 0;
}

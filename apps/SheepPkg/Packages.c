#define PARCEL_PREVIEW
#include "LabKit.h"
#include "PackageList.h"
#include "Install.h"
#include "Verification.h"
#include "PackageSelection.h"
#include "Inbox.h"
#include "guest_tools_common.h"
#include <stdlib.h>
#ifdef SHEEP_CENTER
#include "../../updates/Manual.h"
#define FIRST_COMMAND ManualFirst
#else
#define FIRST_COMMAND 1
#endif
enum { Catalog=FIRST_COMMAND,Target,Install,Rollback,Verify,Stop,Refresh,Depot,Limit=128 };
static short W=714,H=440;
typedef struct {FSSpec file;char name[32],leaf[32];unsigned char head[96];uint32_t version;Verification verified;} Package;
static Package items[Limit];
static char reviewHash[65];
static RestoreTarget reviewTarget;
static PackageSelection choice;
static int count,partial,staged,extracted,written;
static Folder library,destination,stage;
static FSSpec pending;
static Parcel job;
static char message[180],libraryName[256],targetName[256];
static uint32_t version,backup;
static Folder sibling(Folder base,const char *name){
 FSSpec f=childSpec(base,name);Folder dir;
 return openDirectory(&f,&dir)?base:dir;
}
static void dirName(Folder dir,char *s){
 CInfoPBRec pb;Str255 n;
 if(catalog(dir.vol,dir.id,n,-1,&pb)){strcpy(s,"Unavailable");return;}
 memcpy(s,n+1,n[0]);s[n[0]]=0;
}
static int byTitle(const void *p,const void *q){
 const Package *a=p,*b=q;int c=strcmp(a->name,b->name);
 if(c)return c;
 return a->version==b->version?strcmp(a->leaf,b->leaf):a->version<b->version?-1:1;
}
static void discover(void){
 reviewHash[0]=0;count=partial=0;
 selectPackage(&choice,0);
 if(!library.id||!destination.id){
  if(library.id)dirName(library,libraryName);else strcpy(libraryName,"Choose a catalog");
  if(destination.id)dirName(destination,targetName);else strcpy(targetName,"Choose a target");
  return;
 }
 dirName(library,libraryName);dirName(destination,targetName);
 for(int j=1;j<=513;j++){
  CInfoPBRec pb;Str255 n;
  OSErr e=catalog(library.vol,library.id,n,j,&pb);
  if(e){if(e!=fnfErr)partial=1;break;}
  if(j==513||count==Limit){partial=1;break;}
  if(is_directory(&pb)||n[0]<5||!validLeaf(n)||memcmp(n+n[0]-3,".shp",4))continue;
  Package *p=items+count;
  p->verified.present=0;
  memcpy(p->leaf,n+1,n[0]);p->leaf[n[0]]=0;p->file=childSpec(library,p->leaf);
  short ref=0;e=FSpOpenDF(&p->file,fsRdPerm,&ref);
  if(!e)e=readExact(ref,p->head,96);
  e=closeRef(&ref,e);
  if(e||!appHeader(p->head)){partial=1;continue;}
  appName(p->name,p->head);p->version=read32(p->head+68);count++;
 }
 qsort(items,count,sizeof(Package),byTitle);
}
static int canInstall(void){
 return count&&destination.id&&!job.active&&(!reviewHash[0]||items[0].verified.present);
}
static int volumeWritable(short vol){
 HParamBlockRec pb;
 memset(&pb,0,sizeof pb);
 pb.volumeParam.ioVolIndex=0;
 pb.volumeParam.ioNamePtr=NULL;
 pb.volumeParam.ioVRefNum=vol;
 return PBHGetVInfoSync(&pb)==noErr && (pb.volumeParam.ioVAtrb&0x8080)==0;
}
static void update(void){
 version=backup=0;
 if(count&&destination.id){
  RecordV1 r;
  if(!installed(destination,items[choice.row].name,0,&r,0))version=read32(r.head+68);
  if(!installed(destination,items[choice.row].name,1,&r,0))backup=read32(r.head+68);
 }
 LabEnable(Catalog,!job.active);LabEnable(Target,!job.active);
#ifdef SHEEP_CENTER
 manualInstallMenu(canInstall());
#endif
 LabEnable(Install,canInstall());LabEnable(Verify,count&&!job.active);
 LabEnable(Rollback,!reviewHash[0]&&version&&backup&&!job.active);LabEnable(Stop,job.active);
 LabRefresh();
}
#include "Review.h"
static void display(void){
 ListPage layout=manualPage(W);
 int top=pageStart(layout,choice.row);
 char b[130];unsigned long fg=LabText();
 boxFill(0,0,W,H,LabSurface());familyHeading("SheepPkg",137,fg);
 font(10,bold,fg);label(16,61,"Catalog");clipped(74,61,227,libraryName);
 label(326,61,"Install into");clipped(403,61,W-440,targetName);
 packageList(15,76,W-30,layout.barY+PageButtonHeight+1-76);
 sprintf(b,"%d releases%s",count,partial?" (partial)":"");
 packageHeading(15,76,254,b);
 packageHeading(269,76,92,"Version");
 packageHeading(361,76,W-376,"Package file");
 for(int i=top;i<count&&i<top+layout.rows;i++){
  int y=pageRowY(layout,i);Package *p=items+i;
  /* A manual package can claim any name. Keep the local package icon
     rather than giving it the identity of a managed release. */
  packageIcon(23,y+2,128);
  font(11,bold,ink);clipped(46,y+14,214,p->name);
  font(10,0,ink);number(351,y+14,p->version);
  clipped(368,y+14,W-395,p->leaf);
  if(i==choice.row)packageFocus(layout.x,y,layout.width,layout.height);
 }
 if(count>layout.rows)pager(layout,top,count,ink);
 bevel(15,226,W-30,96,paper,1);
 if(count){
  Package *p=items+choice.row;
  font(12,bold,ink);clipped(26,245,236,p->name);
  font(10,0,ink);
  label(270,245,"Installed");if(version)number(402,245,version);else label(361,245,"None");
  label(421,245,"Rollback");if(backup)number(W-28,245,backup);else label(W-67,245,"None");
  unsigned long d=read32(p->head+60),r=read32(p->head+64);
  sprintf(b,"%lu data + %lu resource bytes",d,r);label(26,267,b);
  meter(W-267,257,238,12,d,r);
  font(10,0,ink);
  if(choice.digest[0]){label(26,299,"SHA-256");TextFont(4);label(95,299,choice.digest);}
  else label(26,299,"Verify to see the SHA-256 digest.");
 }else{
  font(12,bold,ink);label(26,252,destination.id?"No readable packages here.":"Choose a target folder to list releases.");
  font(11,0,ink);label(26,278,"Choose Catalog to browse a folder of .shp applications.");
 }
 font(12,bold,fg);clipped(15,343,W-34,message);
 if(job.active)meter(16,351,W-34,12,job.done,job.size[0]+job.size[1]-job.done);
 else{font(10,0,fg);label(16,361,"Advanced package tools. Use Software Update for recommended releases.");}
 font(10,0,fg);label(16,379,"Use trusted packages. A checksum detects damage but cannot identify the publisher.");
 if(reviewHash[0])label(16,397,"Single package. Choose Catalog or SheepFetch Downloads to leave this review.");
 else label(16,397,"Command-H opens SheepFetch downloads. Command-U rescans. Escape cancels a transfer.");
}
static void cleanup(void){
 if(!staged)return;
 if(checkStage(stage,destination,&pending)){job.cleanup=1;staged=written=extracted=0;return;}
 FSSpec file=childSpec(stage,"SheepPkg Receipt");
 if(written&&FSpDelete(&file))job.cleanup=1;
 file=childSpec(stage,items[choice.row].name);
 if(extracted&&deleteOwned(&job.owner,&file))job.cleanup=1;
 if(FSpDelete(&pending))job.cleanup=1;
 staged=written=extracted=0;
}
static void result(OSErr e,const char *success){
 if(reviewHash[0]&&(e==BadDigest||e==SourceChanged)){
  items[0].verified.present=0;choice.digest[0]=0;
 }
 if(e==Interrupted)staged=written=extracted=0;else if(e)cleanup();
 if(e==Interrupted)strcpy(message,"Rename recovery incomplete. Inspect the retained folders before continuing.");
 else if(job.cleanup)strcpy(message,"Check the staging folder. Temporary files could not be removed.");
 else if(e==WrongVersion)strcpy(message,reviewHash[0]?"Check the installed version and review a newer release from the same creator.":"Version or creator conflict. Choose a newer release or use Roll Back.");
 else if(reviewHash[0]&&(e==BadDigest||e==SourceChanged))
  strcpy(message,"Package changed or damaged. Verify it in SheepArchive and reopen for review.");
 else if(e==SourceChanged)strcpy(message,"Package changed. Refresh the catalog and verify again.");
 else if(e==BadDigest)strcpy(message,"Checksum mismatch. No release changed.");
 else if(e==Unmanaged)strcpy(message,"Receipt or file identity mismatch. Existing folder preserved.");
 else if(e==TooLarge)strcpy(message,"This release exceeds the 4 MiB readback limit.");
 else if(e==userCanceledErr)strcpy(message,"Canceled. No release changed.");
 else if(e)snprintf(message,sizeof message,"Operation failed (%d). Check the package and destination.",e);
 else strcpy(message,success);
 update();
}
static unsigned idle(void){
 if(!job.active)return 30;
 if(staged&&!reviewTargetOK())return 30;
 OSErr e=parcelStep(&job);
 if(job.active){LabInvalidate(14,348,W-28,20);return 1;}
 if(e){result(e,"");return 30;}
 digestHex(choice.digest,job.hash);
 if(job.mode==CheckOne){
  if(reviewHash[0]&&strcmp(reviewHash,choice.digest)){
   choice.digest[0]=0;result(BadDigest,"");return 30;
  }
  rememberPackage(&items[choice.row].verified,job.hash);
  if(reviewHash[0]){
   result(0,destination.id?"Verified. Install only if you trust this source.":"Verified. Choose Target to select an installation folder.");return 30;
  }
  result(0,"Verified package contents. Compare this digest with a trusted source.");return 30;
 }
 extracted=1;
 if(!matchesPackage(&items[choice.row].verified,job.hash)){
  result(BadDigest,"");return 30;
 }
 if(!reviewTargetOK())return 30;
 e=commitStaged(&job,stage,destination,items[choice.row].name,&pending,&written);
 if(!e)staged=written=extracted=0;
 result(e,"Installed. Verified both forks and saved the receipt.");return 30;
}
static void action(int id){
 if(job.active){if(id==Stop)result(parcelEnd(&job,userCanceledErr),"");return;}
 if(id==Stop||(reviewHash[0]&&id==Rollback))return;
 if(id==Install&&!canInstall()){
  strcpy(message,"Choose Verify and Target before installing.");update();return;
 }
 if(reviewHash[0]&&id==Refresh)id=Verify;
 if(reviewHash[0]&&id==Verify)items[0].verified.present=0;
 if(!(reviewHash[0]&&id==Target))choice.digest[0]=0;
 job.cleanup=0;
 if(id==Depot){
  Folder found,target;
  if(!gt_boot_volume_is_writable()){
   strcpy(message,"The startup disk is locked or read-only. Start up from a writable disk.");
   update();return;
  }
  /* A manual package must never default to the managed Installed tree.
     Clear the old catalog on failure so Install cannot act on a stale row. */
  if(fetchWorkspace("Downloads",0,&found)||fetchWorkspace("Manual Apps",1,&target)){
   library.id=destination.id=0;discover();
   strcpy(message,"Check Documents:SheepFetch or choose a custom Catalog and Target.");update();return;
  }
  library=found;destination=target;discover();update();
  strcpy(message,count?"Documents:SheepFetch. Verify a trusted release before installing.":"No releases yet. In SheepFetch press Command-H and download one.");LabRefresh();return;
 }
 if(id==Refresh||id==Catalog||id==Target){
  if(id!=Refresh&&chooseFolder(id==Target?&destination:&library,id==Target?"Choose installation folder":"Choose package catalog")){
   strcpy(message,"Folder unchanged.");LabRefresh();return;
  }
  if(reviewHash[0]&&id==Target){
   if(inspectDestination(destination,&reviewTarget)){
    destination=(Folder){0};strcpy(targetName,"Choose a target");
    strcpy(message,"Choose a writable Target outside an installed application folder.");update();return;
   }
   dirName(destination,targetName);
   strcpy(message,canInstall()?"Target selected. Install only if you trust this source.":"Choose Verify to check the selected package.");
   update();return;
  }
  if(id==Catalog)destination=(Folder){0};
  discover();strcpy(message,destination.id?"Catalog refreshed.":"Choose Target before installing from this catalog.");update();return;
 }
 if(!count)return;
 Package *p=items+choice.row;OSErr e;
 if(id==Rollback||id==Install){
  if(!gt_boot_volume_is_writable()){
   strcpy(message,"The startup disk is locked or read-only. Start up from a writable disk.");
   update();return;
  }
  if(!volumeWritable(destination.vol)){
   strcpy(message,"The destination disk is locked or read-only. Choose a writable Target.");
   update();return;
  }
 }
 if(id==Rollback){
  RecordV1 rec;
  e=installed(destination,p->name,1,&rec,1);
  if(!e){
   char leaf[48];sprintf(leaf,"%s Previous",p->name);
   FSSpec old=childSpec(destination,leaf);
   e=promote(destination,p->name,&old,1,&rec);
  }
  result(e,"Rolled back. The displaced release is in a Retained folder.");return;
 }
 if(id==Install){
  if(!reviewTargetOK())return;
  if((uint64_t)read32(p->head+60)+read32(p->head+64)>4*1024*1024){result(TooLarge,"");return;}
  if(version>=p->version){result(WrongVersion,"");return;}
  char leaf[32];sprintf(leaf,"Staging %08lx",TickCount());
  pending=childSpec(destination,leaf);stage.vol=destination.vol;
  LONGINT newID=0;e=FSpDirCreate(&pending,smSystemScript,&newID);
  if(e){result(e,"");return;}
  stage.id=newID;staged=1;
 }
 e=parcelStart(&job,id==Install?ExtractOne:CheckOne,p->file,stage,0);
 if(!e&&memcmp(job.head,p->head,96))e=parcelEnd(&job,SourceChanged);
 /* A replaced package can have the same header and a valid new trailer.
    Reject it before the staging file is named and marked as an app. */
 if(!e&&id==Install&&p->verified.present)job.expected=p->verified.hash;
 if(e){result(e,"");return;}
 strcpy(message,id==Install?"Staging and checking both forks...":"Checking the selected package...");update();
}
static void key(int c){
 if(c==27){action(Stop);return;}
 if(job.active)return;
 int i=choice.row;
 if(c==30&&i)i--;else if(c==31&&i+1<count)i++;else return;
 selectPackage(&choice,i);message[0]=0;update();
}
static void click(Point pt){
 if(job.active)return;
 ListPage layout=manualPage(W);
 int i=pageHit(layout,pt.h,pt.v,pageStart(layout,choice.row),count);
 if(i>=0){selectPackage(&choice,i);message[0]=0;update();}
}
#ifdef SHEEP_CENTER
int manualSetup(void){
 W=624;H=414;
#else
int main(void){
 static const LabItem menu[]={{"Catalog...",'O',Catalog},{"SheepFetch Downloads",'H',Depot},{"Target...",'D',Target},{"Install",'I',Install},{"Roll Back",'B',Rollback},{"Verify",'V',Verify},{"Stop",'.',Stop},{"Refresh",'U',Refresh},{"Quit",'Q',LabQuit},{NULL,0,0}};
 if(!LabBeginSized("SheepPkg",&W,&H,624,414,menu))return 1;
 if(!gt_boot_volume_is_writable()){
  gt_alert(kAlertStopAlert,
           (ConstStr255Param)"\pThe startup disk is locked or read-only.",
           (ConstStr255Param)"\pStart up from a writable Mac OS 9 disk before running SheepPkg.");
  return 0;
 }
#endif
 Folder base;if(appFolder(&base))return 1;
 library=sibling(base,"Packages");destination=sibling(base,"Installed");
 /* Setup provides a separate destination, so the practice releases cannot
    collide with the loose SheepMonitor. Prefer an existing download catalog. */
 if(library.id==base.id && destination.id!=base.id)library=sibling(base,"Vault");
#ifdef SHEEP_CENTER
 destination=(Folder){0};
#endif
 const char *names[]={"Catalog...","Target...","Install","Roll Back","Verify","Stop"};
 int stride=(W-144)/6;
 for(int i=0;i<6;i++)if(!LabButton(i+Catalog,names[i],137+stride*i,12,stride-6))return 1;
 discover();update();
 listenReview('ShP1','pkgA',openReview);
 strcpy(message,count?"Select a local package to verify or install manually.":"Choose a catalog or press Command-H for SheepFetch downloads.");
#ifdef SHEEP_CENTER
 return 0;
}
void manualEnter(void){
 if(reviewHash[0]){update();return;}
 discover();update();
 strcpy(message,"Check the catalog and choose Target. Command-D returns to Discover.");
}
int manualBusy(void){return job.active;}
void manualClose(void){
 closeReview('ShP1','pkgA');
 if(job.active){parcelEnd(&job,userCanceledErr);cleanup();}
}
LabActions manualActions(void){return (LabActions){display,action,click,key,idle};}
#else
 LabRun((LabActions){display,action,click,key,idle});
 closeReview('ShP1','pkgA');
 if(job.active){parcelEnd(&job,userCanceledErr);cleanup();}
 return 0;
}
#endif

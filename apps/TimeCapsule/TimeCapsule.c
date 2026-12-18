/* Each verified directory and its receipt form one immutable journal entry.
   A rename publishes a complete entry without displacing any earlier copy. */
#include "LabKit.h"
#include "Family.h"
#include "Install.h"
#include "Reveal.h"

enum { Publish=1,Stage,Recover,Inspect,ShowFile,Reload,DraftOnly,Older,Newer,Limit=64 };
static short W=700,H=430;
static const char *name="SheepMonitor";
#include "MonitorPins.h"
/* A saved entry and its source archive must pass the same version-specific
   allowlist. Neither the saved receipt nor the filename can add a pin. */
static int trustedPractice(uint32_t version,const char *hex){
 if(version<1||version>2)return 0;
 for(unsigned i=version-1;i<sizeof priorPins/sizeof priorPins[0];i+=2)
  if(!strcmp(hex,priorPins[i]))return 1;
 return !strcmp(hex,pins[version-1]);
}
static Folder vault;
static int offset,selected=1,entries,pending,versions[Limit+1],state,readyVersion;
static char statusLine[180];
static Parcel work;
static FSSpec package(int v){
 char leaf[28];sprintf(leaf,"Monitor %d.shp",v);return childSpec(vault,leaf);
}
static FSSpec journal(int n){
 char leaf[28];sprintf(leaf,"Entry %03d",n);return childSpec(vault,leaf);
}
static OSErr locate(void){
 Folder base;
 OSErr e=appFolder(&base);
 if(e)return e;
 FSSpec f=childSpec(base,"Vault");
 e=openDirectory(&f,&vault);
#ifdef SHEEP_MANAGED
 /* The manager isolates each executable in Installed:<app>. The practice
    data lives beside those folders and survives application replacement. */
 if(e==fnfErr){
  CInfoPBRec pb;Str255 name;
  e=catalog(base.vol,base.id,name,-1,&pb);
  if(e)return e;
  if(name[0]!=11||memcmp(name+1,"TimeCapsule",11))return fnfErr;
  Folder parent={base.vol,pb.dirInfo.ioDrParID};
  f=childSpec(parent,"Vault");
  return openDirectory(&f,&vault);
 }
#endif
 return e;
}
static OSErr checkedRecord(FSSpec file,RecordV1 *r,int *version,int verify,Folder *folder){
 Folder dir;
 OSErr e=openDirectory(&file,&dir);
 if(!e)e=receipt(dir,name,r);
 if(e)return e;
 uint32_t v=read32(r->head+68);
 char hex[65];digestHex(hex,r->hash);
 if(!trustedPractice(v,hex))return Unmanaged;
 if(verify&&(e=validateApp(dir,name,r)))return e;
 *version=(int)v;
 if(folder)*folder=dir;
 return 0;
}
static OSErr scan(void){
 entries=pending=readyVersion=0;
 OSErr e=locate();
 if(e)return e;
 RecordV1 r;CInfoPBRec pb;
 int gap=0;
 for(int i=1;i<=Limit;i++){
  FSSpec f=journal(i);e=fileInfo(&f,&pb);
  if(e==fnfErr){gap=1;continue;}
  if(e||gap)return Unmanaged;
  e=checkedRecord(f,&r,versions+i,0,NULL);
  if(e)return Unmanaged;
  entries=i;
 }
 if(entries){
  e=checkedRecord(journal(entries),&r,versions+entries,1,NULL);
  if(e)return e;
 }
 for(int i=1;i<=2;i++){
  FSSpec f=childSpec(vault,i==1?"Draft":"Ready");
  e=fileInfo(&f,&pb);
  if(e==fnfErr)continue;
  if(e||pending)return Unmanaged;
  pending=i;
  e=checkedRecord(f,&r,&readyVersion,1,NULL);
  if(e)return Unmanaged;
 }
 return 0;
}
static void refresh(void){
 LabEnable(Older,!state&&offset+5<entries);
 LabEnable(Newer,!state&&offset>0);
 LabEnable(Publish,!state&&!pending&&entries<Limit);
 LabEnable(Stage,!state&&!pending&&entries<Limit);
 LabEnable(Recover,!state&&pending&&entries<Limit);
 LabEnable(ShowFile,!state&&entries);
 LabEnable(Inspect,!state);
 LabRefresh();
}
static void reload(void){
 offset=0;state=scan();
 if(state)snprintf(statusLine,sizeof statusLine,"Vault unavailable or inconsistent (%d). Preserved all files.",state);
 else if(pending)sprintf(statusLine,"Interrupted at %s. Recover will commit version %d.",pending==1?"Draft":"Ready",readyVersion);
 else strcpy(statusLine,entries?"Latest installation verified. Choose another release or show it in Finder.":"Select a release to create the first journal entry.");
 refresh();
}
static OSErr stream(int mode,Folder dest,RecordV1 *rec){
 OSErr e=parcelStart(&work,mode,package(selected),dest,0);
 if(e)return e;
 if(!appHeader(work.head)||memcmp(work.head+8,"\014SheepMonitor",13)||
    memcmp(work.head+44,"MnL1",4)||read32(work.head+68)!=(uint32_t)selected||
    (uint64_t)work.size[0]+work.size[1]>4*1024*1024)return parcelEnd(&work,BadParcel);
 while(work.active&&!e)e=parcelStep(&work);
 if(e)return e;
 char hex[65];digestHex(hex,work.hash);
 if(!trustedPractice(selected,hex))return BadDigest;
 memcpy(rec->head,work.head,96);memcpy(rec->hash,work.hash,32);
 return 0;
}
static OSErr stageRelease(void){
 FSSpec draft=childSpec(vault,"Draft");
 LONGINT id=0;
 OSErr e=FSpDirCreate(&draft,smSystemScript,&id);
 Folder dir={vault.vol,id};
 RecordV1 r;
 if(!e)e=stream(ExtractOne,dir,&r);
 if(!e)e=validateApp(dir,name,&r);
 if(!e)e=writeReceipt(dir,&r);
 return e;
}
static OSErr advance(int finish){
 RecordV1 r;int version;
 FSSpec draft=childSpec(vault,"Draft"),ready=childSpec(vault,"Ready"),next=journal(entries+1);
 OSErr e=0;
 if(pending!=2){
  e=checkedRecord(draft,&r,&version,1,NULL);
  if(!e)e=FSpRename(&draft,ready.name);
 }
 if(!e&&finish){
  e=checkedRecord(ready,&r,&version,1,NULL);
  if(!e)e=FSpRename(&ready,next.name);
 }
 return e;
}
static void command(int id){
 if(id==Older||id==Newer){
  if(!state&&id==Older&&offset+5<entries)offset+=5;
  if(!state&&id==Newer&&offset>=5)offset-=5;
  refresh();return;
 }
 reload();
 if(state||id==Reload)return;
 RecordV1 r;OSErr e=0;
 if(id==ShowFile&&entries){
  Folder here;
  e=checkedRecord(journal(entries),&r,versions+entries,1,&here);
  if(!e)e=LabReveal(here.vol,here.id,name);
  if(!e)strcpy(statusLine,"Selected in Finder. Press Command-O to launch the verified copy.");
 }else if(id==Inspect){
  e=stream(CheckOne,vault,&r);
  if(!e)sprintf(statusLine,"Version %d verified. Both forks match the trusted digest.",selected);
 }else{
  if(entries==Limit||(id==Recover?!pending:pending))return;
  if(id!=Recover){
   e=stream(CheckOne,vault,&r);
   if(!e)e=stageRelease();
  }
  if(!e&&id!=DraftOnly)e=advance(id!=Stage);
  reload();
  if(!e&&!state&&!pending)sprintf(statusLine,"Entry %03d committed. Version %d verified in both forks.",entries,versions[entries]);
 }
 if(e==BadDigest)strcpy(statusLine,"Checksum mismatch. Refused the release and kept the existing journal.");
 else if(e)snprintf(statusLine,sizeof statusLine,"Operation stopped (%d). Inspect Vault before retrying.",e);
 refresh();
}
static void vaultPaint(void){
 char b[130];unsigned long fg=LabText();
 boxFill(0,0,W,H,LabSurface());
 familyBar(W,172,"TimeCapsule","Practice Vault");
 font(10,0,fg);label(16,62,"SheepMonitor    /    Practice releases only");
 boxFill(16,70,260,271,paper);
 boxFill(284,70,W-300,271,FamilyMist);
 boxFill(16,70,260,26,FamilyNight);boxFill(284,70,W-300,26,FamilyNight);
 font(10,bold,paper);label(29,88,"RELEASES");label(300,88,"INSTALLATION JOURNAL");
 for(int v=1;v<=2;v++){
  int y=96+(v-1)*43;unsigned long bg=v==selected?FamilySky:v%2?paper:0xf1f4f8;
  boxFill(16,y,260,43,bg);font(12,bold,v==selected?paper:ink);
  sprintf(b,"SheepMonitor   %d",v);label(29,y+18,b);
  font(10,0,v==selected?paper:muted);
  label(29,y+34,v==1?"Original release":"Updated release");
 }
 font(10,bold,muted);label(29,246,"SELECTED ARCHIVE");
 if(!state){
  FSSpec file=package(selected);CInfoPBRec info;
  if(!fileInfo(&file,&info)){
   sprintf(b,"Monitor %d.shp",selected);font(12,bold,ink);label(29,269,b);
   number(261,269,(uint32_t)info.hFileInfo.ioFlLgLen);
   font(10,0,muted);label(29,292,"Accepted SHA-256 prefixes");
   font(10,0,ink);TextFont(4);sprintf(b,"%.9s / %.9s / %.9s",pins[selected-1],priorPins[selected+1],priorPins[selected-1]);label(29,313,b);
  }
 }
 if(entries&&!state){
  RecordV1 r;int v;
  if(!checkedRecord(journal(entries),&r,&v,0,NULL)){
   font(16,bold,ink);sprintf(b,"SheepMonitor  %d",v);label(301,125,b);
   font(10,bold,grape);label(W-129,124,"CURRENT");
   unsigned long d=read32(r.head+60),s=read32(r.head+64);
   meter(301,140,W-335,11,d,s);
   font(10,0,muted);sprintf(b,"%lu data + %lu resource bytes",d,s);label(301,169,b);
  }
 }else{font(12,bold,ink);label(301,133,state?"Check the Vault folder":"No installations yet");}
 boxFill(301,181,W-335,1,0xb7c7d7);
 int j=0;
 for(int i=entries-offset;i>0&&j<5;i--,j++){
  int y=203+21*j;
  if(j)boxFill(309,y-23,1,14,FamilySky);
  boxFill(306,y-9,7,7,i==entries?FamilySage:FamilySky);
  font(10,j?0:bold,ink);sprintf(b,"Entry %03d",i);label(324,y,b);
  sprintf(b,"Version %d",versions[i]);label(416,y,b);
  label(W-140,y,i==1?"First install":versions[i]<versions[i-1]?"Restore":versions[i]==versions[i-1]?"Reinstall":"Upgrade");
 }
 font(10,bold,pending?0x8c4a12:muted);
 if(offset&&entries-offset==1)strcpy(b,"History    /    First entry");
 else if(offset)sprintf(b,"History    /    Entries %d to %d",entries-offset,entries-offset>4?entries-offset-4:1);
 else if(pending)sprintf(b,"%s    /    Version %d awaiting recovery",pending==1?"Draft":"Ready",readyVersion);
 else sprintf(b,"%d of %d entries    /    Earlier copies retained",entries,Limit);
 label(301,326,b);
 font(12,bold,fg);clipped(16,362,W-33,statusLine);
 font(10,0,fg);label(16,376,"Stage pauses before commit. Recover finishes the installation. Earlier copies stay in Vault.");
 familyFooter(W,H,state?"Check Vault before retrying.":pending?"Recovery required. Earlier copies remain available.":"1 or 2 selects a release. Command-[ and ] browse history.",state?FamilyRust:pending?FamilyHoney:FamilySage);
}
static void key(int c){
 if(c>='1'&&c<='2'){selected=c-'0';reload();}
 else if(c==30&&selected>1){selected--;reload();}
 else if(c==31&&selected<2){selected++;reload();}
 else if(c=='i')command(Publish);
 else if(c=='s')command(Stage);
 else if(c=='r')command(Recover);
 else if(c=='v')command(Inspect);
 else if(c=='f')command(ShowFile);
 else if(c=='u')command(Reload);
 else if(c=='d')command(DraftOnly);
}
static void click(Point p){
 if(p.h>=16&&p.h<276&&p.v>=96&&p.v<182){selected=1+(p.v-96)/43;reload();}
}
int main(void){
 static const LabItem menu[]={{"Install",'I',Publish},{"Stage",'S',Stage},{"Recover",'R',Recover},{"Verify",'V',Inspect},{"Show Current",'F',ShowFile},{"Refresh",'U',Reload},{"Pause at Draft",'D',DraftOnly},{"Older entries",'[',Older},{"Newer entries",']',Newer},{"Quit",'Q',LabQuit},{NULL,0,0}};
 if(!LabBeginSized("TimeCapsule",&W,&H,624,412,menu))return 1;
 const char *labels[]={"Install","Stage","Recover","Verify","Show Current"};
 int stride=(W-300)/4;
 for(int i=0;i<5;i++)if(!LabButton(i+1,labels[i],172+i*stride,12,i==4?112:stride-8))return 1;
 LabButton(Older,"Older",28,195,108);LabButton(Newer,"Newer",150,195,108);
 reload();LabRun((LabActions){vaultPaint,command,click,key,NULL});
 return 0;
}

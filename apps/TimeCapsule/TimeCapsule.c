/* Each verified directory and its receipt form one immutable journal entry.
   A rename publishes a complete entry without displacing any earlier copy. */
#include "LabKit.h"
#include "Family.h"
#include "Install.h"
#include "Reveal.h"

enum { Publish=1,Stage,Recover,Inspect,ShowFile,Reload,DraftOnly,Older,Newer,Preview,Restore,Limit=64 };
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
#include "History.h"
#include "Recovery.h"
static Recovery recovery;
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
/* Identify the first item that prevents a safe recovery. Never repair
   the Vault automatically or silently skip a broken entry. */
static char problem[48],advice[96];
static OSErr blocked(const char *item,const char *next,OSErr error){
 snprintf(problem,sizeof problem,"%s",item);
 snprintf(advice,sizeof advice,"%s",next);
 return error;
}
static OSErr scan(void){
 recovery=(Recovery){0};
 entries=pending=readyVersion=0;
 OSErr e=locate();
 if(e)return blocked("Vault","Check the Vault folder and disk.",e);
 RecordV1 r;CInfoPBRec pb;
 int gap=0;char item[32];
 for(int i=1;i<=Limit;i++){
  FSSpec f=journal(i);e=fileInfo(&f,&pb);
  if(e==fnfErr){if(!gap)gap=i;continue;}
  sprintf(item,"Entry %03d",i);
  if(e)return blocked(item,"Cannot read entry. Check the disk.",e);
  if(gap){
   sprintf(item,"Entry %03d",gap);
   return blocked(item,"Entry missing. Check your backup.",Unmanaged);
  }
  e=checkedRecord(f,records+i,versions+i,0,NULL);
  if(e)return blocked(item,"Compare SheepPkg Receipt with your backup.",e);
  entries=i;
 }
 if(entries){
  e=checkedRecord(journal(entries),records+entries,versions+entries,1,NULL);
  if(e){
   sprintf(item,"Entry %03d",entries);
   return blocked(item,"Cannot verify SheepMonitor. Check your backup.",e);
  }
 }
 for(int i=1;i<=2;i++){
  FSSpec f=childSpec(vault,i==1?"Draft":"Ready");
  e=fileInfo(&f,&pb);
  if(e==fnfErr)continue;
  const char *leaf=i==1?"Draft":"Ready";
  if(e)return blocked(leaf,"Cannot read folder. Check the disk.",e);
  if(pending)return blocked("Draft and Ready","Both stages exist. Check your backup.",Unmanaged);
  pending=i;
  e=checkedRecord(f,&r,&readyVersion,1,NULL);
  if(e)return blocked(leaf,"Check SheepMonitor and SheepPkg Receipt.",e);
 }
 if(pending)recovery=(Recovery){vault,entries,pending,r};
 return 0;
}
static void refresh(void){
 LabPaletteRefresh(&inspector);
 /* Restore never shares a hit rectangle with an operation that writes.
    Another click after committing can only page through history. */
 LabVisible(Older,!preview);
 LabVisible(Newer,!preview);
 LabVisible(Restore,preview);
 LabEnable(Reload,!preview);
 LabEnable(Restore,preview);
 LabEnable(Preview,!state&&!pending&&focus>0&&focus<entries&&entries<Limit);
 LabTitle(Preview,preview?"Cancel":"Preview...");
 LabEnable(DraftOnly,!preview&&!state&&!pending&&entries<Limit);
 LabEnable(Older,!preview&&!state&&offset+5<entries);
 LabEnable(Newer,!preview&&!state&&offset>0);
 LabEnable(Publish,!preview&&!state&&!pending&&entries<Limit);
 LabEnable(Stage,!preview&&!state&&!pending&&entries<Limit);
 LabEnable(Recover,!state&&pending&&entries<Limit);
 LabEnable(ShowFile,!preview&&!state&&entries);
 LabEnable(Inspect,!preview&&!pending&&!state);
 LabRefresh();
}
static void reload(void){
 offset=preview=0;state=scan();focus=state?0:entries;
 if(state)snprintf(statusLine,sizeof statusLine,"%s (%d). %s",problem,state,advice);
 else if(pending)sprintf(statusLine,"Interrupted at %s. Recover will commit version %d.",pending==1?"Draft":"Ready",readyVersion);
 else strcpy(statusLine,entries?"Latest installation verified. Choose another release or show it in Finder.":"Select a release to create the first journal entry.");
 refresh();
}
static OSErr stream(int version,int mode,Folder dest,RecordV1 *rec){
 OSErr e=parcelStart(&work,mode,package(version),dest,0);
 if(e)return e;
 if(!appHeader(work.head)||memcmp(work.head+8,"\014SheepMonitor",13)||
    memcmp(work.head+44,"MnL1",4)||read32(work.head+68)!=(uint32_t)version||
    (uint64_t)work.size[0]+work.size[1]>4*1024*1024)return parcelEnd(&work,BadParcel);
 while(work.active&&!e)e=parcelStep(&work);
 if(e)return e;
 char hex[65];digestHex(hex,work.hash);
 if(!trustedPractice(version,hex))return BadDigest;
 memcpy(rec->head,work.head,96);memcpy(rec->hash,work.hash,32);
 return 0;
}
static OSErr stageRelease(int version,const RecordV1 *expected){
 FSSpec draft=childSpec(vault,"Draft");
 LONGINT id=0;
 OSErr e=FSpDirCreate(&draft,smSystemScript,&id);
 Folder dir={vault.vol,id};
 RecordV1 r;
 if(!e)e=stream(version,ExtractOne,dir,&r);
 if(!e&&memcmp(&r,expected,sizeof r))e=SourceChanged;
 if(!e)e=validateApp(dir,name,&r);
 if(!e)e=writeReceipt(dir,&r);
 return e;
}
static OSErr advance(int finish,const RecordV1 *expected){
 RecordV1 r;int version;
 FSSpec draft=childSpec(vault,"Draft"),ready=childSpec(vault,"Ready"),next=journal(entries+1);
 OSErr e=0;
 if(pending!=2){
  e=checkedRecord(draft,&r,&version,1,NULL);
  if(!e&&expected&&memcmp(&r,expected,sizeof r))e=SourceChanged;
  if(!e)e=FSpRename(&draft,ready.name);
 }
 if(!e&&finish){
  e=checkedRecord(ready,&r,&version,1,NULL);
  if(!e&&expected&&memcmp(&r,expected,sizeof r))e=SourceChanged;
  if(!e)e=FSpRename(&ready,next.name);
 }
 return e;
}
static void chooseEntry(int i){
 if(state||preview||i<1||i>entries)return;
 focus=i;offset=(entries-i)/5*5;
 snprintf(statusLine,sizeof statusLine,"Viewing entry %03d. Current entry %03d and release selection unchanged.",i,entries);
 refresh();
}

/* Check against the displayed snapshot before preview and again before
   writing. A different trusted build of the same version is not a match. */
static void restoreEntry(int commit){
 if(state||pending||focus<1||focus>=entries||entries==Limit)return;
 int target=focus,latest=entries,v=versions[target],actual;
 RecordV1 want=records[target],current=records[latest],copy;
 Folder original=vault;
 OSErr e=scan();
 if(!e&&(pending||entries!=latest||vault.vol!=original.vol||vault.id!=original.id||
         memcmp(records+latest,&current,sizeof current)))e=SourceChanged;
 if(!e)e=checkedRecord(journal(target),&copy,&actual,1,NULL);
 if(!e&&memcmp(&copy,&want,sizeof copy))e=SourceChanged;
 if(!e)e=stream(v,CheckOne,vault,&copy);
 if(!e&&memcmp(&copy,&want,sizeof copy))e=WrongVersion;
 if(!e&&commit)e=stageRelease(v,&want);
 if(!e&&commit)e=advance(1,&want);
 if(e||commit){
  reload();
  if(!state&&!pending){
   if(e)snprintf(statusLine,sizeof statusLine,"Restore stopped (%d). Check entry %03d and Monitor %d.shp.",e,target,v);
   else snprintf(statusLine,sizeof statusLine,"Restored entry %03d as entry %03d. Earlier copies kept.",target,entries);
  }
 }else{
  preview=1;
  snprintf(statusLine,sizeof statusLine,"Restore entry %03d as entry %03d? Choose Restore or Cancel.",target,entries+1);
 }
 refresh();
}
static void command(int id){
 if(preview){
  if(id==Restore)restoreEntry(1);
  else if(id==Preview){preview=0;chooseEntry(focus);}
  return;
 }
 if(id==Restore||(id==Inspect&&pending))return;
 if(id==Preview){restoreEntry(0);return;}
 if(id==Older||id==Newer){
  if(!state&&id==Older&&offset+5<entries)offset+=5;
  if(!state&&id==Newer&&offset>=5)offset-=5;
  chooseEntry(entries-offset);return;
 }
 /* Disabled menu items also have single-key shortcuts. Rechecking an
    invalid Vault must never turn that keystroke into a write. */
 int wasBlocked=state!=0||((id==Publish||id==Stage||id==DraftOnly)&&
                          (pending||entries==Limit));
 Recovery shown=recovery;
 reload();
 if(state||wasBlocked||id==Reload)return;
 if(id==Recover&&!sameRecovery(&shown,&recovery)){
  if(pending)strcpy(statusLine,"Recovery changed. Review the new stage before pressing R again.");
  else strcpy(statusLine,"Nothing to recover. Check the latest entry.");
  refresh();return;
 }
 RecordV1 r;OSErr e=0;
 if(id==ShowFile&&entries){
  Folder here;
  e=checkedRecord(journal(entries),&r,versions+entries,1,&here);
  if(!e)e=LabReveal(here.vol,here.id,name);
  if(!e)strcpy(statusLine,"Selected in Finder. Press Command-O to launch the verified copy.");
 }else if(id==Inspect){
  e=stream(selected,CheckOne,vault,&r);
  if(!e)sprintf(statusLine,"Version %d verified. Both forks match the trusted digest.",selected);
 }else{
  if(id!=Recover&&id!=Stage&&id!=DraftOnly&&id!=Publish)return;
  if(entries==Limit||(id==Recover?!pending:pending))return;
  if(id!=Recover){
   e=stream(selected,CheckOne,vault,&r);
   if(!e)e=stageRelease(selected,&r);
  }
  if(!e&&id!=DraftOnly)e=advance(id!=Stage,id==Recover?&shown.receipt:&r);
  reload();
  if(!e&&!state&&!pending)sprintf(statusLine,"Entry %03d committed. Version %d verified in both forks.",entries,versions[entries]);
 }
 if(state)return;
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
 font(10,bold,paper);label(29,88,preview?"RESTORE SOURCE":pending?"RECOVERY SOURCE":"RELEASES");label(300,88,"INSTALLATION JOURNAL");
 int target=preview?versions[focus]:pending?readyVersion:selected;
 for(int v=1;v<=2;v++){
  int y=96+(v-1)*43;unsigned long bg=v==target?FamilySky:v%2?paper:0xf1f4f8;
  boxFill(16,y,260,43,bg);font(12,bold,v==target?paper:ink);
  sprintf(b,"SheepMonitor   %d",v);label(29,y+18,b);
  font(10,0,v==target?paper:muted);
  label(29,y+34,v==1?"Original release":"Updated release");
 }
 familyRule(26,196,240);
 font(10,bold,muted);label(29,218,preview?"RESTORE PREVIEW":pending?"RECOVERY":"INSTALL PREVIEW");
 if(!state){
  font(12,bold,ink);
  if(entries==Limit)strcpy(b,"Journal full");
  else snprintf(b,sizeof b,"Entry %03d    /    Version %d",entries+1,target);
  label(29,243,b);
  font(11,0,ink);
  if(preview)snprintf(b,sizeof b,"Matches entry %03d in both forks.",focus);
  else if(pending)snprintf(b,sizeof b,"%s is ready for recovery.",pending==1?"Draft":"Ready");
  else snprintf(b,sizeof b,"Source    Monitor %d.shp",selected);
  label(29,266,b);
  if(entries)snprintf(b,sizeof b,"Keeps entry %03d (version %d).",entries,versions[entries]);
  else strcpy(b,"No earlier copies.");
  label(29,288,b);
  font(10,0,muted);snprintf(b,sizeof b,"%d of %d journal entries used",entries,Limit);
  label(29,321,b);
 }
 if(entries&&!state){
  font(14,bold,ink);
  snprintf(b,sizeof b,"Current    %03d    /    Version %d",entries,versions[entries]);label(298,122,b);
  font(10,0,muted);label(298,142,preview?"Verified against the highlighted entry.":"Select an entry to inspect its receipt.");
 }else{font(12,bold,ink);label(298,129,state?problem:"No installations yet");}
 if(!state)for(int j=0;j<5&&entries-offset>j;j++){
  int i=entries-offset-j,y=151+j*26;
  boxFill(293,y,W-319,26,i==focus?labSelection(0):j%2?FamilyMist:paper);
  unsigned long color=i==focus?labSelection(1):ink;
  font(11,i==focus?bold:0,color);
  snprintf(b,sizeof b,"Entry %03d",i);label(301,y+18,b);
  snprintf(b,sizeof b,"Version %d",versions[i]);label(395,y+18,b);
  label(W-124,y+18,i==entries?"Current":changeAt(i));
 }
 if(!state&&entries){
  font(10,0,ink);snprintf(b,sizeof b,"Page %d of %d",offset/5+1,(entries+4)/5);
  label(298,296,b);
 }
 font(12,bold,fg);clipped(16,362,W-33,statusLine);
 font(10,0,fg);label(16,376,state?"Keep Vault intact. Check your backup, then press Command-U to retry.":preview?"Restore creates a new entry from the matching package. Escape cancels.":
     "Stage pauses before commit. Recover finishes the installation. Earlier copies stay in Vault.");
 familyFooter(W,H,state?"Keep Vault intact. Command-U checks again.":preview?"Review the highlighted source before restoring.":pending?"Recovery required. Earlier copies remain available.":"1 or 2 selects a release. Left and Right browse entries.",state?FamilyRust:pending?FamilyHoney:FamilySage);
}
static void key(int c){
 if(preview){if(c==27)command(Preview);return;}
 if(c==28){chooseEntry(focus-1);return;}
 if(c==29){chooseEntry(focus+1);return;}
 if(pending&&(c=='1'||c=='2'||c==30||c==31))return;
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
 if(preview)return;
 if(p.h>=293&&p.h<W-26&&p.v>=151&&p.v<281){
  chooseEntry(entries-offset-(p.v-151)/26);return;
 }
 if(!pending&&p.h>=16&&p.h<276&&p.v>=96&&p.v<182){selected=1+(p.v-96)/43;reload();}
}
int main(void){
 static const LabItem menu[]={{"Install",'I',Publish},{"Stage",'S',Stage},{"Recover",'R',Recover},{"Verify",'V',Inspect},{"Show Current",'F',ShowFile},{"Refresh",'U',Reload},{"Pause at Draft",'D',DraftOnly},{"Older entries",'[',Older},{"Newer entries",']',Newer},{"Preview Entry...",'P',Preview},{"Restore Entry",'Y',Restore},{"Quit",'Q',LabQuit},{NULL,0,0}};
 if(!LabBeginSized("TimeCapsule",&W,&H,624,412,menu))return 1;
 const char *labels[]={"Install","Stage","Recover","Verify","Show Current"};
 int stride=(W-300)/4;
 for(int i=0;i<5;i++)if(!LabButton(i+1,labels[i],172+i*stride,12,i==4?112:stride-8))return 1;
 if(!LabButton(Older,"Older",295,305,83)||!LabButton(Newer,"Newer",384,305,83)||
    !LabButton(Preview,"Preview...",W-142,305,114)||!LabButton(Restore,"Restore",295,305,172))return 1;
 openInspector();
 reload();LabRun((LabActions){vaultPaint,command,click,key,NULL});
 return 0;
}

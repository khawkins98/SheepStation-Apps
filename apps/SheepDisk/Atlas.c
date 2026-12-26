#include "LabKit.h"
#include "Record.h"
#include "Handoff.h"
#include "Family.h"
#include "LabSave.h"
#include "Reveal.h"
#include "Station.h"
#include <stdio.h>
#include <stdlib.h>
#include "CatalogUsage.h"
#include "FileDrop.h"
#include "UsageFolder.h"
typedef UsageBytes Bytes;
typedef UsageNode Node;
enum { Up=1,Scan,Stop,Mode,Choose,Export,Order,ShowItem,SaveTree,LoadTree,DiffTree,Changes,DiskInfo,HostReport,Scroll,SwitchView,FindScout,OpenSelection };
static short W=714,H=496;
#include "ChangePage.h"
#include "Pager.h"
static ListPage changePage;
static Usage scan;
static int initialMap,tiles;
static void selectNode(int);
static void outlineRange(void);
static Node *nodes=scan.items;
static int order[UsageLimit],size,n,scope,selected,mode,running,alphabetic;
static short volume;
static long home;
static char status[120],notice[120],rootName[256]="Application folder";
static unsigned long began,findTick;
static char prefix[256];
#include "Investigation.h"
#include "HostReport.h"
static Bytes weight(int i){return (mode==2?0:nodes[i].d)+(mode==1?0:nodes[i].r);}
static int compare(const void *p,const void *q){
 int a=*(const int*)p,b=*(const int*)q;
 if(alphabetic)return strcmp(nodes[a].name,nodes[b].name);
 return weight(a)==weight(b)?strcmp(nodes[a].name,nodes[b].name):weight(a)>weight(b)?-1:1;
}
static void format(Bytes v,char *s){
 char buf[40];int j=0;
 do{if(j%4==3)buf[j++]=',';buf[j++]='0'+v%10;v/=10;}while(v);
 while(j)*s++=buf[--j];
 *s=0;
}
/* Retro68's compact printf does not consume 64-bit integer arguments here.
   Reuse the exact integer formatter rather than narrowing fork totals. */
static void decimal(Bytes value,char *out){
 char grouped[40];format(value,grouped);
 for(char *p=grouped;*p;p++)if(*p!=',')*out++=*p;
 *out=0;
}
static void list(void){
 n=0;selected=scope;prefix[0]=notice[0]=0;
 for(int i=1;i<size;i++)if(nodes[i].parent==scope)order[n++]=i;
 qsort(order,n,sizeof(int),compare);
 LabEnable(FindScout,!running&&!offline&&!showing);LabEnable(OpenSelection,0);
 LabEnable(Up,!running&&scope!=0);LabEnable(Stop,running);LabEnable(Scan,!running&&!offline);
 LabEnable(Choose,!running);LabEnable(Export,!running);
 LabEnable(ShowItem,0);LabEnable(SwitchView,!running&&!showing);outlineRange();LabEnable(Mode,!running);LabEnable(Order,!running);
 LabEnable(SaveTree,!running&&completeUsage(&scan));LabEnable(LoadTree,!running);
 LabEnable(DiffTree,!running&&completeUsage(&scan));LabEnable(Changes,!running&&compared);
 LabRefresh();
}
static void begin(void){
 initialMap=0;
 showing=compared=offline=0;
 usageStart(&scan,volume,home,rootName);
 if(catalogIdentity(&scan))strcpy(rootName,scan.items[0].name);
 if(pinned&&!sameRoot(&baseline,&scan))pinned=0;
 size=1;scope=0;
 notice[0]=0;began=TickCount();running=1;strcpy(status,"Scanning...");list();
}
static void finish(void){
 size=scan.count;running=0;
 snprintf(status,sizeof status,"%s / %d entries / %d skipped / %d unknown / %lu ticks",
          scan.state,size-1,scan.skipped,scan.unknown,TickCount()-began);list();
 if(pinned&&completeUsage(&scan))compareTo(&baseline);
}
static void preparePalette(void);
static unsigned idle(void){
 /* Create the palette after LabRun shows and selects the document. */
 static int started;
 if(!started){started=1;preparePalette();}
 recordIdle();
 if(!running)return 30;
 usageStep(&scan,catalogItem,32);size=scan.count;
 if(scan.state){finish();return 30;}
 snprintf(status,sizeof status,"Scanning  /  %d entries  /  Escape to stop",size-1);
 LabInvalidate(0,H-84,W,40);return 1;
}
static void layout(int a,int z,int x,int y,int w,int h,Bytes total){
 if(a>=z||!total||!w||!h)return;
 if(a+1==z){Node *v=nodes+order[a];v->x=x;v->y=y;v->w=w;v->h=h;return;}
 int k=a;Bytes left=0;
 /* Split at the nearer side of the midpoint item. Always taking it
    can leave a narrow strip for a sibling almost as large. */
 while(k<z-1&&left<total-left){
  Bytes next=weight(order[k]);
  if(left&&left>total-left-next)break;
  left+=next;k++;
 }
 int across=w>=h,span=across?w:h;
 int cut=(int)((double)span*left/total+.5);
 layout(a,k,x,y,across?cut:w,across?h:cut,left);
 layout(k,z,x+(across?cut:0),y+(across?0:cut),across?w-cut:w,across?h:h-cut,total-left);
}
#include "Map.h"
#include "Outline.h"
#include "Palette.h"
static void draw(void){
 unsigned long fg=LabText();char buf[160],value[42];
 boxFill(0,0,W,H,LabSurface());familyBar(W,124,"SheepDisk",showing?"Changes":offline?"Snapshot":tiles?"Disk map":"Outline");
 font(12,bold,fg);drawPath(fg);
 font(12,0,fg);format(weight(scope),value);sprintf(buf,"%s  /  %s bytes",mode==1?"Data":mode==2?"Resource":"Both forks",value);
 label(W-16-TextWidth(buf,0,strlen(buf)),63,buf);
 bevel(14,75,W-28,H-226,showing||tiles||running?FamilyNight:paper,1);
 if(tiles)for(int j=0;j<n;j++)nodes[order[j]].w=0;
 if(showing)drawChanges();
 else if(!running&&!tiles)drawOutline();
 else if(!running)layout(0,n,16,77,W-32,H-230,weight(scope));
 if(tiles&&!showing&&!running)for(int j=0;j<n;j++)drawTile(order[j]);
 if(!showing&&(running||(tiles&&!weight(scope)))){font(12,0,paper);label(36,112,running?"Reading catalog...":"No bytes for this view. Try another fork or go back.");}
 drawInspector();
 refreshPalette();
 /* On a compact desktop another utility can cover the lower status line.
    Keep completed action feedback above it without hiding scan progress. */
 char *feedback=recordNotice(notice);
 int first=W==624&&!running&&feedback[0];
 int row=first?H-50:H-68;
 boxFill(16,H-85,W-32,1,shade);font(10,0,fg);clipped(16,row,W-164,status);
 clipped(16,first?H-68:H-50,W-32,feedback);
 sprintf(buf,"%d / %s",n,alphabetic?"Name":"Size");label(W-134,row,buf);
 boxFill(16,H-42,W-32,1,shade);
 font(10,bold,fg);label(16,H-17,"Snapshots");font(10,0,fg);
 if(!feedback[0]&&!running&&!showing&&!tiles)
  clipped(16,H-50,W-32,"Return opens a folder. Left goes back. Control-click for actions including Search in Scout.");
}
#include "Commands.h"
/* A chosen FSSpec describes the folder entry, so resolve its catalog ID before
   replacing the root. Cancellation and lookup errors retain the current map. */
static void choose(void){
 LabOptions options;LabReply reply;GrafPtr port;FSSpec file;
 memset(&options,0,sizeof options);memset(&reply,0,sizeof reply);
 OSErr e=NavGetDefaultDialogOptions(&options.api);
 if(!e){
  options.api.dialogOptionFlags&=~(1UL<<7) /* Navigation.h: kNavAllowMultipleFiles */;
  LabPString(options.api.windowTitle,"Choose a folder to map");
  GetPort(&port);e=NavChooseFolder(NULL,&reply.api,&options.api,NULL,NULL,NULL);SetPort(port);
  if(!e){
   e=reply.api.validRecord?LabSelection(&reply,&file):userCanceledErr;
   NavDisposeReply(&reply.api);
  }
 }
 if(!e){commitView('mapf',&file);return;}
 if(e!=userCanceledErr){snprintf(status,sizeof status,"Choose folder error %d",e);LabRefresh();}
}
static void export(void){
 /* One row per direct child, with directory totals from the collected tree.
    Tabs and CR in names are escaped to keep this bounded MacRoman TSV parseable.
    Stopped/limited scans remain explicitly partial in the exported header. */
 size_t capacity=(size_t)(n+1)*216+1024;
 char d[40],r[40];
 char *text=malloc(capacity),*out=text;
 if(!text){strcpy(notice,"Not enough memory to export. The map is unchanged.");LabRefresh();return;}
 out+=sprintf(out,"SheepDisk logical fork report\rScan: %s\rScope: ",status);
 const char *name=nodes[scope].name;
 for(;*name;name++)*out++=(*name=='\r'||*name=='\t'||*name=='\n')?' ':*name;
 decimal(nodes[scope].d,d);decimal(nodes[scope].r,r);
 out+=sprintf(out,"\rVolume: %d / catalog ID: %ld\rData: %s\rResource: %s\rKind\tName\tData bytes\tResource bytes\tUnknown files\r",volume,nodes[scope].id,d,r);
 for(int j=0;j<n;j++){
  Node *v=nodes+order[j];out+=sprintf(out,"%s\t",v->dir?"Folder":"File");
  for(name=v->name;*name;name++){
   if(*name=='\t'||*name=='\r'||*name=='\n'||*name=='\\'){
    *out++='\\';*out++=*name=='\t'?'t':*name=='\r'?'r':*name=='\n'?'n':'\\';
   }else *out++=*name;
  }
  decimal(v->d,d);decimal(v->r,r);out+=sprintf(out,"\t%s\t%s\t%d\r",d,r,v->unknown);
 }
 *out=0;
 OSErr e=LabSaveText("SheepDisk report",text);free(text);
 /* Keep the scan status intact: exporting twice must not relabel a partial
    snapshot as complete or embed the preceding save message as provenance. */
 if(!e)snprintf(notice,sizeof notice,"Report saved: %d rows, both forks. Command-S saves another copy.",n);
 else if(e==userCanceledErr)strcpy(notice,"Save canceled. The map is unchanged.");
 else if(e==dupFNErr)strcpy(notice,"Not saved: that name exists. Choose a new name; the old file is unchanged.");
 else snprintf(notice,sizeof notice,"Report not saved (File Manager error %d). Choose another name or disk.",e);
 if(e&&e!=userCanceledErr)SysBeep(10);
 LabRefresh();
}
static OSErr revealSelected(void){
 if(offline){dropWarning("Snapshot volume unavailable.");return nsvErr;}
 if(selected==scope){strcpy(notice,"Select an item before choosing Reveal.");LabRefresh();return paramErr;}
 Node *v=nodes+selected;long parent=nodes[v->parent].id;
 CInfoPBRec pb={0};Str255 name;LabPString(name,v->name);
 pb.hFileInfo.ioNamePtr=name;pb.hFileInfo.ioVRefNum=volume;pb.hFileInfo.ioDirID=parent;
 OSErr e=PBGetCatInfoSync(&pb);
 if(e||!!(pb.hFileInfo.ioFlAttrib&16)!=v->dir||
    (v->dir?pb.dirInfo.ioDrDirID:pb.hFileInfo.ioDirID)!=v->id){
  strcpy(notice,"The item changed or disappeared. Rescan to update the map.");LabRefresh();return e?e:fnfErr;
 }
 e=LabReveal(volume,parent,v->name);
 if(e)snprintf(notice,sizeof notice,"Finder selection not confirmed (%d). The map is unchanged.",e);
 else snprintf(notice,sizeof notice,"Finder selection verified: %.56s  /  volume %d, parent %ld",v->name,volume,parent);
 LabRefresh();return e;
}
static void findInScout(void){
 if(offline||running||showing)return;
 int i=nodes[selected].dir?selected:scope;
 CInfoPBRec pb={0};Str255 name;
 pb.hFileInfo.ioNamePtr=name;pb.hFileInfo.ioVRefNum=volume;
 pb.hFileInfo.ioDirID=nodes[i].id;pb.hFileInfo.ioFDirIndex=-1;
 OSErr e=PBGetCatInfoSync(&pb);
 if(e||!name[0]||name[0]>63||
    (i&&(pb.dirInfo.ioDrParID!=nodes[nodes[i].parent].id||
         name[0]!=strlen(nodes[i].name)||memcmp(name+1,nodes[i].name,name[0])))){
  dropWarning("Folder moved or unavailable. Rescan before searching.");return;
 }
 FSSpec folder={0};folder.vRefNum=volume;folder.parID=pb.dirInfo.ioDrParID;
 memcpy(folder.name,name,name[0]+1);
 e=sendSiblingItem("Scout",'ScOt','find',&folder,NULL,nodes[i].id);
 if(e==dirNFErr)strcpy(notice,"Folder changed. Rescan before searching.");
 else if(e)snprintf(notice,sizeof notice,"Cannot open folder in Scout (%d). Check the suite or use Reveal.",e);
 else snprintf(notice,sizeof notice,"Sent %.60s to Scout.",nodes[i].name);
 LabRefresh();
}
static void command(int id){
 if(id==HostReport){strcpy(notice,sendHostReport());LabRefresh();return;}
 if(id==DiskInfo){stationReport(notice);LabRefresh();return;}
 if(id==Stop&&running){commitView('halt',NULL);return;}
 if(running)return;
 if(id==FindScout){findInScout();return;}
 if(id==OpenSelection&&!showing&&selected!=scope&&nodes[selected].dir){scope=selected;list();return;}
 if(id==Scroll){LabRefresh();return;}
 if(id==SwitchView&&!showing){
  tiles=!tiles;LabTitle(SwitchView,tiles?"Show List":"Show Map");
  outlineRange();selectNode(selected);return;
 }
 if(id==Changes){
  if(!compared){dropWarning("Open a snapshot and rescan, or compare a completed map.");return;}
  showing=!showing;scope=0;list();if(showing)showChange(changeRow);LabRefresh();return;
 }
 if(id==SaveTree){saveSnapshot();return;}
 if(id==LoadTree||id==DiffTree){pickSnapshot(id==DiffTree);return;}
 if(id==Scan&&offline){dropWarning("Open the original disk to rescan.");return;}
 if(id==Mode){commitView(forks[(mode+1)%3],NULL);return;}
 if(id==Order){commitView(alphabetic?'size':'name',NULL);return;}
 if(id==Up&&showing){command(Changes);return;}
 if(id==Scan)commitView('rscn',NULL);
 if(id==Choose)choose();
 if(id==Export){if(showing)exportChanges();else export();}
 if(id==ShowItem)revealSelected();
 if(id==Up&&scope)ascend(nodes[scope].parent);
}
static int starts(const char *name,const char *part){
 /* Fold ASCII only. Preserve MacRoman high bytes exactly; this is a bounded
    filename prefix finder, not a locale-aware Finder collation replacement. */
 for(;*part;name++,part++){
  unsigned char a=*name,b=*part;
  if(a>='A'&&a<='Z')a+='a'-'A';
  if(b>='A'&&b<='Z')b+='a'-'A';
  if(!a||a!=b)return 0;
 }
 return 1;
}
static void findName(int c){
 unsigned long now=TickCount();size_t len=strlen(prefix);
 if(now-findTick>90)len=0;
 findTick=now;
 if(c==8){if(len)len--;}
 else if(len<sizeof prefix-1)prefix[len++]=(char)c;
 prefix[len]=0;
 if(!len){notice[0]=0;LabRefresh();return;}
 int found=0;
 for(int j=0;j<n;j++)if(starts(nodes[order[j]].name,prefix)){
  selectNode(order[j]);found=1;break;
 }
 snprintf(notice,sizeof notice,"Find: %.70s%s",prefix,found?" (Tab for next match)":" (no match; selection unchanged)");
 LabRefresh();
}
static void key(int c){
 if(running){if(c==27)command(Stop);return;}
 if(showing){
  if(c==13)locateChange();
  else if(c==27)command(Changes);
  else if(c>=28&&c<=31){showChange(changeRow+(c==28?-changePage.rows:c==29?changePage.rows:c==30?-1:1));LabRefresh();}
  return;
 }
 if(c==27&&prefix[0]){prefix[0]=notice[0]=0;LabRefresh();return;}
 if(c>=32&&c<=255){findName(c);return;}
 if(c==9&&prefix[0]&&n){
  int at=0;
  while(at<n&&order[at]!=selected)at++;
  for(int step=1;step<=n;step++){
   int i=order[(at+step)%n];
   if(starts(nodes[i].name,prefix)){selectNode(i);break;}
  }
  findTick=TickCount();LabRefresh();return;
 }
 if(c==8){
  if(prefix[0]&&TickCount()-findTick<=90)findName(c);
  else command(Up);
  return;
 }
 if(!tiles&&c==28){command(Up);return;}
 if(!tiles&&c==29)c=13;
 if(c==13&&selected!=scope&&nodes[selected].dir){scope=selected;list();}
 if(c>=28&&c<=31&&n){
  prefix[0]=0;notice[0]=0;
  int i=0,step=c==28||c==30?-1:1;
  while(i<n&&order[i]!=selected)i++;
  selectNode(order[i==n?(step<0?n-1:0):(i+n+step)%n]);
 }
}
static void click(Point p){
 if(running)return;
 if(p.v>=46&&p.v<=71&&p.h>=15){
  for(int j=visible-1;j>=0;j--)if(p.h<edges[j]){ascend(crumbs[j]);return;}
 }
 if(showing){
  int row=pageHit(changePage,p.h,p.v,pageStart(changePage,changeRow),changes.count);
  if(row>=0){showChange(row);LabRefresh();}
  return;
 }
 if(!tiles){
  if(p.h<16||p.h>=barEnd()||p.v<77)return;
  if(p.v<RowTop){
   if(p.h<nameEnd())commitView('name',NULL);
   else if(p.h<graphEnd()+52)commitView('size',NULL);
   else commitView(p.h<graphEnd()+135?'data':'rsrc',NULL);
   return;
  }
  int row=(p.v-RowTop)/Pitch;
  if(row>=pageRows())return;
  row+=LabValue(Scroll);
  if(row>=n)return;
  int i=order[row],open=selected==i||p.h<32;
  selectNode(i);
  if(LabModifiers()&4096)contextMenu(p);
  else if(open&&nodes[i].dir)key(13);
  return;
 }
 for(int i=0;i<n;i++){
  Node *v=nodes+order[i];
  if(p.h>=v->x&&p.h<v->x+v->w&&p.v>=v->y&&p.v<v->y+v->h){
   if(LabModifiers()&4096){selectNode(order[i]);contextMenu(p);return;}
   if(selected==order[i])key(13);else{selectNode(order[i]);}return;
  }
 }
}
static void dropWarning(const char *text){
 snprintf(notice,sizeof notice,"%s",text);LabRefresh();
}
static OSErr folderDrop(FSSpec *file){
 if(running){dropWarning("Stop the current scan first.");return userCanceledErr;}
 /* Finder can supply any HFS item. Reject a file before the recorder sees
    its path. The handler validates again at playback time. */
 long id;OSErr e=usageFolder(file,&id);
 if(e){dropWarning("Drop a readable folder.");return e;}
 return commitView('mapf',file);
}
#include "Events.h"
int main(void){
 static const LabItem menu[]={{"Choose Folder...",'O',Choose},{"Export Report...",'S',Export},{"Reveal in Finder",'E',ShowItem},{"Rescan",'R',Scan},{"Open Folder",'D',OpenSelection},{"Parent",'U',Up},{"Search in Scout",'Y',FindScout},{"Cycle Fork",'F',Mode},{"Sort by name or size",'T',Order},{"Stop",'.',Stop},{"Save Snapshot...",'B',SaveTree},{"Open Snapshot...",'L',LoadTree},{"Compare to Snapshot...",'K',DiffTree},{"Send Rows to Host",'H',HostReport},{"Station Disk Info",'I',DiskInfo},{"Show Map",'M',SwitchView},{"Show Changes",'G',Changes},{"Quit",'Q',LabQuit},{NULL,0,0}};
 ProcessSerialNumber me={0,kCurrentProcess};ProcessInfoRec pi;FSSpec file;
 memset(&pi,0,sizeof pi);pi.processInfoLength=sizeof pi;pi.processAppSpec=&file;
 if(!LabBeginSized("SheepDisk",&W,&H,624,408,menu)||GetProcessInformation(&me,&pi))return 1;
 if(qd.screenBits.bounds.right>=800&&qd.screenBits.bounds.right<980){
  W=624;SizeWindow(LabWindow(),W,H,false);
 }
 changePage=changeLayout(W,H);
 volume=file.vRefNum;home=file.parID;
 if(W==624){
  if(!LabButton(Choose,"Choose...",124,13,79)||!LabButton(Mode,"Fork",208,13,51)||
     !LabButton(Order,"Sort",264,13,50)||!LabButton(Up,"Parent",319,13,66)||
     !LabButton(ShowItem,"Reveal",390,13,69)||!LabButton(Scan,"Rescan",464,13,73)||
     !LabButton(Stop,"Stop",542,13,66))return 1;
 }else if(!LabButton(Choose,"Choose...",124,13,91)||!LabButton(Mode,"Fork",222,13,61)||
    !LabButton(Order,"Sort",290,13,69)||!LabButton(Up,"Parent",366,13,75)||
    !LabButton(ShowItem,"Reveal",448,13,77)||!LabButton(Scan,"Rescan",532,13,81)||
    !LabButton(Stop,"Stop",620,13,78))return 1;
 if(!LabButton(SwitchView,"Show Map",W-120,H-33,104)||
    !LabScroll(Scroll,barEnd(),77,H-230,pageRows())||!LabButton(SaveTree,"Save...",125,H-33,75)||!LabButton(LoadTree,"Open...",204,H-33,75)||
    !LabButton(DiffTree,"Compare...",283,H-33,90)||!LabButton(Changes,"Changes",377,H-33,80))return 1;
 begin();initialMap=1;
 recordBegin('AtL1',verbs,sizeof verbs/sizeof verbs[0],investigation);
 enableDrops(folderDrop,dropWarning);LabRun((LabActions){draw,command,click,key,idle});
 disableDrops();recordEnd();return 0;
}

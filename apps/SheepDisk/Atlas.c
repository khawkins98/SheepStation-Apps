#include "LabKit.h"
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
enum { Up=1,Scan,Stop,Mode,Choose,Export,Order,ShowItem,SaveTree,LoadTree,DiffTree,Changes,DiskInfo,HostReport };
static short W=714,H=496;
#include "ChangePage.h"
#include "Pager.h"
static ListPage changePage;
static Usage scan;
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
 LabEnable(Up,!running&&scope!=0);LabEnable(Stop,running);LabEnable(Scan,!running&&!offline);
 LabEnable(Choose,!running);LabEnable(Export,!running);
 LabEnable(ShowItem,!running&&!offline);LabEnable(Mode,!running);LabEnable(Order,!running);
 LabEnable(SaveTree,!running&&completeUsage(&scan));LabEnable(LoadTree,!running);
 LabEnable(DiffTree,!running&&completeUsage(&scan));LabEnable(Changes,!running&&compared);
 LabRefresh();
}
static void begin(void){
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
static unsigned idle(void){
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
 while(k<z-1&&left*2<total)left+=weight(order[k++]);
 int across=w>=h,span=across?w:h;
 int cut=(int)((double)span*left/total+.5);
 layout(a,k,x,y,across?cut:w,across?h:cut,left);
 layout(k,z,x+(across?cut:0),y+(across?0:cut),across?w-cut:w,across?h:h-cut,total-left);
}
static void draw(void){
 static unsigned long colors[]={FamilySky,FamilySage,0x965636,0x705876,0x456875,0x805f32,0x49587a,0x884a59};
 unsigned long fg=LabText();char buf[160],value[42];
 boxFill(0,0,W,H,LabSurface());familyBar(W,124,"SheepDisk",showing?"Changes":offline?"Snapshot":"Disk map");
 font(12,bold,fg);drawPath(fg);
 font(12,0,fg);format(weight(scope),value);sprintf(buf,"%s  /  %s bytes",mode==1?"Data":mode==2?"Resource":"Both forks",value);
 label(W-16-TextWidth(buf,0,strlen(buf)),63,buf);
 bevel(14,75,W-28,H-226,FamilyNight,1);
 for(int j=0;j<n;j++)nodes[order[j]].w=0;
 if(showing)drawChanges();
 else if(!running)layout(0,n,16,77,W-32,H-230,weight(scope));
 for(int j=0;j<n;j++){
  int i=order[j];Node *v=nodes+i;
  if(v->w<3||v->h<3)continue;
  int x=v->x,y=v->y,w=v->w-1,h=v->h-1;
  unsigned long tile=colors[j%8];
  boxFill(x,y,w,h,tile);
  if(w>12&&h>12){
   boxFill(x,y,w,1,0x9caeb4);
   boxFill(x,y,1,h,0x9caeb4);
  }
  if(i==selected&&w>6&&h>6){
   boxFill(x,y,w,h,FamilyHoney);boxFill(x+2,y+2,w-4,h-4,tile);
  }
  if(w>48&&h>28){font(12,bold,paper);clipped(x+9,y+19,w-18,v->name);}
  if(w>70&&h>48){
   format(weight(i),value);sprintf(buf,"%s bytes",value);
   font(10,0,paper);
   if(TextWidth(buf,0,strlen(buf))<=w-18)label(x+9,y+36,buf);
   else if(TextWidth(value,0,strlen(value))<=w-18)label(x+9,y+36,value);
  }
  if(h>72&&w>85){
   font(10,0,paper);
   if(v->dir)label(x+9,y+h-10,"Folder >");
   if((!v->dir||w>118)&&weight(scope)){
    unsigned pct=(unsigned)(100.0*weight(i)/weight(scope)+0.5);
    if(pct)sprintf(buf,"%u%%",pct);else strcpy(buf,"<1%");
    label(x+w-10-TextWidth(buf,0,strlen(buf)),y+h-10,buf);
   }
  }
 }
 if(!showing&&(running||!weight(scope))){font(12,0,paper);label(36,112,running?"Reading catalog...":"No bytes for this view. Try another fork or go back.");}
 Node *v=nodes+selected;
 font(12,bold,fg);clipped(16,H-128,W-320,v->name);
 font(10,0,fg);label(W-289,H-128,v->unknown?"Unknown lengths. Showing known bytes.":selected==scope?"Select a tile, type a name, or use arrows.":v->dir?"Return opens. Command-E reveals.":"Command-E reveals this file in Finder.");
 int resX=W==714?238:208;
 familyKey(16,H-103,FamilySky,"Data");
 familyKey(resX,H-103,FamilySage,"Resource");
 font(10,0,fg);
 format(v->d,value);clipped(68,H-103,resX-74,value);
 format(v->r,value);clipped(resX+81,H-103,475-resX-81,value);
 /* Even a tiny nonempty fork deserves one pixel. Never narrow the byte counts. */
 double sum=(double)v->d+v->r;
 int span=W-500,d=sum?(int)(span*v->d/sum+.5):0;
 if(v->d&&!d)d=1;
 if(v->r&&d==span)d--;
 bevel(482,H-115,span+2,14,shade,1);
 if(d)boxFill(483,H-114,d,12,FamilySky);
 if(v->r)boxFill(483+d,H-114,span-d,12,FamilySage);
 /* On a compact desktop another utility can cover the lower status line.
    Keep completed action feedback above it without hiding scan progress. */
 int first=W==624&&!running&&notice[0];
 int row=first?H-50:H-68;
 boxFill(16,H-85,W-32,1,shade);font(10,0,fg);clipped(16,row,W-164,status);
 clipped(16,first?H-68:H-50,W-32,notice);
 sprintf(buf,"%d / %s",n,alphabetic?"Name":"Size");label(W-134,row,buf);
 boxFill(16,H-42,W-32,1,shade);
 font(10,bold,fg);label(16,H-17,"Snapshots");
 font(10,0,fg);clipped(464,H-17,W-474,showing?"Return locates a change":"Control-click a tile for actions");
}
/* A chosen FSSpec describes the folder entry, so resolve its catalog ID before
   replacing the root. Cancellation and lookup errors retain the current map. */
static void choose(void){
 LabOptions options;LabReply reply;GrafPtr port;FSSpec file;CInfoPBRec pb;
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
 if(!e){
  memset(&pb,0,sizeof pb);pb.hFileInfo.ioNamePtr=file.name;
  pb.hFileInfo.ioVRefNum=file.vRefNum;pb.hFileInfo.ioDirID=file.parID;
  e=PBGetCatInfoSync(&pb);
  if(!e&&!(pb.hFileInfo.ioFlAttrib&0x10))e=dirNFErr;
  if(!e){
   long id=pb.dirInfo.ioDrDirID;Str255 canonical;
   /* Navigation may return a directory FSSpec with an empty leaf. Ask for the
      resolved directory by ID so the title also works for volume roots. */
   memset(&pb,0,sizeof pb);pb.dirInfo.ioNamePtr=canonical;
   pb.dirInfo.ioVRefNum=file.vRefNum;pb.dirInfo.ioDrDirID=id;pb.dirInfo.ioFDirIndex=-1;
   e=PBGetCatInfoSync(&pb);
   if(!e){
    volume=file.vRefNum;home=id;
    memcpy(rootName,canonical+1,canonical[0]);rootName[canonical[0]]=0;begin();return;
   }
  }
 }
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
static void command(int id){
 if(id==HostReport){strcpy(notice,sendHostReport());LabRefresh();return;}
 if(id==DiskInfo){stationReport(notice);LabRefresh();return;}
 if(id==Stop&&running){usageStop(&scan);finish();return;}
 if(running)return;
 if(id==Changes){
  if(!compared){dropWarning("Open a snapshot and rescan, or compare a completed map.");return;}
  showing=!showing;scope=0;list();if(showing)showChange(changeRow);LabRefresh();return;
 }
 if(id==SaveTree){saveSnapshot();return;}
 if(id==LoadTree||id==DiffTree){pickSnapshot(id==DiffTree);return;}
 if(id==Scan&&offline){dropWarning("Open the original disk to rescan.");return;}
 if(id==Mode){showing=0;mode=(mode+1)%3;list();return;}
 if(id==Order||id==Up){showing=0;LabRefresh();}
 if(id==Order){
  /* Changing order must retain identity, even for zero-byte entries with no tile.
     The scan provenance is independent of navigation and save feedback. */
  int keep=selected;alphabetic=!alphabetic;list();selected=keep;LabRefresh();
 }
 if(id==Scan)begin();
 if(id==Choose)choose();
 if(id==Export){if(showing)exportChanges();else export();}
 if(id==ShowItem)revealSelected();
 if(id==Up&&scope){scope=nodes[scope].parent;list();}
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
  selected=order[j];found=1;break;
 }
 snprintf(notice,sizeof notice,"Find: %.70s%s",prefix,found?" (Tab for next match)":" (no match; selection unchanged)");
 LabRefresh();
}
static void key(int c){
 if(c==27&&!running&&prefix[0]){prefix[0]=notice[0]=0;LabRefresh();return;}
 if(c==27){command(Stop);return;}
 if(running)return;
 if(showing){
  if(c==13)locateChange();
  else if(c==27)command(Changes);
  else if(c>=28&&c<=31){showChange(changeRow+(c==28?-changePage.rows:c==29?changePage.rows:c==30?-1:1));LabRefresh();}
  return;
 }
 if(c>=32&&c<=255){findName(c);return;}
 if(c==9&&prefix[0]&&n){
  int at=0;
  while(at<n&&order[at]!=selected)at++;
  for(int step=1;step<=n;step++){
   int i=order[(at+step)%n];
   if(starts(nodes[i].name,prefix)){selected=i;break;}
  }
  findTick=TickCount();LabRefresh();return;
 }
 if(c==8){
  if(prefix[0]&&TickCount()-findTick<=90)findName(c);
  else command(Up);
  return;
 }
 if(c==13&&selected!=scope&&nodes[selected].dir){scope=selected;list();}
 if(c>=28&&c<=31&&n){
  prefix[0]=0;notice[0]=0;
  int i=0,step=c==28||c==30?-1:1;
  while(i<n&&order[i]!=selected)i++;
  selected=order[i==n?(step<0?n-1:0):(i+n+step)%n];LabRefresh();
 }
}
static void click(Point p){
 if(running)return;
 if(p.v>=46&&p.v<=71&&p.h>=15){
  for(int j=visible-1;j>=0;j--)if(p.h<edges[j]){scope=crumbs[j];showing=0;list();return;}
 }
 if(showing){
  int row=pageHit(changePage,p.h,p.v,pageStart(changePage,changeRow),changes.count);
  if(row>=0){showChange(row);LabRefresh();}
  return;
 }
 for(int i=0;i<n;i++){
  Node *v=nodes+order[i];
  if(p.h>=v->x&&p.h<v->x+v->w&&p.v>=v->y&&p.v<v->y+v->h){
   if(LabModifiers()&4096){selected=order[i];LabRefresh();contextMenu(p);return;}
   if(selected==order[i])key(13);else{selected=order[i];LabRefresh();}return;
  }
 }
}
static void dropWarning(const char *text){
 snprintf(notice,sizeof notice,"%s",text);LabRefresh();
}
static OSErr folderDrop(FSSpec *file){
 if(running){dropWarning("Stop the current scan first.");return userCanceledErr;}
 long id;OSErr e=usageFolder(file,&id);
 if(e){dropWarning("Drop a readable folder.");return e;}
 home=id;volume=file->vRefNum;
 memcpy(rootName,file->name+1,file->name[0]);rootName[file->name[0]]=0;
 begin();return noErr;
}
#include "Events.h"
int main(void){
 static const LabItem menu[]={{"Choose Folder...",'O',Choose},{"Export Report...",'S',Export},{"Reveal in Finder",'E',ShowItem},{"Rescan",'R',Scan},{"Parent",'U',Up},{"Cycle Fork",'F',Mode},{"Sort by name or size",'T',Order},{"Stop",'.',Stop},{"Save Snapshot...",'B',SaveTree},{"Open Snapshot...",'L',LoadTree},{"Compare to Snapshot...",'K',DiffTree},{"Send Rows to Host",'H',HostReport},{"Station Disk Info",'I',DiskInfo},{"Changes or Map",'G',Changes},{"Quit",'Q',LabQuit},{NULL,0,0}};
 ProcessSerialNumber me={0,kCurrentProcess};ProcessInfoRec pi;FSSpec file;
 memset(&pi,0,sizeof pi);pi.processInfoLength=sizeof pi;pi.processAppSpec=&file;
 if(!LabBeginSized("SheepDisk",&W,&H,624,408,menu)||GetProcessInformation(&me,&pi))return 1;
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
 if(!LabButton(SaveTree,"Save...",125,H-33,75)||!LabButton(LoadTree,"Open...",204,H-33,75)||
    !LabButton(DiffTree,"Compare...",283,H-33,90)||!LabButton(Changes,"Map / List",377,H-33,80))return 1;
 begin();diskEvents(1);enableDrops(folderDrop,dropWarning);LabRun((LabActions){draw,command,click,key,idle});disableDrops();diskEvents(0);return 0;
}

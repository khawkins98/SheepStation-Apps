#pragma once
#include "Snapshot.h"

static Usage baseline;
static Comparison changes;
static int showing,compared,changeRow,offline,pinned;
static void list(void);
static void begin(void);
static OSErr revealSelected(void);
static void dropWarning(const char *);
static OSErr folderDrop(FSSpec *);
static void command(int);

static const char *changeName(int f){
 if(f&Added)return "Added";
 if(f&Removed)return "Removed";
 if(f&Moved)return f&Resized?"Moved + size":"Moved / renamed";
 if(f&Resized)return "Fork size";
 return "Modified";
}
static void changeSummary(char *text,int cap){
 snprintf(text,cap,"%d added / %d removed / %d changed",changes.added,changes.removed,changes.changed);
}
static void deltaText(UsageBytes a,UsageBytes b,char *s){
 *s++=b>a?'+':a>b?'-':' ';
 usageNumber(a>b?a-b:b-a,s);
}
static void describeChange(int row,char *s,int cap){
 Change *ch=&changes.rows[row];
 const Node *old=ch->before<0?NULL:&baseline.items[ch->before];
 const Node *now=ch->after<0?NULL:&nodes[ch->after];
 char d[26],r[26];
 deltaText(old?old->d:0,now?now->d:0,d);
 deltaText(old?old->r:0,now?now->r:0,r);
 snprintf(s,cap,"%s  %.40s  /  Data %s   Resource %s",changeName(ch->flags),now?now->name:old->name,d,r);
}
/* Bound the allocation even when most of a large tree has moved. Measure
   the escaped paths first and refuse oversize exports without truncating. */
static size_t changePath(char *out,const Usage *tree,int i){
 if(i<0)return 0;
 int stack[UsageDepth+1],n=0;
 for(;;){
  stack[n++]=i;
  if(!i)break;
  i=tree->items[i].parent;
 }
 size_t len=0;
 while(n){
  const char *name=tree->items[stack[--n]].name;
  while(*name){
   char c=*name++;
   if(c=='\t'||c=='\r'||c=='\n'||c=='\\'){
    if(out)out[len]='\\';
    len++;
    c=c=='\t'?'t':c=='\r'?'r':c=='\n'?'n':'\\';
   }
   if(out)out[len]=c;
   len++;
  }
  if(n){if(out)out[len]=':';len++;}
 }
 return len;
}
static void exportChanges(void){
 size_t need=512;
 for(int i=0;i<changes.count;i++){
  Change *c=changes.rows+i;
  need+=100+changePath(NULL,&baseline,c->before)+changePath(NULL,&scan,c->after);
  if(need>8*1024*1024){dropWarning("Change report exceeds 8 MiB. Compare a smaller folder.");return;}
 }
 char *text=malloc(need),*out=text;
 if(!text){dropWarning("Not enough memory to export changes.");return;}
 out+=sprintf(out,"SheepDisk changes\r%s\rChange\tBefore\tAfter\tData delta\tResource delta\r",status);
 for(int i=0;i<changes.count;i++){
  Change *c=changes.rows+i;char d[26],r[26];
  Node *old=c->before<0?NULL:&baseline.items[c->before];
  Node *now=c->after<0?NULL:&nodes[c->after];
  deltaText(old?old->d:0,now?now->d:0,d);
  deltaText(old?old->r:0,now?now->r:0,r);
  out+=sprintf(out,"%s\t",changeName(c->flags));
  out+=changePath(out,&baseline,c->before);*out++='\t';
  out+=changePath(out,&scan,c->after);
  out+=sprintf(out,"\t%s\t%s\r",d,r);
 }
 OSErr e=LabSaveText("Disk changes",text);free(text);
 dropWarning(e?"Changes not exported.":"Changes exported. Folder rows include descendants.");
}
static void showChange(int row){
 if(!changes.count){strcpy(notice,"No measured differences.");return;}
 if(row<0)row=0;
 if(row>=changes.count)row=changes.count-1;
 changeRow=row;
 Change *c=changes.rows+row;
 const Node *old=c->before<0?NULL:baseline.items+c->before;
 const Node *now=c->after<0?NULL:nodes+c->after;
 selectNode(now?c->after:scope);
 /* Show both names for moves. A removed row has no valid live selection. */
 char before[64]="",after[64]="";
 if(old)snprintf(before,sizeof before,"%.27s:%.31s",baseline.items[old->parent].name,old->name);
 if(now)snprintf(after,sizeof after,"%.27s:%.31s",nodes[now->parent].name,now->name);
 snprintf(notice,sizeof notice,"%d/%d  %.47s%s%.47s",row+1,changes.count,before,
          old&&now?"  ->  ":"",after);
}
static void drawChanges(void){
 int first=pageStart(changePage,changeRow);
 font(11,bold,paper);label(26,96,"Changes     /     Arrows move     Return locates     Command-G returns");
 for(int j=first;j<changes.count&&j<first+changePage.rows;j++){
  char row[196];describeChange(j,row,sizeof row);
  int y=pageRowY(changePage,j)+14;
  if(j==changeRow)boxFill(changePage.x,y-14,changePage.width,changePage.height-1,0x2964a1);
  font(11,0,paper);clipped(28,y,W-54,row);
 }
 if(changes.count>changePage.rows)pager(changePage,first,changes.count,paper);
 if(!changes.count)label(28,128,"No measured differences.");
}
static void locateChange(void){
 if(!changes.count)return;
 int i=changes.rows[changeRow].after;
 if(i<0){dropWarning("Removed items cannot be located.");return;}
 showing=0;scope=nodes[i].parent;list();selectNode(i);
}
static void compareTo(Usage *old){
 if(!compareUsage(old,&scan,&changes)){
  compared=showing=0;dropWarning("Need complete scans of the same volume and folder. Map retained.");return;
 }
 if(old!=&baseline)memcpy(&baseline,old,sizeof baseline);
 compared=showing=pinned=1;scope=0;list();
 changeSummary(status,sizeof status);showChange(0);LabRefresh();
}
static void saveSnapshot(void){
 if(!completeUsage(&scan)){dropWarning("Only complete scans can be saved as baselines.");return;}
 unsigned char *buf=malloc(SnapshotMax);
 if(!buf){dropWarning("No room to save this snapshot.");return;}
 LONGINT n=packUsage(&scan,buf);
 OSErr e=n?LabSaveBytes("Disk snapshot",buf,n,'AtL1','SDU1',NULL):paramErr;
 free(buf);
 if(!e){
  memcpy(&baseline,&scan,sizeof baseline);pinned=1;showing=compared=0;list();
  strcpy(status,"Snapshot saved. Rescan to compare this folder.");
  dropWarning("Keep the snapshot outside the scanned folder.");
 }else dropWarning(e==userCanceledErr?"Save cancelled.":e==dupFNErr?"Choose a new name. Existing file preserved.":"Snapshot save failed.");
}
/* Resolve by disk identity rather than trusting a stored vRefNum. An offline
   snapshot is browsable, but it cannot reveal files or rescan an unrelated disk. */
static short reconnect(const Usage *tree){
 short match=0;
 for(int index=1;index<=64;index++){
  HParamBlockRec pb={0};Str255 disk;
  pb.volumeParam.ioNamePtr=disk;pb.volumeParam.ioVolIndex=index;
  if(PBHGetVInfoSync(&pb))break;
  if(sheepkit_is_ejected(&pb))continue;
  if(pb.volumeParam.ioVCrDate!=tree->volumeDate||disk[0]!=strlen(tree->disk)||
     memcmp(disk+1,tree->disk,disk[0]))continue;
  CInfoPBRec dir={0};Str255 name;
  dir.dirInfo.ioDrDirID=tree->items[0].id;dir.dirInfo.ioFDirIndex=-1;
  dir.dirInfo.ioVRefNum=pb.volumeParam.ioVRefNum;dir.dirInfo.ioNamePtr=name;
  if(PBGetCatInfoSync(&dir)||dir.dirInfo.ioDrCrDat!=tree->folderDate)continue;
  if(match)return 0;
  match=pb.volumeParam.ioVRefNum;
 }
 return match;
}
static void adoptTree(Usage *tree,int fromFile){
 tree->volume=reconnect(tree);
 memcpy(&scan,tree,sizeof scan);
 volume=scan.volume;offline=!volume;home=nodes[0].id;
 strcpy(rootName,nodes[0].name);size=scan.count;
 running=scope=showing=compared=0;pinned=fromFile;
 if(fromFile)memcpy(&baseline,&scan,sizeof baseline);
 list();
 snprintf(status,sizeof status,"%s / %d entries / %s",fromFile?"Saved snapshot":"From SheepShell",size-1,
          offline?"Offline":fromFile?"Rescan to compare":"Measured tree");
 LabRefresh();
}
static OSErr importFile(FSSpec *f,int compare){
 short ref;LONGINT n=0;
 OSErr e=FSpOpenDF(f,fsRdPerm,&ref);
 if(e)return e;
 e=GetEOF(ref,&n);
 if(!e&&(n<=0||n>SnapshotMax))e=paramErr;
 unsigned char *bytes=e?NULL:malloc(n);
 Usage *tree=e?NULL:malloc(sizeof *tree);
 if(!e&&(!tree||!bytes))e=memFullErr;
 if(!e){LONGINT actual=n;e=FSRead(ref,&actual,bytes);if(actual!=n)e=ioErr;}
 FSClose(ref);
 if(!e&&!unpackUsage(tree,bytes,n))e=paramErr;
 free(bytes);
 if(!e){
  if(compare){compareTo(tree);if(!compared)e=paramErr;}
  else adoptTree(tree,1);
 }
 free(tree);return e;
}
static void pickSnapshot(int compare){
 NavDialogOptions options={0};LabReply reply={0};FSSpec file;GrafPtr port;
 OSErr e=NavGetDefaultDialogOptions(&options);
 if(!e){
  options.dialogOptionFlags&=~kNavAllowMultipleFiles;
  LabPString(options.windowTitle,compare?"Compare current scan with snapshot":"Open disk snapshot");
  GetPort(&port);e=NavGetFile(NULL,&reply.api,&options,NULL,NULL,NULL,NULL,NULL);SetPort(port);
  if(!e){e=reply.api.validRecord?LabSelection(&reply,&file):userCanceledErr;NavDisposeReply(&reply.api);}
 }
 if(!e)e=importFile(&file,compare);
 if(e&&e!=userCanceledErr)dropWarning("Cannot use that snapshot. Check integrity and folder identity.");
}
static int crumbs[3],edges[3],visible;
static void drawPath(unsigned long fg){
 int i=scope,x=17;visible=0;
 do{crumbs[visible++]=i;i=nodes[i].parent;}while(crumbs[visible-1]&&visible<3);
 if(i){label(x,63,"...");x+=22;}
 for(int j=visible-1;j>=0;j--){
  char *s=nodes[crumbs[j]].name;
  int width=TextWidth(s,0,strlen(s));int limit=W==624?76:106;if(width>limit)width=limit;
  font(11,bold,fg);clipped(x,63,width+1,s);x+=width+6;edges[j]=x;
  if(j){label(x,63,">");x+=14;}
 }
}
static void contextMenu(Point p){
 MenuHandle m=NewMenu(171,(ConstStr255Param)"\004Item");if(!m)return;
 Str255 s;LabPString(s,"Open folder;Reveal in Finder;Parent;Cycle forks;Sort by name or size;Save snapshot;Search in Scout");
 AppendMenu(m,s);InsertMenu(m,-1);
 if(selected==scope||!nodes[selected].dir)DisableItem(m,1);
 if(selected==scope||offline)DisableItem(m,2);
 if(!scope)DisableItem(m,3);
 if(offline||showing)DisableItem(m,7);
 LocalToGlobal(&p);
 int result=PopUpMenuSelect(m,p.v,p.h,1)&65535;
 DeleteMenu(171);DisposeMenu(m);
 if(result==1&&nodes[selected].dir){scope=selected;list();}
 if(result==7)command(FindScout);
 if(result>=2&&result<=6){int ids[]={ShowItem,Up,Mode,Order,SaveTree};command(ids[result-2]);}
}

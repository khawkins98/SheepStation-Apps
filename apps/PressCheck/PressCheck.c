#include "LabKit.h"
#include "Family.h"
#include "Selection.h"
#include "Forks.h"
#include "Digest.h"
#include <stdio.h>
#include <stdlib.h>

enum { Pick=1,Scan,PauseJob,ContinueJob,Remember,SaveList,Bar,NextChange,
       MaxItems=4096,Depth=32,MaxPath=Depth*64+1 };
static short Width=748,Height=474,Page=12;
typedef struct {
 char name[64];
 int parent,dir,alias,seen;
 long id;
 unsigned long bytes[2],type,creator;
 unsigned char hash[2][32];
 const char *change;
} Item;
typedef struct {int index,next;} Level;
static Item current[MaxItems+1],base[MaxItems+1];
static int sorted[MaxItems+1],n,baseline,haveBase,level,top,selected,adds,edits,removed,warnings;
static int working,paused,complete,part;
static unsigned long long totals[2];
static Folder folder;
static Level levels[Depth];
static Digest sha;
static unsigned long remaining;
static unsigned long began,last;
static short ref;
static FSSpec file;
static char notice[192],rootName[256];
static const char *types[]={"File","Internal","External","Unresolved","Alias chain"};

static void path(Item *table,int i,char *dst){
 int chain[Depth],count=0;
 while(i){chain[count++]=i;i=table[i].parent;}
 while(count){
  char *leaf=table[chain[--count]].name;
  size_t len=strlen(leaf);
  memcpy(dst,leaf,len);dst+=len;
  if(count)*dst++=':';
 }
 *dst=0;
}
static int compareBase(const void *p,const void *q){
 char a[MaxPath],b[MaxPath];
 path(base,*(const int*)p,a);path(base,*(const int*)q,b);
 return strcmp(a,b);
}
static int findBase(int row){
 char a[MaxPath],b[MaxPath];
 int low=0,high=baseline;
 path(current,row,a);
 while(low<high){
  int middle=(low+high)/2;
  path(base,sorted[middle],b);
  int d=strcmp(a,b);
  if(!d)return sorted[middle];
  if(d<0)high=middle;else low=middle+1;
 }
 return 0;
}
#include "Inspector.h"
static void remember(void){
 if(selected>n)selected=0;
 memcpy(base,current,(n+1)*sizeof *base);
 baseline=n;haveBase=1;
 for(int i=1;i<=n;i++){sorted[i-1]=i;current[i].change="Original";}
 qsort(sorted,n,sizeof *sorted,compareBase);
 adds=edits=removed=0;
}
static void record(void){
 Item *v=current+n;
 if(!haveBase){v->change="Original";return;}
 int index=findBase(n);
 if(!index){adds++;v->change="Added";return;}
 Item *b=base+index;b->seen=1;
 int d=memcmp(b->hash[0],v->hash[0],32),r=memcmp(b->hash[1],v->hash[1],32);
 if(v->dir!=b->dir||v->type!=b->type||v->creator!=b->creator||b->alias!=v->alias)v->change="Metadata";
 else if(d&&r)v->change="Both forks";
 else if(d)v->change="Data";
 else if(r)v->change="Resource";
 else {v->change="Same";return;}
 edits++;
}
/* Read only the original alias resource. MatchAlias runs a quick no-UI search
   on mounted volumes without walking through a second alias. */
static int classify(void){
 short old=CurResFile(),res=FSpOpenResFile(&file,fsRdPerm);
 if(res<0)return 3;
 UseResFile(res);
 Handle h=Get1Resource('alis',0);
 Boolean update=0;
 short count=1;
 FSSpec target;
 OSErr e=paramErr;
 if(h&&GetHandleSize(h)>=150)e=MatchAlias(&file,0x102,h,&count,&target,&update,NULL,NULL);
 CloseResFile(res);UseResFile(old);
 if(e||count!=1)return 3;
 CInfoPBRec pb;Str255 name;
 if(fileInfo(&target,&pb))return 3;
 if(!is_directory(&pb)&&(pb.hFileInfo.ioFlFndrInfo.fdFlags&0x8000))return 4;
 if(target.vRefNum!=folder.vol)return 2;
 long id=is_directory(&pb)?pb.dirInfo.ioDrDirID:target.parID;
 for(int k=0;k<64;k++){
  if(id==folder.id)return 1;
  if(id<=2)return 2;
  if(catalog(folder.vol,id,name,-1,&pb))return 3;
  id=pb.dirInfo.ioDrParID;
 }
 return 3;
}
static void update(void){
 LabEnable(Pick,!working);LabEnable(Scan,folder.id&&!working);
 LabEnable(PauseJob,working);LabEnable(ContinueJob,paused);
 LabEnable(Remember,complete);LabEnable(SaveList,complete);
 int limit=n+removed>Page?n+removed-Page:0;
 if(top>limit)top=limit;
 LabPaletteRefresh(&inspector);
 LabRange(Bar,top,limit);LabRefresh();
}
static void cancelIO(void){closeRef(&ref,0);part=-1;}
static void fail(const char *msg,int err){
 cancelIO();working=paused=complete=0;
 snprintf(notice,sizeof notice,"Incomplete   /   %s (%d)   /   Correct the issue and rescan.",msg,err);
 update();
}
static void start(Folder dir){
 cancelIO();
 if(dir.id!=folder.id||dir.vol!=folder.vol)baseline=haveBase=0;
 folder=dir;
 n=level=top=selected=adds=edits=removed=warnings=0;
 totals[0]=totals[1]=0;
 paused=complete=0;working=1;began=last=TickCount();
 for(int i=1;i<=baseline;i++)base[i].seen=0;
 levels[0]=(Level){0,1};current[0].id=folder.id;
 CInfoPBRec pb;Str255 name;
 OSErr e=catalog(folder.vol,folder.id,name,-1,&pb);
 if(e){fail("Cannot read root",e);return;}
 memcpy(rootName,name+1,name[0]);rootName[name[0]]=0;
 strcpy(notice,"Incomplete   /   Reading catalog and hashing forks. Escape pauses.");
 update();
}
static void finish(void){
 working=0;complete=1;
 if(!haveBase)remember();
 else for(int i=1;i<=baseline;i++)if(!base[i].seen)lost[removed++]=i;
 snprintf(notice,sizeof notice,"Complete   /   %d entries   /   %d added   /   %d changed   /   %d removed   /   %lu ticks",n,adds,edits,removed,TickCount()-began);
 update();
}
static void step(void){
 Item *v=current+n;
 if(part>=0){
  if(!ref){
   digestInit(&sha);
   remaining=v->bytes[part];
   if(remaining){
    OSErr e=openFork(&file,part,fsRdPerm,&ref);
    if(e){fail("Cannot open fork",e);return;}
   }
  }
  if(remaining){
   static unsigned char buf[16384];
   unsigned long len=remaining>sizeof buf?sizeof buf:remaining;
   OSErr e=readExact(ref,buf,len);
   if(e){fail("Fork changed or unreadable",e);return;}
   digestAdd(&sha,buf,len);remaining-=len;
   if(remaining)return;
  }
  OSErr e=closeRef(&ref,0);
  if(e){fail("Close failed",e);return;}
  digestEnd(&sha,v->hash[part]);
  if(++part==2){part=-1;record();}
  return;
 }
 Level *f=levels+level;
 long id=current[f->index].id;
 Str255 name;CInfoPBRec pb;
 OSErr e=catalog(folder.vol,id,name,f->next++,&pb);
 if(e){
  if(e!=fnfErr){fail("Catalog read failed",e);return;}
  if(level)level--;else finish();
  return;
 }
 if(n>=MaxItems||name[0]>63){fail("Item or name limit",n);return;}
 v=current+(++n);memset(v,0,sizeof *v);v->parent=f->index;v->change="Checking";
 memcpy(v->name,name+1,name[0]);
 if(is_directory(&pb)){
  v->dir=1;v->id=pb.dirInfo.ioDrDirID;
  if(level+1==Depth){fail("Folder depth limit",Depth);return;}
  levels[++level]=(Level){n,1};record();return;
 }
 HFileInfo *info=&pb.hFileInfo;
 file.vRefNum=folder.vol;file.parID=id;memcpy(file.name,name,name[0]+1);
 v->bytes[0]=info->ioFlLgLen;v->bytes[1]=info->ioFlRLgLen;
 v->type=info->ioFlFndrInfo.fdType;v->creator=info->ioFlFndrInfo.fdCreator;
 for(int k=0;k<2;k++)totals[k]+=v->bytes[k];
 if(info->ioFlFndrInfo.fdFlags&0x8000){
  v->alias=classify();if(v->alias>=2)warnings++;
 }
 part=0;
}
static unsigned idle(void){
 if(!working)return 30;
 unsigned long now=TickCount();
 for(int i=0;i<24&&working&&TickCount()-now<2;i++)step();
 if(working&&TickCount()-last>=7){
  last=TickCount();
  snprintf(notice,sizeof notice,"Incomplete   /   %d entries   /   Reading both forks. Escape pauses.",n);
  update();
 }
 return working?1:30;
}
static void decimal(unsigned long long v,char *p){
 char temp[32];int nchar=0;
 do{temp[nchar++]='0'+v%10;v/=10;}while(v);
 while(nchar)*p++=temp[--nchar];
 *p=0;
}
static void saveManifest(void){
 char d[65],r[65],name[MaxPath];
 size_t cap=512;
 /* Reserve space for every escaped path before opening the Save panel. */
 for(int i=1;i<=n;i++){path(current,i,name);cap+=strlen(name)*3+256;}
 for(int i=1;i<=baseline;i++)if(!base[i].seen&&removed){path(base,i,name);cap+=strlen(name)*3+256;}
 char *text=malloc(cap);
 if(!text){strcpy(notice,"Insufficient memory for the export.");LabRefresh();return;}
 char *p=text;
 p+=sprintf(p,"Path\tKind\tChange\tData\tResource\tType\tCreator\tData SHA256\tResource SHA256\r");
 for(int k=0;k<=1;k++){
  Item *table=k?base:current;
  for(int i=1;i<=(k?baseline:n);i++){
   Item *v=table+i;if(k&&(!removed||v->seen))continue;
   path(table,i,name);
   for(unsigned char *q=(unsigned char*)name;*q;q++){
    if(*q<32||*q=='%')p+=sprintf(p,"%%%02X",(unsigned)*q);else *p++=*q;
   }
   p+=sprintf(p,"\t%s\t%s",v->dir?"Folder":types[v->alias],k?"Removed":v->change);
   if(v->dir)p+=sprintf(p,"\t0\t0\t\t\t\t\r");
   else{
    digestHex(d,v->hash[0]);digestHex(r,v->hash[1]);
    p+=sprintf(p,"\t%lu\t%lu\t%08lX\t%08lX\t%s\t%s\r",v->bytes[0],v->bytes[1],v->type,v->creator,d,r);
   }
  }
 }
 OSErr e=LabSaveText("PressCheck Report",text);
 int oversized=n+removed>4096||p-text>1000000;
 free(text);
 if(e)snprintf(notice,sizeof notice,"Report not saved (%d). Choose a new name.",e);
 else if(oversized)strcpy(notice,"Saved. Report exceeds PressView limits. Use a text editor.");
 else strcpy(notice,"Saved manifest with independent SHA-256 values for both forks.");
 LabRefresh();
}
static void draw(void){
 unsigned long fg=LabText();
 char line[256],d[32],r[32],name[MaxPath];
 boxFill(0,0,Width,Height,LabSurface());familyBar(Width,151,"PressCheck",working?"Scanning":paused?"Paused":complete?"Preflight ready":"Print handoff");
 int kind=Width-470,data=Width-344,resource=Width-240,change=Width-132;
 int first=Width==624?225:280,second=Width==624?374:443;
 boxFill(14,51,Width-28,60,FamilyNight);
 font(12,bold,paper);clipped(26,74,first-36,rootName);
 if(complete){decimal(totals[0],d);decimal(totals[1],r);}
 else{strcpy(d,"-");strcpy(r,"-");}
 font(10,0,0xd3e1f4);label(26,96,"LOGICAL BYTES");
 label(first,74,"DATA FORK");label(second,74,"RESOURCE FORK");label(change,74,"ALIAS RISKS");
 font(12,bold,paper);label(first,96,d);label(second,96,r);
 /* A partial catalog cannot clear a delivery for handoff. */
 if(complete)sprintf(line,"%d",warnings);else strcpy(line,"-");
 font(12,bold,!complete?paper:warnings?FamilyHoney:FamilyMint);label(change,96,line);
 boxFill(14,122,Width-28,Page*21+28,shade);boxFill(15,123,Width-30,26,0xd9e1eb);
 font(10,bold,ink);label(26,140,"Name");label(kind,140,"Kind");label(data,140,"Data");label(resource,140,"Resource");label(change,140,"Change");
 boxFill(15,149,Width-46,Page*21,paper);
 for(int j=0;j<Page&&j+top<n+removed;j++){
  int i=j+top+1,y=149+j*21,sel=selected==i;
  Item *v=rowItem(i);
  boxFill(15,y,Width-46,21,sel?labSelection(0):j%2?FamilyMist:paper);
  unsigned long c=sel?labSelection(1):ink;
  font(10,v->dir?bold:0,c);clipped(v->parent?40:26,y+15,kind-49,v->name);
  if(v->parent)boxFill(26,y+9,6,2,c);
  font(10,0,sel?c:v->alias>=2?0x9c351e:muted);label(kind,y+15,v->dir?"Folder":types[v->alias]);
  font(10,0,c);
  if(i<=n&&!v->dir){number(data+30,y+15,v->bytes[0]);number(resource+57,y+15,v->bytes[1]);}
  if(complete&&rowAdvice(i))font(10,bold,sel?c:0x923c29);
  label(change,y+15,rowChange(i));
 }
 font(10,bold,fg);clipped(15,Height-51,Width-30,notice);
 familyRule(0,Height-38,Width);
 font(10,0,fg);
 if(selected&&selected<=n+removed){
  Item *v=rowItem(selected);
  if(selected>n)path(base,lost[selected-n-1],name);
  else path(current,selected,name);
  clipped(15,Height-15,Width-325,name);
  if(selected>n)label(Width-305,Height-15,"Missing from current scan. See File Info.");
  else if(!v->dir&&complete){
   char dataHash[65],resourceHash[65];
   digestHex(dataHash,v->hash[0]);digestHex(resourceHash,v->hash[1]);
   sprintf(line,"SHA-256    %.12s / %.12s",dataHash,resourceHash);
   label(Width-305,Height-15,line);
  }
 }else label(15,Height-15,"Choose a folder. Rescan compares both forks. Command-J jumps to a change or alias risk.");
}
static void revealRow(void){
 if(selected<=top)top=selected-1;
 if(selected>top+Page)top=selected-Page;
 update();
}
static void command(int id){
 if(id==Bar){top=LabValue(Bar);LabRefresh();return;}
 if(working){
  if(id==PauseJob){working=0;paused=1;strcpy(notice,"Incomplete   /   Paused. Space resumes or Rescan restarts.");update();}
  return;
 }
 if(id==ContinueJob&&paused){working=1;paused=0;strcpy(notice,"Incomplete   /   Resuming");update();}
 if(id==Pick){
  Folder tmp;
  OSErr e=chooseFolder(&tmp,"Choose delivery folder");
  if(!e)start(tmp);
  else if(e!=userCanceledErr){sprintf(notice,"Cannot open folder (%d).",e);LabRefresh();}
 }
 if(id==Scan&&folder.id)start(folder);
 if(id==Remember&&complete){remember();strcpy(notice,"Baseline updated in memory. Rescan to compare changes.");update();}
 if(id==SaveList&&complete)saveManifest();
 if(id==NextChange&&complete){
  for(int j=0;j<n+removed;j++){
   int i=(selected+j)%(n+removed)+1;
   if(rowAdvice(i)){
    selected=i;revealRow();return;
   }
  }
  strcpy(notice,"No changed files or alias risks in the list.");LabRefresh();
 }
}
static void key(int c){
 if(c==27||c==' '){command(working?PauseJob:ContinueJob);return;}
 if(c==31&&selected<n+removed)selected++;
 else if(c==30&&selected>1)selected--;
 else return;
 revealRow();
}
static void click(Point pt){
 if(pt.h>=15&&pt.h<Width-31&&pt.v>=149&&pt.v<149+Page*21){
  int i=top+(pt.v-149)/21+1;
  if(i<=n+removed){selected=i;update();}
 }
}
int main(void){
 static const LabItem menu[]={{"Choose Folder...",'O',Pick},{"Rescan",'R',Scan},{"Pause",'.',PauseJob},{"Resume",'U',ContinueJob},{"Set Baseline",'B',Remember},{"Save Manifest...",'S',SaveList},{"Next Change or Risk",'J',NextChange},{"Quit",'Q',LabQuit},{NULL,0,0}};
 if(!LabBeginSized("PressCheck",&Width,&Height,624,412,menu))return 1;
 if(Width==624)Page=9;
 int stride=(Width-161)/6;
 const char *titles[]={"Folder...","Rescan","Pause","Resume","Baseline","Save..."};
 for(int i=0;i<6;i++)if(!LabButton(i+1,titles[i],151+i*stride,13,stride-5))return 1;
 if(!LabScroll(Bar,Width-31,148,Page*21+1,Page))return 1;
 openInspector();
 strcpy(rootName,"No folder selected");strcpy(notice,"Choose a folder to begin.");update();
 LabRun((LabActions){draw,command,click,key,idle});
 cancelIO();
 return 0;
}

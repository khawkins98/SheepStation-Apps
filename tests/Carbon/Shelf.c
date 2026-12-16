/* Private PowerPC-only Data Browser trial. Multiversal omits these CarbonLib
   interfaces. Keep the 2-byte Mac ABI and application callbacks isolated here. */
#include <Carbon.h>
#include <stdio.h>
#include <string.h>
typedef ControlHandle Browser;
typedef UInt32 ID;
extern pascal short HandleControlClick(Browser,Point,UInt16,ControlActionUPP);
typedef LONGINT ShelfStatus;
#pragma pack(push,2)
typedef struct {
 ID property,type,flags,version;
 UInt16 min,max,offset;
 void *title;
 UInt16 order;
 unsigned char font[24],content[6];
} Column;
typedef struct {
 ID version;
 ShelfStatus (*data)(Browser,ID,ID,void*,Boolean);
 Boolean (*compare)(Browser,ID,ID,ID);
 void *unused[8];
} Callbacks;
#pragma pack(pop)
extern pascal ShelfStatus CreateNewWindow(UInt32,UInt32,const Rect*,WindowRef*);
extern pascal ShelfStatus CreateDataBrowserControl(WindowRef,const Rect*,ID,Browser*);
extern pascal ShelfStatus SetDataBrowserCallbacks(Browser,Callbacks*);
extern pascal ShelfStatus AddDataBrowserListViewColumn(Browser,Column*,ID);
extern pascal ShelfStatus AddDataBrowserItems(Browser,ID,ID,const ID*,ID);
extern pascal ShelfStatus SetDataBrowserItemDataText(void*,void*);
extern pascal ShelfStatus SetDataBrowserSelectedItems(Browser,ID,const ID*,ID);
extern pascal ShelfStatus MoveDataBrowserSelectionAnchor(Browser,ID,Boolean);
extern pascal ShelfStatus SetDataBrowserSortProperty(Browser,ID);
extern pascal ShelfStatus SetDataBrowserSortOrder(Browser,UInt16);
extern pascal ShelfStatus SortDataBrowserContainer(Browser,ID,Boolean);
extern pascal ShelfStatus GetDataBrowserSelectionAnchor(Browser,ID*,ID*);
extern pascal void *CFStringCreateWithCString(void*,const char*,ID);
extern pascal void CFRelease(void*);
enum {Name=1024,Group,Version,DownloadKB,Count=42};
static const char *apps[]={"SheepArchive","SheepCommander","SheepDisk","SheepEdit","SheepFetch","SheepMonitor","SheepPkg","SheepShell","Scout","ScriptDeck","WaveDeck","CueSheet","PressCheck","TimeCapsule"};
static const char *groups[]={"Storage","Files","Storage","Writing","Network","System","System","System","Search","Automation","Audio","Audio","Print","Storage"};
extern pascal ShelfStatus SetDataBrowserTableViewNamedColumnWidth(Browser,ID,UInt16);
extern pascal ShelfStatus SetDataBrowserTableViewRowHeight(Browser,UInt16);
extern pascal ShelfStatus SetDataBrowserTableViewHiliteStyle(Browser,ID);
extern pascal ShelfStatus SetDataBrowserItemDataIcon(void*,void*);
extern pascal ShelfStatus GetIconRefFromFile(const FSSpec*,void**,short*);
extern pascal ShelfStatus ReleaseIconRef(void*);
static void *icons[14];
static int loaded;
static void loadIcons(void){
 ProcessSerialNumber me={0,kCurrentProcess};
 ProcessInfoRec pi={0};FSSpec file;
 pi.processInfoLength=sizeof pi;pi.processAppSpec=&file;
 if(GetProcessInformation(&me,&pi))return;
 for(int i=0;i<14;i++){
  short label=0;
  file.name[0]=strlen(apps[i]);memcpy(file.name+1,apps[i],file.name[0]);
  if(!GetIconRefFromFile(&file,&icons[i],&label)&&icons[i])loaded++;
  else icons[i]=NULL;
 }
}
static char names[Count][60],versions[Count][12],sizes[Count][16];
static unsigned kb[Count];
static const char *field(ID row,ID col){
 unsigned i=row-1;
 return col==Name?names[i]:col==Group?groups[i%14]:col==Version?versions[i]:sizes[i];
}
static ShelfStatus data(Browser b,ID row,ID col,void *out,Boolean write){
 if(write||!row||row>Count||col<Name||col>DownloadKB)return -4979;
 if(col==Name&&icons[(row-1)%14])SetDataBrowserItemDataIcon(out,icons[(row-1)%14]);
 void *s=CFStringCreateWithCString(NULL,field(row,col),0);
 if(!s)return -108;
 ShelfStatus err=SetDataBrowserItemDataText(out,s);
 CFRelease(s);return err;
}
static Boolean compare(Browser b,ID a,ID z,ID col){
 if(!a||!z||a>Count||z>Count)return a<z;
 int diff=col==DownloadKB?(int)kb[a-1]-(int)kb[z-1]:strcmp(field(a,col),field(z,col));
 return diff?diff<0:a<z;
}
extern pascal ShelfStatus InitDataBrowserCallbacks(Callbacks*);
extern pascal __typeof__(&data) NewDataBrowserItemDataUPP(__typeof__(&data));
extern pascal __typeof__(&compare) NewDataBrowserItemCompareUPP(__typeof__(&compare));
static ShelfStatus populate(Browser b){
 /* Direct function pointers crashed the PowerPC guest on selection.
    Ask CarbonLib to construct its callback descriptors. */
 static Callbacks cb;
 ShelfStatus init=InitDataBrowserCallbacks(&cb);
 if(init)return init;
 cb.data=NewDataBrowserItemDataUPP(data);
 cb.compare=NewDataBrowserItemCompareUPP(compare);
 if(!cb.data||!cb.compare)return -108;
 ShelfStatus e=SetDataBrowserCallbacks(b,&cb);
 const char *titles[]={"Application","Category","Release","Download"};
 ID ids[Count];
 for(int i=0;i<Count;i++){
  ids[i]=i+1;
  sprintf(names[i],"%s%s",apps[i%14],i<14?"":i<28?" Update":" Developer Preview for Power Macintosh");
  sprintf(versions[i],"%d.%d",i/14+1,i%7);
  kb[i]=45+(i*137)%2011;
  sprintf(sizes[i],"%u KB",kb[i]);
 }
 for(int j=0;!e&&j<4;j++){
  Column c={0};
  c.property=Name+j;c.type=j?'text':'ticn';c.flags=0x60000|(j==0?0x90000:0);
  c.min=j==0?160:76;c.max=j?175:480;c.order=1;
  c.title=CFStringCreateWithCString(NULL,titles[j],0);
  if(!c.title)return -108;
  e=AddDataBrowserListViewColumn(b,&c,j);
  CFRelease(c.title);
  static const UInt16 widths[]={320,142,94,126};
  if(!e)e=SetDataBrowserTableViewNamedColumnWidth(b,Name+j,widths[j]);
 }
 if(!e)e=SetDataBrowserTableViewRowHeight(b,22);
 if(!e)e=SetDataBrowserTableViewHiliteStyle(b,1);
 if(!e)e=SetDataBrowserSortProperty(b,Name);
 if(!e)e=AddDataBrowserItems(b,0,Count,ids,0);
 if(!e)e=SortDataBrowserContainer(b,0,0);
 if(!e)e=SetDataBrowserSelectedItems(b,1,ids,1);
 return e;
}
/* Some Kaleidoscope schemes draw selected text and the highlight with the
   same color. Keep all four values readable outside the native control. */
static void detail(short width,short height,ID row){
 Rect box={height-62,12,height-18,width-12};
 RGBColor fg,bg,ink={0,0,0},paper={65535,65535,65535};
 GetForeColor(&fg);GetBackColor(&bg);
 RGBForeColor(&ink);RGBBackColor(&paper);EraseRect(&box);FrameRect(&box);
 Str255 line;
 TextFont(0);TextSize(12);
 MoveTo(22,height-45);
 if(row&&row<=Count){
  line[0]=snprintf((char*)line+1,254,"%s",names[row-1]);DrawString(line);
  MoveTo(22,height-27);
  line[0]=snprintf((char*)line+1,254,"Category  %s      Release  %s      Download  %s",
    field(row,Group),field(row,Version),field(row,DownloadKB));DrawString(line);
 }
 RGBForeColor(&fg);RGBBackColor(&bg);
}

extern pascal ShelfStatus GetDataBrowserSortProperty(Browser,ID*);
extern pascal ShelfStatus GetDataBrowserSortOrder(Browser,UInt16*);
int main(void){
 WindowRef w=NULL;Browser b=NULL;
 Rect bounds={100,120,566,880},inside={12,12,396,748},limits={260,555,690,980};
 ShelfStatus e=CreateNewWindow(6,1|16,&bounds,&w);
 if(e||!w)return 1;
 SetPortWindowPort(w);loadIcons();
 e=CreateDataBrowserControl(w,&inside,'lstv',&b);
 if(!e)e=populate(b);
 ShowWindow(w);
 short width=760,height=466;
 ID previous=~0UL;
 Str255 title;
 title[0]=snprintf((char*)title+1,254,"Shelf  /  42 samples  /  %d icons  /  N name   C category   R release   S size   Q quit",loaded);
 if(e)title[0]=snprintf((char*)title+1,254,"Shelf setup failed (%ld)   Q quit",(long)e);
 SetWTitle(w,title);
 for(;;){
  ID a=0,z=0;
  if(!e)GetDataBrowserSelectionAnchor(b,&a,&z);
  if(a!=previous){detail(width,height,a);previous=a;}
  EventRecord ev;
  if(!WaitNextEvent(everyEvent,&ev,15,0))continue;
  if(ev.what==keyDown||ev.what==autoKey){
   int k=ev.message&255;
   if(k=='q'||k==27)break;
   if(e)continue;
   if(k==30||k==31)e=MoveDataBrowserSelectionAnchor(b,k-30,0);
   if(k=='s'||k=='n'||k=='c'||k=='r'){
    ID sort=Name;UInt16 order=1;
    GetDataBrowserSortProperty(b,&sort);
    GetDataBrowserSortOrder(b,&order);
    ID next=k=='s'?DownloadKB:k=='c'?Group:k=='r'?Version:Name;
    order=next==sort&&order==1?2:1;sort=next;
    e=SetDataBrowserSortProperty(b,sort);
    if(!e)e=SetDataBrowserSortOrder(b,order);
    if(!e)e=SortDataBrowserContainer(b,0,0);
   }
  }else if(ev.what==updateEvt){
   BeginUpdate(w);DrawControls(w);DrawGrowIcon(w);detail(width,height,a);EndUpdate(w);
  }else if(ev.what==mouseDown){
   WindowRef hit=NULL;short part=FindWindow(ev.where,&hit);
   if(hit!=w)continue;
   if(part==inGoAway&&TrackGoAway(w,ev.where))break;
   if(part==inDrag){Rect screen={24,0,760,1024};DragWindow(w,ev.where,&screen);}
   if(part==inGrow){
    LONGINT size=GrowWindow(w,ev.where,&limits);
    if(size){
     width=size&65535;height=(size>>16)&65535;
     SizeWindow(w,width,height,true);
     SizeControl(b,width-24,height-82);
     Rect redraw={0,0,height,width};InvalWindowRect(w,&redraw);
    }
   }
   if(part==inContent&&!e){
    Point p=ev.where;GlobalToLocal(&p);
    if(PtInRect(p,&(Rect){12,12,height-70,width-12}))HandleControlClick(b,p,ev.modifiers,(ControlActionUPP)-1);
   }
  }
 }
 DisposeWindow(w);
 for(int i=0;i<14;i++)if(icons[i])ReleaseIconRef(icons[i]);
 return 0;
}

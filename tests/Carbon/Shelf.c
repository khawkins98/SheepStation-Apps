/* Private PowerPC-only Data Browser trial using the public Carbon contracts. */
#include <Carbon.h>
#include <stdio.h>
#include <string.h>
typedef ControlRef Browser;
typedef UInt32 ID;
typedef LONGINT ShelfStatus;
enum {Name=1024,Group,Version,DownloadKB,Count=42};
static const char *apps[]={"SheepArchive","SheepCommander","SheepDisk","SheepEdit","SheepFetch","SheepMonitor","SheepPkg","SheepShell","Scout","ScriptDeck","WaveDeck","CueSheet","PressCheck","TimeCapsule"};
static const char *groups[]={"Storage","Files","Storage","Writing","Network","System","System","System","Search","Automation","Audio","Audio","Print","Storage"};
static IconRef icons[14];
static int loaded;
static DataBrowserItemDataUPP itemDataUPP;
static DataBrowserItemCompareUPP itemCompareUPP;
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
static ShelfStatus data(Browser b,ID row,ID col,DataBrowserItemDataRef out,Boolean write){
 if(write||!row||row>Count||col<Name||col>DownloadKB)return errDataBrowserPropertyNotSupported;
 if(col==Name&&icons[(row-1)%14])SetDataBrowserItemDataIcon(out,icons[(row-1)%14]);
 CFStringRef s=CFStringCreateWithCString(NULL,field(row,col),kCFStringEncodingMacRoman);
 if(!s)return -108;
 ShelfStatus err=SetDataBrowserItemDataText(out,s);
 CFRelease(s);return err;
}
static Boolean compare(Browser b,ID a,ID z,ID col){
 if(!a||!z||a>Count||z>Count)return a<z;
 int diff=col==DownloadKB?(int)kb[a-1]-(int)kb[z-1]:strcmp(field(a,col),field(z,col));
 return diff?diff<0:a<z;
}
static ShelfStatus populate(Browser b){
 /* Direct function pointers crashed the PowerPC guest on selection.
    Ask CarbonLib to construct its callback descriptors. */
 static DataBrowserCallbacks cb;
 cb.version=kDataBrowserLatestCallbacks;
 ShelfStatus init=InitDataBrowserCallbacks(&cb);
 if(init)return init;
 itemDataUPP=NewDataBrowserItemDataUPP(data);
 itemCompareUPP=NewDataBrowserItemCompareUPP(compare);
 if(!itemDataUPP||!itemCompareUPP)return -108;
 cb.u.v1.itemDataCallback=itemDataUPP;
 cb.u.v1.itemCompareCallback=itemCompareUPP;
 ShelfStatus e=SetDataBrowserCallbacks(b,&cb);
 if(!e)e=SetDataBrowserTableViewGeometry(b,true,false);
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
  DataBrowserListViewColumnDesc c={0};
  c.propertyDesc.propertyID=Name+j;
  c.propertyDesc.propertyType=j?kDataBrowserTextType:kDataBrowserIconAndTextType;
  c.propertyDesc.propertyFlags=kDataBrowserListViewDefaultColumnFlags
   |(j==0?kDataBrowserListViewSelectionColumn:0);
  c.headerBtnDesc.version=kDataBrowserListViewLatestHeaderDesc;
  c.headerBtnDesc.minimumWidth=j==0?160:76;c.headerBtnDesc.maximumWidth=j?175:480;
  c.headerBtnDesc.initialOrder=kDataBrowserOrderIncreasing;
  c.headerBtnDesc.titleString=CFStringCreateWithCString(NULL,titles[j],kCFStringEncodingMacRoman);
  if(!c.headerBtnDesc.titleString)return -108;
  e=AddDataBrowserListViewColumn(b,&c,j);
  CFRelease(c.headerBtnDesc.titleString);
  static const UInt16 widths[]={320,142,94,126};
  if(!e)e=SetDataBrowserTableViewNamedColumnWidth(b,Name+j,widths[j]);
 }
 if(!e)e=SetDataBrowserTableViewRowHeight(b,22);
 if(!e)e=SetDataBrowserTableViewHiliteStyle(b,kDataBrowserTableViewFillHilite);
 if(!e)e=SetDataBrowserSortProperty(b,Name);
 if(!e)e=AddDataBrowserItems(b,0,Count,ids,0);
 if(!e)e=SortDataBrowserContainer(b,0,0);
 if(!e)e=SetDataBrowserSelectedItems(b,1,ids,kDataBrowserItemsAssign);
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

int main(void){
 WindowRef w=NULL;Browser b=NULL;
 Rect bounds={100,120,566,880},inside={12,12,396,748},limits={260,555,690,980};
 ShelfStatus e=CreateNewWindow(6,1|16,&bounds,&w);
 if(e||!w)return 1;
 SetPortWindowPort(w);loadIcons();
 e=CreateDataBrowserControl(w,&inside,kDataBrowserListView,&b);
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
   if(k==30||k==31)e=MoveDataBrowserSelectionAnchor(b,
    k==30?kDataBrowserSelectionAnchorUp:kDataBrowserSelectionAnchorDown,false);
   if(k=='s'||k=='n'||k=='c'||k=='r'){
    DataBrowserPropertyID sort=Name;DataBrowserSortOrder order=kDataBrowserOrderIncreasing;
    GetDataBrowserSortProperty(b,&sort);
    GetDataBrowserSortOrder(b,&order);
    DataBrowserPropertyID next=k=='s'?DownloadKB:k=='c'?Group:k=='r'?Version:Name;
    order=next==sort&&order==kDataBrowserOrderIncreasing
     ?kDataBrowserOrderDecreasing:kDataBrowserOrderIncreasing;sort=next;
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
     if(b)SizeControl(b,width-24,height-82);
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
 if(itemDataUPP)DisposeDataBrowserItemDataUPP(itemDataUPP);
 if(itemCompareUPP)DisposeDataBrowserItemCompareUPP(itemCompareUPP);
 for(int i=0;i<14;i++)if(icons[i])ReleaseIconRef(icons[i]);
 return 0;
}

#include "Edit.h"
#include "LabKit.h"
#include "LabSave.h"
#include <stdio.h>
/* Non-Carbon AppearanceLib exports omitted from this Multiversal SDK.
   ControlDefinitions.h specifies version 0, icon suite 0 and a Str255. */
typedef struct {short version,icon;Str255 name;} TabInfo;
_Static_assert(sizeof(TabInfo)==260,"ControlTabInfoRec layout");
extern pascal OSErr SetControlData(ControlHandle,short,ResType,LONGINT,const void*);
extern pascal LONGINT SetThemeWindowBackground(WindowPtr,short,Boolean);
extern pascal LONGINT RegisterAppearanceClient(void);
extern pascal LONGINT UnregisterAppearanceClient(void);
extern pascal LONGINT GetThemeBrushAsColor(short,short,Boolean,RGBColor*);
extern pascal LONGINT GetThemeTextColor(short,short,Boolean,RGBColor*);
enum { tabProc=128, capacity=32 };
typedef struct {int id,proc,enabled;ControlHandle h;} Binding;
static Binding controls[capacity];
static int count,done,registered;
static WindowPtr window;
static MenuHandle apple,file;
static Rect screen,bounds;
static const LabItem *menu;
static int menuCount;
static LabActions events;
static int (*editHandler)(int);
static unsigned modifiers;
void LabEditHandler(int (*fn)(int)){editHandler=fn;}
unsigned LabModifiers(void){return modifiers;}
static AEEventHandlerUPP handler;
#ifdef LAB_DOCUMENT
/* Editors must be able to veto every quit route before the window is disposed. */
extern int LabMayClose(void);
extern void LabDocumentActivate(int);
extern void LabDocumentDispose(void);
#else
#define LabMayClose() 1
#endif
static pascal OSErr receive(const AppleEvent *a,AppleEvent *b,long mode){
 (void)a;(void)b;
 if(mode&&!LabMayClose())return userCanceledErr;
 if(mode)done=1;
 return noErr;
}
static Binding *lookup(int id){
 for(int i=0;i<count;i++)if(controls[i].id==id)return controls+i;
 return NULL;
}
static unsigned long rgb(RGBColor c){
 return ((unsigned long)(c.red>>8)<<16)|((unsigned long)(c.green>>8)<<8)|(c.blue>>8);
}
unsigned long LabSurface(void){
 RGBColor c;
 return GetThemeBrushAsColor(1,32,true,&c)?0xdddddd:rgb(c);
}
unsigned long LabText(void){
 RGBColor c;
 return GetThemeTextColor(1,32,true,&c)?0x161616:rgb(c);
}
WindowPtr LabWindow(void){return window;}
void LabRenameCommand(int id,const char *label){
 for(int i=0;i<menuCount;i++)if(menu[i].id==id){
  Str255 s;LabPString(s,label);SetMenuItemText(file,i+1,s);return;
 }
}
void LabRefresh(void){SetPort(window);InvalRect(&bounds);}
void LabInvalidate(int x,int y,int w,int h){
 Rect r;SetRect(&r,x,y,x+w,y+h);SetPort(window);InvalRect(&r);
}
int LabBegin(const char *title,short w,short h,const LabItem *items){
 return LabBeginSized(title,&w,&h,w,h,items);
}
int LabBeginSized(const char *title,short *width,short *height,short smallW,short smallH,const LabItem *items){
 Rect r;Str255 s;
 InitGraf(&qd.thePort);InitFonts();InitWindows();InitMenus();
 TEInit();InitDialogs(NULL);InitCursor();
 registered=RegisterAppearanceClient()==0;
 apple=NewMenu(128,(ConstStr255Param)"\001\024");
 file=NewMenu(129,(ConstStr255Param)"\004File");
 if(!apple||!file)return 0;
 AppendResMenu(apple,'DRVR');InsertMenu(apple,0);
 menu=items;
 for(;menu[menuCount].title;menuCount++){
  const LabItem *m=menu+menuCount;
  char entry[256];
  if(strlen(m->title)>250||!m->id)return 0;
  strcpy(entry,m->title);
  if(m->key)sprintf(entry+strlen(entry),"/%c",m->key);
  LabPString(s,entry);AppendMenu(file,s);
 }
 InsertMenu(file,0);DrawMenuBar();
 screen=qd.screenBits.bounds;
 /* Leave space for the menu bar, themed title bar and frame on a 640 x 480 desktop. */
 if(screen.right-screen.left<*width+16||screen.bottom-screen.top<*height+64){
  *width=smallW;*height=smallH;
 }
 short w=*width,h=*height;
 short x=(screen.right-w)/2,y=(screen.bottom-h+36)/2;
 SetRect(&r,x,y,x+w,y+h);SetRect(&bounds,0,0,w,h);
 LabPString(s,title);
 window=NewCWindow(NULL,&r,s,false,noGrowDocProc,(WindowPtr)-1L,true,0);
 if(!window)return 0;
 SetThemeWindowBackground(window,1,true);
 SetPort(window);
 handler=NewAEEventHandlerUPP(receive);
 if(handler){
  AEInstallEventHandler(kCoreEventClass,kAEOpenApplication,handler,0,false);
  AEInstallEventHandler(kCoreEventClass,kAEQuitApplication,handler,1,false);
 }
 return 1;
}
static ControlHandle add(int id,const char *name,int x,int y,int w,int h,int proc){
 Rect r;Str255 s;
 if(count==capacity||id<=0||id>=LabQuit||lookup(id)||w<=0||h<=0)return NULL;
 LabPString(s,name);SetRect(&r,x,y,x+w,y+h);
 ControlHandle c=NewControl(window,&r,s,true,0,0,proc==tabProc?0:1,proc,id);
 if(c)controls[count++]=(Binding){id,proc,1,c};
 return c;
}
int LabButton(int id,const char *name,int x,int y,int w){
 return add(id,name,x,y,w,23,0)!=NULL;
}
int LabCheck(int id,const char *name,int x,int y,int w){
 return add(id,name,x,y,w,20,checkBoxProc)!=NULL;
}
int LabTabs(int id,const char **labels,int n,int x,int y,int w,int h){
 if(n<1||n>32)return 0;
 ControlHandle c=add(id,"",x,y,w,h,tabProc);
 if(!c)return 0;
 SetControlMaximum(c,n);
 for(int i=0;i<n;i++){
  TabInfo t={0};LabPString(t.name,labels[i]);
  if(SetControlData(c,i+1,'tabi',sizeof(t),&t)){
   DisposeControl(c);count--;return 0;
  }
 }
 SetControlValue(c,1);return 1;
}
void LabVisible(int id,int visible){
 Binding *b=lookup(id);if(!b)return;
 if(visible)ShowControl(b->h);else HideControl(b->h);
}
void LabTitle(int id,const char *label){
 Binding *b=lookup(id);if(!b)return;
 Str255 s;LabPString(s,label);SetControlTitle(b->h,s);
 LabRenameCommand(id,label);
}
void LabEnable(int id,int enabled){
 Binding *b=lookup(id);if(!b||b->enabled==!!enabled)return;
 b->enabled=!!enabled;HiliteControl(b->h,enabled?0:255);
 for(int i=0;i<menuCount;i++)if(menu[i].id==id){
  if(enabled)EnableItem(file,i+1);else DisableItem(file,i+1);
 }
}
int LabValue(int id){Binding *b=lookup(id);return b?GetControlValue(b->h):0;}
void LabSet(int id,int value){
 Binding *b=lookup(id);
 if(b&&LabValue(id)!=value)SetControlValue(b->h,value);
}
static int scrollPage[capacity];
int LabScroll(int id,int x,int y,int h,int page){
 ControlHandle c=add(id,"",x,y,16,h,scrollBarProc);
 if(!c)return 0;
 scrollPage[count-1]=page;
 return 1;
}
void LabRange(int id,int top,int max){
 Binding *b=lookup(id);if(!b||b->proc!=scrollBarProc)return;
 if(GetControlMaximum(b->h)!=max)SetControlMaximum(b->h,max);
 LabSet(id,top);
}
void LabEditMenu(void){
 Str255 title;LabPString(title,"Edit");
 MenuHandle edit=NewMenu(130,title);
 if(!edit)return;
 LabPString(title,"Cut/X;Copy/C;Paste/V;Select All/A");
 AppendMenu(edit,title);InsertMenu(edit,0);DrawMenuBar();
}
static void dispatch(int id){
 Binding *b=lookup(id);
 if(b&&!b->enabled)return;
 if(id==LabQuit){done=LabMayClose();return;}
 if(b&&b->proc==checkBoxProc)LabSet(id,!LabValue(id));
 events.command(id);
}
static void choice(long m){
 int item=(short)m;
 HiliteMenu(0);
 if((m>>16)==130&&(!editHandler||!editHandler(item)))EditMenu(item);
 if((m>>16)==129&&item>=1&&item<=menuCount)dispatch(menu[item-1].id);
 if((m>>16)==128&&item){Str255 s;GetMenuItemText(apple,item,s);OpenDeskAcc(s);}
}
static void mouse(Point p){
 WindowPtr hit=NULL;short part=FindWindow(p,&hit);
 if(part==inMenuBar){choice(MenuSelect(p));return;}
 if(hit!=window)return;
 if(part==inGoAway)done=TrackGoAway(window,p)&&LabMayClose();
 if(part==inDrag)DragWindow(window,p,&screen);
 if(part!=inContent)return;
 if(FrontWindow()!=window){SelectWindow(window);return;}
 SetPort(window);GlobalToLocal(&p);
 ControlHandle h=NULL;
 if(FindControl(p,window,&h)){
  Binding *b=lookup(GetControlReference(h));
  if(!b||!b->enabled)return;
  int action=TrackControl(h,p,NULL);
  if(!action)return;
  if(b->proc==scrollBarProc){
   int v=LabValue(b->id),span=scrollPage[b-controls];
   if(action==inUpButton)v--;
   if(action==inDownButton)v++;
   if(action==inPageUp)v-=span;
   if(action==inPageDown)v+=span;
   LabSet(b->id,v);
  }
  dispatch(b->id);
 }else if(events.click)events.click(p);
}
void LabRun(LabActions actions){
 EventRecord ev;
 events=actions;ShowWindow(window);SelectWindow(window);
 while(!done){
  SetPort(window);
  unsigned delay=events.idle?events.idle():30;
  if(FrontWindow()==window)EditIdle();
  if(!WaitNextEvent(everyEvent,&ev,delay,NULL))continue;
  SetPort(window);modifiers=ev.modifiers;
  if(ev.what==updateEvt&&(WindowPtr)ev.message==window){
   BeginUpdate(window);
   /* A tab panel owns its background. Paint it before client content. */
   for(int i=0;i<count;i++)if(controls[i].proc==tabProc)Draw1Control(controls[i].h);
   events.paint();EditDraw();ForeColor(blackColor);
   for(int i=0;i<count;i++)if(controls[i].proc!=tabProc)Draw1Control(controls[i].h);
   EndUpdate(window);
  }else if(ev.what==activateEvt&&(WindowPtr)ev.message==window){EditActivate(ev.modifiers&activeFlag);
#ifdef LAB_DOCUMENT
   LabDocumentActivate(ev.modifiers&activeFlag);
#endif
   LabRefresh();}
  else if(ev.what==kHighLevelEvent)AEProcessAppleEvent(&ev);
  else if(ev.what==mouseDown)mouse(ev.where);
  else if(ev.what==keyDown||ev.what==autoKey){
   int c=ev.message&255;
   if(ev.modifiers&cmdKey){
    if(ev.what==keyDown){if(c=='w')done=LabMayClose();else choice(MenuKey(c));}
   }else if(events.key)events.key(c);
  }
 }
 if(handler){
  AERemoveEventHandler(kCoreEventClass,kAEOpenApplication,handler,false);
  AERemoveEventHandler(kCoreEventClass,kAEQuitApplication,handler,false);
  DisposeAEEventHandlerUPP(handler);
 }
#ifdef LAB_DOCUMENT
 LabDocumentDispose();
#endif
 EditEnd();DisposeWindow(window);
 if(registered)UnregisterAppearanceClient();
}

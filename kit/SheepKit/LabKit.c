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
extern pascal LONGINT SetThemeBackground(short,short,Boolean);
extern pascal LONGINT RegisterAppearanceClient(void);
extern pascal LONGINT UnregisterAppearanceClient(void);
extern pascal LONGINT GetThemeBrushAsColor(short,short,Boolean,RGBColor*);
extern pascal LONGINT GetThemeTextColor(short,short,Boolean,RGBColor*);
enum { tabProc=128, capacity=32 };
typedef struct {int id,proc,enabled;ControlHandle h;} Binding;
static Binding controls[capacity];
static int count,done,registered,windowActive;
static WindowPtr window;
#ifdef LAB_PALETTE
#include "Palettes.inc"
int LabDocumentFront(void){
 WindowPtr front=FrontWindow();
 /* With a utility in front, FrontNonFloatingWindow can fail to identify
    our document. Repeated SelectWindow calls then swallow every click.
    Only our own registered palettes share the single document target. */
 for(int i=0;i<viewCount;i++)if(views[i]->window==front)return 1;
 return front==window;
}
#endif
static MenuHandle apple,file,editCommands;
static const LabItem *editItems;
static int (*editAvailable)(int id);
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
extern int LabMayClose(int interactive);
extern void LabDocumentActivate(int);
extern void LabDocumentDispose(void);
#else
#define LabMayClose(interactive) 1
#endif
static pascal OSErr receive(const AppleEvent *a,AppleEvent *b,long mode){
 (void)a;(void)b;
 if(mode&&!LabMayClose(0))return userCanceledErr;
 if(mode)done=1;
 return noErr;
}
extern pascal LONGINT DrawThemeEditTextFrame(const Rect *,unsigned long);
extern pascal LONGINT DrawThemeFocusRect(const Rect *,Boolean);
void LabFieldFrame(int x,int y,int width,int height,int focused){
 Rect r;SetRect(&r,x,y,x+width,y+height);
 int active=windowActive&&LabDocumentFront();
 ForeColor(blackColor);BackColor(whiteColor);EraseRect(&r);
 if(DrawThemeEditTextFrame(&r,active?1:0))FrameRect(&r);
 if(active&&focused){InsetRect(&r,-2,-2);DrawThemeFocusRect(&r,true);}
}
#ifdef LAB_DOCUMENT
int LabAskSave(const char *title){
 /* Navigation.h constants omitted by Multiversal. Unknown replies and
    dialog failures must never authorize abandoning a document. */
 enum { closingDocument=1, saveFirst=1, abandonEdits=3 };
 LabOptions opt={0};GrafPtr port;UInt32 reply=0;
 if(NavGetDefaultDialogOptions(&opt.api))return LabKeepEditing;
 LabPString(opt.api.savedFileName,title);
 GetPort(&port);
 OSErr e=NavAskSaveChanges(&opt.api,closingDocument,&reply,NULL,NULL);
 SetPort(port);
 if(e)return LabKeepEditing;
 return reply==saveFirst?LabSaveFirst:reply==abandonEdits?LabDontSave:LabKeepEditing;
}
#endif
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
void LabThemeBackground(RGBColor *saved){
 if(saved)GetBackColor(saved);
 /* kThemeBrushDialogBackgroundActive is 1; SetThemeWindowBackground leaves
    the port's bkColor at whiteColor, which CDEFs use to erase bounds. */
 if(SetThemeBackground(1,32,true)){
  RGBColor c;
  if(GetThemeBrushAsColor(1,32,true,&c))c.red=c.green=c.blue=0xdddd;
  RGBBackColor(&c);
 }
 ForeColor(blackColor);
}
void LabRestoreBackground(const RGBColor *saved){
 if(saved){RGBColor copy=*saved;RGBBackColor(&copy);}
 ForeColor(blackColor);
}
/* Controls belong to window. Apply the brush on its port even if a caller
   currently has a palette or offscreen buffer selected. */
static void withControlPort(GrafPtr *oldPort,RGBColor *savedBg){
 GetPort(oldPort);SetPort(window);LabThemeBackground(savedBg);
}
static void endControlPort(GrafPtr oldPort,const RGBColor *savedBg){
 LabRestoreBackground(savedBg);SetPort(oldPort);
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
static int populateMenu(MenuHandle m,const LabItem *items,int allowSeparator){
 int i=0;
 for(;items[i].title;i++){
  const LabItem *entry=items+i;
  if(allowSeparator&&!entry->id&&strcmp(entry->title,"-")==0){
   AppendMenu(m,(ConstStr255Param)"\002(-");continue;
  }
  if(strlen(entry->title)>250||!entry->id){DisposeMenu(m);return -1;}
  char label[256];strcpy(label,entry->title);
  if(entry->key)sprintf(label+strlen(label),"/%c",entry->key);
  Str255 title;LabPString(title,label);AppendMenu(m,title);
 }
 return i;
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
 menuCount=populateMenu(file,menu,0);if(menuCount<0)return 0;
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
#ifdef LAB_PALETTE
 /* Initialize the floating layer before the first document joins the
    window list. Otherwise selecting it can bury a precreated palette. */
 /* OSStatus is a signed 32-bit result in this pinned interface. */
 extern pascal LONGINT InitFloatingWindows(void);
 InitFloatingWindows();
#endif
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
 GrafPtr port;RGBColor bg;
 withControlPort(&port,&bg);
 if(visible)ShowControl(b->h);else HideControl(b->h);
 endControlPort(port,&bg);
}
void LabTitle(int id,const char *label){
 Binding *b=lookup(id);if(!b)return;
 Str255 s;LabPString(s,label);
 GrafPtr port;RGBColor bg;
 withControlPort(&port,&bg);
 SetControlTitle(b->h,s);
 endControlPort(port,&bg);
 LabRenameCommand(id,label);
}
void LabEnable(int id,int enabled){
 /* A menu command such as Open Recent may have no window control. */
 if(id<=0||id>=LabQuit)return;
 Binding *b=lookup(id);
 if(b){
  if(b->enabled==!!enabled)return;
  b->enabled=!!enabled;
  GrafPtr port;RGBColor bg;
  withControlPort(&port,&bg);
  HiliteControl(b->h,enabled?0:255);
  endControlPort(port,&bg);
 }
 for(int i=0;i<menuCount;i++)if(menu[i].id==id){
  if(enabled)EnableItem(file,i+1);else DisableItem(file,i+1);
 }
 if(editCommands)for(int i=0;editItems[i].title;i++)if(editItems[i].id==id){
  if(enabled)EnableItem(editCommands,i+1);else DisableItem(editCommands,i+1);
 }
}
int LabValue(int id){Binding *b=lookup(id);return b?GetControlValue(b->h):0;}
void LabSet(int id,int value){
 Binding *b=lookup(id);
 if(b&&LabValue(id)!=value){
  GrafPtr port;RGBColor bg;
  withControlPort(&port,&bg);
  SetControlValue(b->h,value);
  endControlPort(port,&bg);
 }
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
 if(GetControlMaximum(b->h)!=max){
  GrafPtr port;RGBColor bg;
  withControlPort(&port,&bg);
  SetControlMaximum(b->h,max);
  endControlPort(port,&bg);
 }
 LabSet(id,top);
}
/* Consult live selection and scrap state only when routing a command.
   Updating these in idle would poll the Clipboard on every wakeup. */
static void prepareEdit(void){
 if(!editAvailable)return;
 for(int i=0;editItems[i].title;i++)if(editItems[i].id){
  if(editAvailable(editItems[i].id))EnableItem(editCommands,i+1);
  else DisableItem(editCommands,i+1);
 }
}
int LabEditCommands(const LabItem *items,int (*available)(int id)){
 Str255 title;LabPString(title,"Edit");
 MenuHandle m=NewMenu(130,title);
 if(!m)return 0;
 if(populateMenu(m,items,1)<0)return 0;
 editAvailable=available;editItems=items;editCommands=m;InsertMenu(m,0);DrawMenuBar();return 1;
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
 if(id==LabQuit){done=LabMayClose(1);return;}
 if(b&&b->proc==checkBoxProc)LabSet(id,!LabValue(id));
 events.command(id);
}
static void choice(long m){
 int item=(short)m;
 HiliteMenu(0);
#ifdef LAB_PALETTE
 if((m>>16)==WindowMenu&&item>0&&item<=viewCount)toggleView(views[item-1]);
#endif
 if((m>>16)==130){
  if(editCommands){
   for(int i=0;editItems[i].title;i++)if(item==i+1&&editItems[i].id)dispatch(editItems[i].id);
  }else if(!editHandler||!editHandler(item))EditMenu(item);
 }
 if((m>>16)==129&&item>=1&&item<=menuCount)dispatch(menu[item-1].id);
 if((m>>16)==128&&item){Str255 s;GetMenuItemText(apple,item,s);OpenDeskAcc(s);}
}
static void mouse(Point p){
 WindowPtr hit=NULL;short part=FindWindow(p,&hit);
 if(part==inMenuBar){prepareEdit();choice(MenuSelect(p));return;}
 if(hit!=window)return;
 if(part==inGoAway)done=TrackGoAway(window,p)&&LabMayClose(1);
 if(part==inDrag)DragWindow(window,p,&screen);
 if(part!=inContent)return;
 if(!LabDocumentFront()){SelectWindow(window);return;}
 SetPort(window);GlobalToLocal(&p);
 ControlHandle h=NULL;
 if(FindControl(p,window,&h)){
  Binding *b=lookup(GetControlReference(h));
  if(!b||!b->enabled)return;
  RGBColor bg;LabThemeBackground(&bg);
  int action=TrackControl(h,p,NULL);
  LabRestoreBackground(&bg);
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
#if defined(LAB_PALETTE_FIELD) || defined(LAB_GROUP_FIELD)
  /* A front palette deactivates the document window even while keystrokes
     still target its selection. Track the whole window group for TextEdit. */
  int active=LabDocumentFront();
  if(windowActive!=active){
   windowActive=active;
#ifdef LAB_GROUP_FIELD
   EditActivate(active);
#else
   LabDocumentActivate(active);
#endif
   LabRefresh();
  }
#endif
  unsigned delay=events.idle?events.idle():30;
#ifndef LAB_PALETTE_FIELD
  if(LabDocumentFront())EditIdle();
#endif
  if(!WaitNextEvent(everyEvent,&ev,delay,NULL))continue;
  SetPort(window);modifiers=ev.modifiers;
#ifdef LAB_PALETTE
  if(paletteEvent(&ev))continue;
#endif
  if(ev.what==updateEvt&&(WindowPtr)ev.message==window){
   BeginUpdate(window);
   /* A tab panel owns its background. Paint it before client content. */
   for(int i=0;i<count;i++)if(controls[i].proc==tabProc){
    RGBColor bg;LabThemeBackground(&bg);
    Draw1Control(controls[i].h);
    LabRestoreBackground(&bg);
   }
   events.paint();
#ifndef LAB_PALETTE_FIELD
   EditDraw();
#endif
   ForeColor(blackColor);
   for(int i=0;i<count;i++)if(controls[i].proc!=tabProc){
    RGBColor bg;LabThemeBackground(&bg);
#ifdef LAB_DOCUMENT
    /* The classic checkbox draws its caption with the port foreground.
       Keep the caption paired with the document window's themed surface. */
    if(controls[i].proc==checkBoxProc){
     RGBColor text;
     if(!GetThemeTextColor(1,32,true,&text))RGBForeColor(&text);
    }
#endif
    Draw1Control(controls[i].h);
    LabRestoreBackground(&bg);
   }
   EndUpdate(window);
  }else if(ev.what==activateEvt&&(WindowPtr)ev.message==window){
#if !defined(LAB_PALETTE_FIELD) && !defined(LAB_GROUP_FIELD)
   windowActive=!!(ev.modifiers&activeFlag);
   EditActivate(windowActive);
#ifdef LAB_DOCUMENT
   LabDocumentActivate(windowActive);
#endif
#endif
   LabRefresh();}
  else if(ev.what==kHighLevelEvent)AEProcessAppleEvent(&ev);
  else if(ev.what==mouseDown)mouse(ev.where);
  else if(ev.what==keyDown||ev.what==autoKey){
   int c=ev.message&255;
   if(ev.modifiers&cmdKey){
    if(ev.what==keyDown){if(c=='w')done=LabMayClose(1);else{prepareEdit();choice(MenuKey(c));}}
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
#ifdef LAB_PALETTE
 while(viewCount)DisposeWindow(views[--viewCount]->window);
#endif
 EditEnd();DisposeWindow(window);
 if(registered)UnregisterAppearanceClient();
}

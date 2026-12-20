/* Included only by LabKit clients linked with the classic WindowsLib.
   The Toolbox owns stacking. Each view reads its document at paint time. */
extern pascal LONGINT CreateNewWindow(UInt32,UInt32,const Rect *,WindowPtr *);
enum { FloatingClass=5, CloseAttribute=1, WindowMenu=131 };
static MenuHandle paletteMenu;
static LabPalette *views[4];
static int viewCount;

/* Only persist explicit user actions. An unavailable Preferences folder
   or a file with another owner or format leaves this session in memory. */
typedef struct {
 OSType signature;
 short width,height,x,y,visible;
} PalettePrefs;

static int palettePrefs(LabPalette *p,PalettePrefs *settings,int write){
 FSSpec f;FInfo info;short vol,ref;LONGINT dir;
 Str255 name;LabPString(name,p->prefs);
 if(FindFolder(-32768,kPreferencesFolderType,write,&vol,&dir))return 0;
 OSErr e=FSMakeFSSpec(vol,dir,name,&f);
 LONGINT count=sizeof *settings;
 if(e==fnfErr&&write){
  if(FSpCreate(&f,p->creator,'pref',smSystemScript))return 0;
 }else{
  PalettePrefs saved;LONGINT length;
  if(e||FSpGetFInfo(&f,&info)||info.fdCreator!=p->creator||info.fdType!='pref')return 0;
  if(FSpOpenDF(&f,fsRdPerm,&ref))return 0;
  int ok=!GetEOF(ref,&length)&&length==count&&!FSRead(ref,&count,&saved)&&
         count==sizeof saved&&saved.signature=='Ins1'&&(saved.visible==0||saved.visible==1);
  FSClose(ref);
  if(!ok)return 0;
  if(!write){*settings=saved;return 1;}
 }
 if(FSpOpenDF(&f,fsWrPerm,&ref))return 0;
 e=FSWrite(ref,&count,settings);
 return !FSClose(ref)&&!e&&count==sizeof *settings;
}

static void rememberView(LabPalette *p){
 Point pos={0,0};Rect r=qd.screenBits.bounds;
 SetPort(p->window);LocalToGlobal(&pos);SetPort(window);
 PalettePrefs saved={'Ins1',r.right,r.bottom,pos.h,pos.v,p->visible};
 palettePrefs(p,&saved,1);
}

void LabPaletteRefresh(LabPalette *p){
 if(!p->visible)return;
 SetPort(p->window);InvalRect(&p->bounds);SetPort(window);
}

static void showView(LabPalette *p,int visible){
 char label[64];Str255 title;
 p->visible=visible;
 if(visible){ShowWindow(p->window);BringToFront(p->window);}
 else HideWindow(p->window);
 sprintf(label,"%s %s",visible?"Hide":"Show",p->title);
 LabPString(title,label);SetMenuItemText(paletteMenu,p->item,title);
 LabPaletteRefresh(p);
}

static void toggleView(LabPalette *p){
 showView(p,!p->visible);rememberView(p);
}

void LabPaletteShow(LabPalette *p){
 if(!p->window)return;
 if(!p->visible)toggleView(p);
 else BringToFront(p->window);
}

static void fitView(Rect *r,int x,int y,int w,int h){
 Rect screen=qd.screenBits.bounds;
 if(x<8)x=8;
 if(x>screen.right-w-8)x=screen.right-w-8;
 if(y<48)y=48;
 if(y>screen.bottom-h-24)y=screen.bottom-h-24;
 SetRect(r,x,y,x+w,y+h);
}

int LabPaletteOpen(LabPalette *p,const char *name,char key,const char *prefs,
 OSType creator,int x,int y,int w,int h,int visible,void (*paint)(void)){
 Rect screen=qd.screenBits.bounds,r;
 PalettePrefs saved;
 Str255 title;
 if(viewCount>=4||p->window||strlen(name)>48||strlen(prefs)>31)return 0;
 if(!paletteMenu){
  LabPString(title,"Window");paletteMenu=NewMenu(WindowMenu,title);
  if(!paletteMenu)return 0;
  InsertMenu(paletteMenu,0);DrawMenuBar();
 }
 p->prefs=prefs;p->creator=creator;p->title=name;p->paint=paint;
 if(palettePrefs(p,&saved,0)){
  visible=saved.visible;
  if(saved.width==screen.right&&saved.height==screen.bottom){x=saved.x;y=saved.y;}
 }
 fitView(&r,x,y,w,h);
 SetRect(&p->bounds,0,0,w,h);
 if(CreateNewWindow(FloatingClass,CloseAttribute,&r,&p->window)||!p->window)return 0;
 LabPString(title,name);SetWTitle(p->window,title);
 views[viewCount++]=p;p->item=viewCount;
 char item[]="View/X";item[5]=key;LabPString(title,item);AppendMenu(paletteMenu,title);
 showView(p,visible);SetPort(window);return 1;
}

static int paletteEvent(EventRecord *ev){
 if(ev->what==activateEvt&&(WindowPtr)ev->message==window&&(ev->modifiers&activeFlag)){
  /* Finder can return the document above an overlapping inspector. */
  for(int i=0;i<viewCount;i++)if(views[i]->visible)BringToFront(views[i]->window);
 }
 if(ev->what!=updateEvt&&ev->what!=mouseDown)return 0;
 WindowPtr hit=(WindowPtr)ev->message;
 short part=ev->what==mouseDown?FindWindow(ev->where,&hit):0;
 for(int i=0;i<viewCount;i++){
  LabPalette *p=views[i];
  if(hit!=p->window)continue;
  if(ev->what==updateEvt){
   SetPort(hit);BeginUpdate(hit);p->paint();EndUpdate(hit);SetPort(window);
  }else if(part==inGoAway){
   if(TrackGoAway(hit,ev->where))toggleView(p);
  }else{
   BringToFront(hit);
   if(part==inContent&&p->click){
    Point local=ev->where;
    SetPort(hit);GlobalToLocal(&local);SetPort(window);
    p->click(local);
   }
   if(part==inDrag){
    Rect r=qd.screenBits.bounds;r.top+=22;
    DragWindow(hit,ev->where,&r);
    Point pos={0,0};SetPort(hit);LocalToGlobal(&pos);SetPort(window);
    fitView(&r,pos.h,pos.v,p->bounds.right,p->bounds.bottom);
    if(pos.h!=r.left||pos.v!=r.top)MoveWindow(hit,r.left,r.top,false);
    rememberView(p);
   }
  }
  return 1;
 }
 return 0;
}

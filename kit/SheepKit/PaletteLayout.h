/* Private to Palettes.inc. Callers supply the desktop and default layout. */
typedef struct {
 OSType signature;
 short width,height,x,y,visible;
} PalettePrefs;

static int validPalettePrefs(const PalettePrefs *saved){
 return saved->signature=='Ins1'&&(saved->visible==0||saved->visible==1);
}

static void fitView(Rect screen,Rect *r,int x,int y,int w,int h){
 if(x<8)x=8;
 if(x>screen.right-w-8)x=screen.right-w-8;
 if(y<48)y=48;
 if(y>screen.bottom-h-24)y=screen.bottom-h-24;
 SetRect(r,x,y,x+w,y+h);
}

/* An explicit Show or Hide survives a display change. Only reuse the
   saved position on a desktop with matching dimensions. */
static int restoreView(Rect screen,Rect *r,int x,int y,int w,int h,int visible,
                       const PalettePrefs *saved){
 if(saved){
  visible=saved->visible;
  if(saved->width==screen.right&&saved->height==screen.bottom){
   x=saved->x;y=saved->y;
  }
 }
 fitView(screen,r,x,y,w,h);
 return visible;
}

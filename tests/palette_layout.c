#include <assert.h>
#include <stddef.h>
#include <stdint.h>

typedef uint32_t OSType;
typedef struct {short top,left,bottom,right;} Rect;
static void SetRect(Rect *r,int left,int top,int right,int bottom){
 *r=(Rect){top,left,bottom,right};
}
#include "../kit/SheepKit/PaletteLayout.h"

static void check(Rect screen,int initial,const PalettePrefs *prefs,int visible,int x,int y){
 Rect r;
 assert(restoreView(screen,&r,24,80,248,254,initial,prefs)==visible);
 assert(r.left==x&&r.top==y&&r.right==x+248&&r.bottom==y+254);
}

int main(void){
 Rect small={0,0,480,640},wide={0,0,768,1024};
 PalettePrefs saved={'Ins1',640,480,200,112,1};
 check(small,0,NULL,0,24,80);
 check(wide,1,NULL,1,24,80);
 assert(validPalettePrefs(&saved));
 check(small,0,&saved,1,200,112);
 saved.visible=0;
 assert(validPalettePrefs(&saved));
 check(wide,1,&saved,0,24,80);
 check(small,1,&saved,0,200,112);

 /* Either dimension changing resets both coordinates, preserving Show. */
 saved.visible=1;
 saved.width=1024;
 check(small,0,&saved,1,24,80);
 saved.width=640;saved.height=768;
 check(small,0,&saved,1,24,80);
 saved.height=480;
 saved.x=-100;saved.y=0;
 check(small,0,&saved,1,8,48);
 saved.x=639;saved.y=479;
 check(small,0,&saved,1,384,202);

 saved.visible=2;
 assert(!validPalettePrefs(&saved));
 saved.visible=-1;
 assert(!validPalettePrefs(&saved));
 saved.visible=1;saved.signature='Ins2';
 assert(!validPalettePrefs(&saved));
}

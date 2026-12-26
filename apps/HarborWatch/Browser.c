/* A tiny standalone WebAssembly front end for a browser playtest.
   The renderer and all commands are the same as in the PowerPC build. */
#include "Watch.h"
extern void fill(int,int,int,int,unsigned);
extern void say(int,int,int,int,unsigned,const char *);
static unsigned surfaceColor(void){return 0xdddddd;}
static unsigned textColor(void){return 0x142c42;}
#include "Chart.h"
#include "Panel.h"
void *memcpy(void *dst,const void *src,unsigned long n){
    unsigned char *d=dst;const unsigned char *s=src;
    while(n--)*d++=*s++;
    return dst;
}
void *memset(void *dst,int c,unsigned long n){
    unsigned char *d=dst;
    while(n--)*d++=c;
    return dst;
}
#define EXPORT __attribute__((visibility("default")))
EXPORT void initGame(unsigned seed){makeShot();start(seed);}
EXPORT void playCommand(int id,unsigned seed){act(id,seed);}
EXPORT void keyGame(int key,unsigned seed){keyPress(key,seed);}
EXPORT void tap(int x,int y){point(x,y);}
EXPORT void hover(int x,int y){aim(x,y);}
EXPORT int render(void){paintGame();return flash;}
EXPORT int canPlay(int id){return enabled(id);}
EXPORT const char *primary(void){return advanceText();}
EXPORT const char *statusText(void){return notice;}
EXPORT unsigned fired(void){return shotNumber;}
EXPORT void stepShot(unsigned ticks){if(flash)animateShot(ticks);}
EXPORT int silent(void){return shotMuted;}
EXPORT const char *soundLabel(void){return soundText();}
EXPORT const short *samples(void){return shotPCM;}
EXPORT int frameCount(void){return ShotFrames;}
EXPORT int sampleRate(void){return ShotRate;}

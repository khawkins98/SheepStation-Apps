/* A tiny standalone WebAssembly front end for a browser playtest.
   The renderer and all commands are the same as in the PowerPC build. */
#include "Watch.h"
extern void fill(int,int,int,int,unsigned);
extern void say(int,int,int,int,unsigned,const char *);
extern void blitChartBuf(int,int,int,int);
static unsigned surfaceColor(void){return 0xdddddd;}
static unsigned textColor(void){return 0x142c42;}
static void flushChart(void);
#include "Chart.h"
#include "Panel.h"
static unsigned char chartRGBA[BH*BW*4];
static void flushChart(void){
    unsigned char *d=chartRGBA;
    for(int y=0;y<BH;y++){
        for(int x=0;x<BW;x++){
            unsigned c=chartRGB[y][x];
            d[0]=(unsigned char)(c>>16);
            d[1]=(unsigned char)(c>>8);
            d[2]=(unsigned char)c;
            d[3]=255;
            d+=4;
        }
    }
    blitChartBuf(X0,Y0,BW,BH);
}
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
EXPORT void initGame(unsigned seed){makeSounds();start(seed);}
EXPORT void playCommand(int id,unsigned seed){act(id,seed);}
EXPORT void keyGame(int key,unsigned seed){keyPress(key,seed);}
EXPORT void tap(int x,int y){point(x,y);}
EXPORT void hover(int x,int y){aim(x,y);}
EXPORT int rock(unsigned tick){seaClock=tick;return !flash&&!overlay&&game.phase<Report;}
EXPORT int render(void){paintGame();return flash;}
EXPORT int readyToLaunch(void){return launchReady();}
EXPORT int canPlay(int id){return enabled(id);}
EXPORT const char *primary(void){return advanceText();}
EXPORT const char *statusText(void){return liveNotice();}
EXPORT unsigned sequence(void){return effectNumber;}
EXPORT void stepEffect(unsigned ticks){if(flash)animateEffect(ticks);}
EXPORT int kind(void){return effect;}
EXPORT int silent(void){return soundMuted;}
EXPORT const char *soundLabel(void){return soundText();}
EXPORT const short *samples(void){return clips[effect].pcm;}
EXPORT int frameCount(void){return clips[effect].frames;}
EXPORT int sampleRate(void){return ShotRate;}
EXPORT const unsigned char *chartPixels(void){return chartRGBA;}

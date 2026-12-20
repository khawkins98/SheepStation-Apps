#include <assert.h>
#include "../apps/SheepMonitor/History.h"
int main(void){
 History h={0};
 MonitorID a={1,7},b={2,7};
 Reading *last=&h.readings[HistorySlots-1];
 observe(&h,a,3,UINT32_MAX-29);
 observe(&h,a,10,30);
 assert(last->ticks==7&&last->elapsed==60);
 observe(&h,a,11,30);
 assert(last->ticks==7);
 observe(&h,a,11,90);
 assert(last->ticks==1&&last[-1].ticks==7);
 observe(&h,b,100,150);
 assert(!last->elapsed&&!last[-1].elapsed);
 observe(&h,b,100,210);
 assert(last->elapsed==60&&!last->ticks);
 observe(&h,b,1,270);
 assert(!last->elapsed);
 observe(&h,b,88,421);
 assert(!last->elapsed);
 for(int i=1;i<=40;i++)observe(&h,b,88+i,421+60*i);
 assert(h.readings[0].ticks==1&&last->ticks==1);
}

#include <assert.h>
#include "../apps/SheepFetch/Rate.h"
int main(void){
 Rate r={0};
 assert(!rateSample(&r,500));
 uint32_t start=UINT32_MAX-10;
 rateBegin(&r,start);
 rateReceive(&r,start+5,8192);
 rateReceive(&r,start+6,8192);
 rateBegin(&r,start+7);
 rateReceive(&r,start+8,8192);
 assert(!rateSample(&r,start+14));
 assert(rateSample(&r,start+15)&&r.samples[39]==64);
 assert(rateSample(&r,start+45)&&r.samples[37]==64&&!r.samples[39]);
 assert(!waitingForData(&r,start+127)&&waitingForData(&r,start+128));
 rateReceive(&r,start+129,16384);
 assert(!waitingForData(&r,start+129));
 assert(rateSample(&r,start+135)&&r.samples[39]==5);
 assert(rateSample(&r,start+900));
 for(int i=0;i<RateSlots;i++)assert(!r.samples[i]);
}

#pragma once
#include <stdint.h>
#include <string.h>

/* One session timeline across retries and row changes. Accumulate received
   payload even on unsuccessful attempts. Local reads never enter the meter. */
enum { RateSlots=40, RateTicks=15 };
typedef struct {
 uint32_t samples[RateSlots],tick,previous,progress;
 uint64_t pending;
 int started;
} Rate;

static void rateBegin(Rate *r,uint32_t now){
 if(!r->started){r->started=1;r->tick=now;}
 r->progress=now;r->previous=0;
}

static void rateReceive(Rate *r,uint32_t now,uint32_t bytes){
 if(bytes!=r->previous){
  r->pending+=bytes-r->previous;
  r->progress=now;r->previous=bytes;
 }
}

static int rateSample(Rate *r,uint32_t now){
 uint32_t elapsed=now-r->tick;
 if(!r->started||elapsed<RateTicks)return 0;
 /* After a long drag or suspend the previous sample must age out. Use
    elapsed guest ticks, never assume that the event loop ran on time. */
 unsigned skip=elapsed/RateTicks;
 if(skip>RateSlots)skip=RateSlots;
 memmove(r->samples,r->samples+skip,(RateSlots-skip)*sizeof(uint32_t));
 memset(r->samples+RateSlots-skip,0,skip*sizeof(uint32_t));
 r->samples[RateSlots-1]=(uint32_t)(r->pending*60/elapsed/1024);
 r->pending=0;r->tick=now;
 return 1;
}

static int waitingForData(const Rate *r,uint32_t now){
 return now-r->progress>=120;
}

#pragma once
#include <stdint.h>
#include <string.h>

/* Process Manager names can repeat and list indices change on every sort. */
typedef struct { uint32_t high,low; } MonitorID;
static int sameID(MonitorID a,MonitorID b){return a.high==b.high&&a.low==b.low;}

enum { HistorySlots=32 };
typedef struct {
 uint32_t ticks,elapsed;
} Reading;
typedef struct {
 MonitorID owner;
 Reading readings[HistorySlots];
 uint32_t active,stamp;
 int valid;
} History;

static void observe(History *h,MonitorID owner,uint32_t active,uint32_t stamp){
 uint32_t elapsed=stamp-h->stamp;
 /* Do not draw a pause, long modal dialog or reset counter as a spike.
    Unsigned elapsed time also handles TickCount wrapping. */
 if(!h->valid||!sameID(owner,h->owner)||elapsed>150||active<h->active){
  memset(h,0,sizeof *h);
  h->owner=owner;h->valid=1;
 }else{
  if(!elapsed)return;
  memmove(h->readings,h->readings+1,(HistorySlots-1)*sizeof(Reading));
  h->readings[HistorySlots-1]=(Reading){active-h->active,elapsed};
 }
 h->active=active;h->stamp=stamp;
}

#ifndef SHEEP_USAGE_H
#define SHEEP_USAGE_H
#include <string.h>
#include <stdio.h>
#include <stdint.h>

/* The root consumes one slot. Each step charges even failed catalog calls,
   so a long tail of empty folders still yields to the event loop. */
enum { UsageLimit=32768, UsageDepth=64 };
typedef unsigned long long UsageBytes;
typedef struct {
 long id;
 int parent,dir;
 char name[64];
 uint32_t modified;
 UsageBytes d,r;
 int unknown;
 int x,y,w,h; /* SheepDisk's cached tile bounds */
} UsageNode;
typedef struct { int node,next; } UsageFrame;
typedef struct {
 UsageNode items[UsageLimit];
 UsageFrame path[UsageDepth];
 int count,level,skipped,unknown,largest;
 uint32_t volumeDate,folderDate;
 char disk[64];
 short volume;
 const char *state; /* NULL while active */
} Usage;
typedef int (*UsageRead)(short,long,int,UsageNode *);

static void usageStart(Usage *s,short volume,long folder,const char *name){
 memset(s,0,sizeof *s);
 s->volume=volume;s->count=1;s->path[0].next=1;
 s->items[0].id=folder;s->items[0].dir=1;
 snprintf(s->items[0].name,64,"%.63s",name);
}
static void usageStop(Usage *s){
 if(!s->state)s->state="Cancelled";
}
static void usageStep(Usage *s,UsageRead readItem,int budget){
 while(!s->state&&budget-->0){
  UsageFrame *frame=&s->path[s->level];
  UsageNode item={0};
  int parent=frame->node;
  int result=readItem(s->volume,s->items[parent].id,frame->next++,&item);
  if(result<=0){
   if(result<0)s->skipped++;
   if(s->level)s->level--;
   else s->state=(s->skipped||s->unknown)?"Partial":"Complete";
   continue;
  }
  if(s->count==UsageLimit){s->state="Partial (limit)";break;}
  int i=s->count++;
  item.parent=parent;
  s->items[i]=item;
  if(item.dir){
   if(s->level+1==UsageDepth){s->skipped++;continue;}
   s->path[++s->level]=(UsageFrame){i,1};
   continue;
  }
  s->unknown+=item.unknown;
  UsageNode *big=&s->items[s->largest];
  if(!item.unknown&&(!s->largest||item.d+item.r>big->d+big->r))s->largest=i;
  for(int j=0;j<=s->level;j++){
   UsageNode *p=&s->items[s->path[j].node];
   p->d+=item.d;p->r+=item.r;p->unknown+=item.unknown;
  }
 }
}
/* Classic File Manager can clamp HFS+ lengths. Count an uncertain file
   once and keep each independently known fork in the subtotal. */
static void usageLengths(UsageNode *item,int32_t d,int32_t r){
 if(d<0||d==INT32_MAX)item->unknown=1;else item->d=d;
 if(r<0||r==INT32_MAX)item->unknown=1;else item->r=r;
}
static void usageNumber(UsageBytes v,char *out){
 char temp[24];int n=0;
 do{temp[n++]='0'+v%10;v/=10;}while(v);
 while(n)*out++=temp[--n];
 *out=0;
}
static void usageText(const Usage *s,char *out,size_t cap){
 char data[24],resource[24],total[24];
 usageNumber(s->items[0].d,data);usageNumber(s->items[0].r,resource);
 usageNumber(s->items[0].d+s->items[0].r,total);
 snprintf(out,cap,"%s / %d entries / %d skipped / %d unknown\rData %s  Resource %s  Logical bytes %s",
          s->state?s->state:"Scanning",s->count-1,s->skipped,s->unknown,data,resource,total);
}
#endif

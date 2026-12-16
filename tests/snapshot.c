#include "Snapshot.h"
#include <assert.h>

static Usage initial,loaded,current;
static Comparison diff;
static unsigned char data[SnapshotMax];
static void sample(Usage *s){
 usageStart(s,7,10,"Project");
 strcpy(s->disk,"Workbench");s->folderDate=15;s->volumeDate=25;
 s->items[1]=(UsageNode){.id=11,.dir=1,.name="Images"};
 s->items[2]=(UsageNode){.id=12,.parent=1,.name="Swatch",.r=65536,.d=10};
 s->items[3]=(UsageNode){.id=13,.name="Read me",.d=4};
 s->items[4]=(UsageNode){.id=14,.name="Swatch",.d=12};
 s->count=5;s->state="Complete";
}
int main(void){
 sample(&initial);
 size_t n=packUsage(&initial,data);
 assert(n&&unpackUsage(&loaded,data,n));
 assert(loaded.items[0].d==26&&loaded.items[1].r==65536&&loaded.largest==2);
 assert(compareUsage(&initial,&loaded,&diff)&&!diff.count);
 current=loaded;
 current.items[2].r+=128;
 current.items[3].id=20;
 current.items[4].parent=1;strcpy(current.items[4].name,"Ink");
 assert(compareUsage(&loaded,&current,&diff));
 assert(diff.count==4&&diff.changed==2&&diff.added==1&&diff.removed==1);
 assert(diff.rows[0].flags==Resized&&diff.rows[2].flags==Moved);
 current=loaded;current.items[2].modified++;
 assert(compareUsage(&loaded,&current,&diff)&&diff.rows[0].flags==Touched);
 current.volumeDate++;
 assert(!compareUsage(&loaded,&current,&diff));
 current=loaded;current.state="Cancelled";
 assert(!packUsage(&current,data)&&!compareUsage(&loaded,&current,&diff));
 current=loaded;current.items[4].id=11;
 assert(!packUsage(&current,data));
 for(size_t i=0;i<n;i++)assert(!unpackUsage(&loaded,data,i));
 data[10]^=1;assert(!unpackUsage(&loaded,data,n));
 sample(&initial);initial.items[2].parent=2;
 n=packUsage(&initial,data);assert(n&&!unpackUsage(&loaded,data,n));
 sample(&initial);
 for(int i=5;i<UsageLimit;i++)
  initial.items[i]=(UsageNode){.id=100+i,.name="Item",.d=1000000};
 initial.count=UsageLimit;
 n=packUsage(&initial,data);assert(n&&unpackUsage(&loaded,data,n));
 assert(loaded.items[0].d==26ULL+(UsageLimit-5)*1000000ULL);
 assert(compareUsage(&initial,&loaded,&diff)&&!diff.count);
 puts("Snapshot integrity, identity, moves, fork deltas and full-capacity round trip passed");
}

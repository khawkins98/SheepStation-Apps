#include "Usage.h"
#include <assert.h>

static Usage scan;
static int files,depth,errors,calls;
static int readFixture(short vol,long parent,int index,UsageNode *item){
 assert(vol==7);
 calls++;
 if(parent<depth){
  if(index!=1)return 0;
  item->id=parent+1;item->dir=1;
  return 1;
 }
 if(index>files)return errors?-1:0;
 usageLengths(item,errors?INT32_MAX:10000000,index);
 return 1;
}
static void run(int n,int levels,int bad){
 files=n;depth=levels;errors=bad;
 usageStart(&scan,7,0,"Test");
 while(!scan.state){
  calls=0;
  usageStep(&scan,readFixture,8);
  assert(calls>0&&calls<=8);
 }
}
int main(void){
 run(500,10,0);
 assert(!strcmp(scan.state,"Complete")&&scan.count==511);
 assert(scan.items[0].d==5000000000ULL&&scan.items[0].r==125250);
 assert(scan.largest==510);
 char text[192];usageText(&scan,text,sizeof text);
 assert(strstr(text,"Logical bytes 5000125250"));
 run(UsageLimit-1,0,0);assert(!strcmp(scan.state,"Complete"));
 run(UsageLimit,0,0);assert(!strcmp(scan.state,"Partial (limit)"));
 run(1,UsageDepth,0);assert(scan.skipped==1&&!strcmp(scan.state,"Partial"));
 run(1,10,1);
 assert(scan.unknown==1&&scan.skipped==1&&scan.items[0].r==1&&!scan.items[0].d);
 assert(!strcmp(scan.state,"Partial"));
 usageStart(&scan,7,0,"Retry");usageStep(&scan,readFixture,3);
 usageStop(&scan);usageStep(&scan,readFixture,10);
 assert(!strcmp(scan.state,"Cancelled")&&scan.count==4);
 run(0,0,0);assert(scan.count==1&&!scan.largest&&!strcmp(scan.state,"Complete"));
 puts("Usage passed batch, totals, limits, errors, cancellation and retry checks");
}

#include <assert.h>
#include <string.h>
typedef struct {
 struct { unsigned highLongOfPSN,lowLongOfPSN; } psn;
 char name[256];
 unsigned long size,free,active,signature;
} Row;
static Row rows[4];
static int count=3,top,Page=2,W=624,H=407;
static unsigned dirty;
static void LabRefresh(void){dirty=16;}
static void LabInvalidate(int x,int y,int w,int h){
 assert(x>=0 && y>=0 && w>0 && h>0 && x+w<=W && y+h<=H);
 if(y==44)dirty|=4;
 else if(y==96+Page*23)dirty|=8;
 else {assert(h==23 && (y==96 || y==119));dirty|=y==96?1:2;}
}
#include "../apps/SheepMonitor/Changes.h"
static void check(unsigned expected){
 Row old[2]={{{1,1},"A",2,1,1,0},{{1,2},"B",2,1,1,0}};
 dirty=0;
 refreshReadings(old,2,4);
 assert(dirty==expected);
}
int main(void){
 rows[0]=(Row){{1,1},"A",2,1,1,0};
 rows[1]=(Row){{1,2},"B",2,1,1,0};
 rows[2].size=4;
 check(12);
 rows[0].active++;check(13);rows[0].active--;
 rows[1].free++;check(14);rows[1].free--;
 rows[1].psn.highLongOfPSN++;check(14);rows[1].psn.highLongOfPSN--;
 rows[2].size++;check(16);rows[2].size--;
 Row temp=rows[0];rows[0]=rows[1];rows[1]=temp;check(15);
 count=1;rows[0].size=4;check(15);
 count=0;check(16);
 return 0;
}

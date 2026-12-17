#include <assert.h>
#include "../apps/SheepPkg/Verification.h"
#include "../apps/SheepPkg/PackageSelection.h"
int main(void){
 PackageSelection view={0};
 selectPackage(&view,6);
 assert(view.row==6&&view.top==5);
 strcpy(view.digest,"old file");
 selectPackage(&view,0);
 assert(view.row==0&&view.top==0&&!view.digest[0]);
 strcpy(view.digest,"same position, different catalog");
 selectPackage(&view,0);
 assert(!view.digest[0]);
 for(int width=624;width<=714;width+=90){
  assert(packageHit(20,RowsY-1,width,0,6)==-1);
  assert(packageHit(20,PagerY-1,width,0,6)==4);
  assert(packageHit(20,PagerY,width,0,6)==-1);
  assert(packageHit(width-30,PagerY,width,0,6)==5);
  assert(packageHit(20,RowsY,width,5,6)==5);
  assert(packageHit(20,RowsY+RowHeight,width,5,6)==-1);
  assert(packageHit(20,PagerY,width,5,6)==0);
  assert(packageHit(width-30,PagerY,width,5,6)==-1);
  assert(packageHit(width-30,PagerY,width,0,5)==-1);
 }

 Verification row={0},other={0};
 unsigned char first[32]={1},replacement[32]={1};
 replacement[31]=2;
 assert(matchesPackage(&row,first));
 rememberPackage(&row,first);
 assert(matchesPackage(&row,first));
 assert(!matchesPackage(&row,replacement));
 assert(matchesPackage(&other,replacement));
 rememberPackage(&row,replacement);
 assert(matchesPackage(&row,replacement));
 assert(!matchesPackage(&row,first));
 return 0;
}

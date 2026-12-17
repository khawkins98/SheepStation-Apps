#include <assert.h>
#include "../apps/SheepDisk/ChangePage.h"
#include "../apps/SheepPkg/Verification.h"
#include "../apps/SheepPkg/PackageSelection.h"
#include "../kit/SheepKit/PackagePages.h"

static void checkPage(ListPage p){
 int n=p.rows,prev=p.barX,next=pageNextX(p),y=p.barY;
 assert(p.y+n*p.height<=y);
 assert(pageHit(p,p.x,p.y-1,0,n)==-1);
 assert(pageHit(p,p.x,p.y,0,0)==-1);
 assert(pageHit(p,p.x,p.y,1,n)==-1);
 for(int count=1;count<=128;count++){
  for(int row=0;row<count;row++){
   int first=pageStart(p,row),top=pageRowY(p,row);
   assert(pageHit(p,p.x,top,first,count)==row);
   assert(pageHit(p,p.x+p.width-1,top+p.height-1,first,count)==row);
   assert(pageHit(p,p.x+p.width,top,first,count)==-1);
   assert(pageHit(p,p.x-1,top,first,count)==-1);
   if(row+1==count && count%n)assert(pageHit(p,p.x,top+p.height,first,count)==-1);
   assert(pageHit(p,prev,y,first,count)==(first?first-n:-1));
   assert(pageHit(p,next,y,first,count)==(first+n<count?first+n:-1));
  }
 }
 assert(pageHit(p,prev+PageButtonWidth-1,y,n,n+1)==0);
 assert(pageHit(p,prev+PageButtonWidth,y,n,n+1)==-1);
 assert(pageHit(p,next-1,y,0,n+1)==-1);
 assert(pageHit(p,next+PageButtonWidth-1,y+PageButtonHeight-1,0,n+1)==n);
 assert(pageHit(p,next+PageButtonWidth,y,0,n+1)==-1);
 assert(pageHit(p,next,y+PageButtonHeight,0,n+1)==-1);
}

int main(void){
 PackageSelection view={0};
 selectPackage(&view,6);
 assert(view.row==6&&pageStart(manualPage(624),view.row)==5);
 strcpy(view.digest,"old file");
 selectPackage(&view,0);
 assert(view.row==0&&pageStart(manualPage(624),view.row)==0&&!view.digest[0]);
 strcpy(view.digest,"same position, different catalog");
 selectPackage(&view,0);
 assert(!view.digest[0]);
 checkPage(manualPage(624));
 checkPage(manualPage(714));
 checkPage(changeLayout(624,408));
 checkPage(changeLayout(714,496));
 checkPage(managedPage);
 checkPage(discoverPage);
 /* Discover's Next starts at x=131. The managed buttons end before y=237. */
 assert(pageHit(discoverPage,131,318,0,6)==5);
 assert(pageHit(managedPage,281,237,0,5)==-1);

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

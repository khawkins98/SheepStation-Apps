#include <assert.h>
#include "../apps/SheepPkg/Verification.h"
int main(void){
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

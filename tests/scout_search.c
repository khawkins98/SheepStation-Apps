#include <assert.h>
#include "../apps/Scout/Search.h"
int main(void){
    Search a={{'S','c','S','1'},3,1,"lunar"},b=a;
    assert(sizeof a==38&&sameSearch(&a,&b));
    b.channel=2;assert(!sameSearch(&a,&b));
    b=a;b.both=0;assert(!sameSearch(&a,&b));
    b=a;b.name[0]=0;assert(validSearch(&b)&&!sameSearch(&a,&b));
    b=a;b.both=2;assert(!validSearch(&b));
    b=a;b.channel=4;assert(!validSearch(&b));
    b=a;b.signature[3]='2';assert(!validSearch(&b));
    b=a;b.name[0]='\r';assert(!validSearch(&b));
    memset(a.name,'x',sizeof a.name);assert(!validSearch(&a));
    a.name[31]=0;assert(validSearch(&a));
}

#include <assert.h>
#include <string.h>
typedef struct {short vol;long id;} Folder;
typedef struct {unsigned char head[96],hash[32];} RecordV1;
#include "../apps/TimeCapsule/Recovery.h"

int main(void){
 Recovery shown={.location={1,42},.entries=3,.stage=2};
 Recovery now=shown;
 assert(sameRecovery(&shown,&now));
 now.receipt.hash[31]++;
 assert(!sameRecovery(&shown,&now));
 now=shown;now.stage=1;
 assert(!sameRecovery(&shown,&now));
 now=shown;now.entries++;
 assert(!sameRecovery(&shown,&now));
 now=shown;now.location.id++;
 assert(!sameRecovery(&shown,&now));
 now=shown;now.location.vol++;
 assert(!sameRecovery(&shown,&now));
 now=shown;now.stage=0;
 assert(!sameRecovery(&now,&now));
}

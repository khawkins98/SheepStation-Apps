#pragma once

/* Recover is a confirmation of the displayed operation. A fresh scan can
   find a different valid release or a different next journal slot. */
typedef struct {
 Folder location;
 int entries,stage;
 RecordV1 receipt;
} Recovery;

static int sameRecovery(const Recovery *shown,const Recovery *now){
 return shown->stage && shown->stage==now->stage &&
        shown->location.vol==now->location.vol && shown->location.id==now->location.id &&
        shown->entries==now->entries &&
        !memcmp(&shown->receipt,&now->receipt,sizeof shown->receipt);
}

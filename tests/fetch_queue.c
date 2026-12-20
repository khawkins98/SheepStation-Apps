#include <assert.h>
#include "../apps/SheepFetch/Queue.h"

int main(void){
 TransferRow rows[32]={0};
 assert(nextWaiting(rows,0,0)==-1);
 assert(nextWaiting(rows,1,0)==-1);
 assert(nextWaiting(rows,32,31)==0);
 beginAttempt(rows,0);
 rows->bytes=17;
 recordAttempt(rows,QStopped,"Canceled");
 assert(retryAction(rows,0)&&!retryAction(rows,1));
 assert(nextWaiting(rows,32,31)==1);
 assert(nextWaiting(rows,2,1)==-1);
 beginAttempt(rows,0);
 assert(rows->bytes==0&&!rows->message[0]&&rows->previous==QStopped);
 strcpy(rows->actual,"matching digest");
 recordAttempt(rows,QFailed,"Rename failed");
 assert(rows->outcome==QFailed&&!retryAction(rows,0));
 beginAttempt(rows,1);
 assert(!rows->actual[0]&&!retryAction(rows,0));
 recordAttempt(rows,QVerified,"Verified");
 assert(rows->outcome==QVerified&&rows->attempts==3);
 assert(rows->previous==QFailed&&!rows->previousLocal);
 beginAttempt(rows+1,0);
 recordAttempt(rows+1,QSaved,"Saved");
 assert(rows[1].outcome==QSaved&&!strcmp(rows->message,"Verified"));
 beginAttempt(rows+1,0);
 recordAttempt(rows+1,QExists,"Verify the existing copy");
 assert(rows[1].previous==QSaved&&!retryAction(rows+1,0));
 beginAttempt(rows+1,1);
 recordAttempt(rows+1,QVerified,"Verified");
 assert(rows[1].previous==QExists&&rows[1].local);
 Outcome errors[]={QMissing,QLength,QDigest,QTimeout};
 for(int i=0;i<4;i++){
  beginAttempt(rows,0);
  recordAttempt(rows,errors[i],"Failed");
  assert(retryAction(rows,0)==(errors[i]==QTimeout));
 }
 return 0;
}

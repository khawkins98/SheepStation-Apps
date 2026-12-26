#include <assert.h>
#include "../kit/SheepKit/FetchList.h"
typedef struct {short vol;long id;} Folder;
#include "../apps/SheepFetch/Queue.h"

int main(void){
 /* Reject a valid prefix followed by an incomplete row. */
 FetchProblem issue;
 FetchItem pending[FetchMax];
 char invalid[]="Other.txt\t9\tf10175e7bcf98839e39f7ab4eeae9832d039bb39edd22b5b4adbb5e652c06059"
                "\thttps://example.invalid/Note.txt\rMissing fields\r";
 char valid[sizeof invalid];
 strcpy(valid,invalid);
 assert(parseList(pending,valid,strchr(valid,'\r')-valid,0,&issue)==1);
 assert(!strcmp(pending[0].name,"Other.txt"));
 assert(parseList(pending,invalid,sizeof invalid-1,0,&issue)<0);
 assert(issue.line==2&&strstr(issue.reason,"tabs"));
 char count[]="# header\r\n\r\nFile\t0\tx\turl";
 assert(parseList(pending,count,sizeof count-1,0,&issue)<0);
 assert(issue.line==3&&strstr(issue.reason,"byte count"));
 char digest[]="File\t12\tx\turl";
 assert(parseList(pending,digest,sizeof digest-1,0,&issue)<0);
 assert(issue.line==1&&strstr(issue.reason,"SHA-256"));
 char binary[]="# header\nabc\0d";
 assert(parseList(pending,binary,sizeof binary-1,0,&issue)<0);
 assert(issue.line==2&&strstr(issue.reason,"zero"));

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
 Folder current={1,10},same={1,10},replacement={1,11},otherVolume={2,11};
 bindDownloads(rows,2,&current,&same);
 assert(rows[1].outcome==QVerified&&rows[0].outcome==QTimeout);
 strcpy(rows[1].actual,"old digest");
 bindDownloads(rows,2,&current,&replacement);
 beginAttempt(rows,0);
 assert(current.id==11&&rows[0].attempts==1&&rows[0].previous==QWaiting);
 assert(nextWaiting(rows,2,0)==1&&!rows[1].actual[0]&&!rows[1].message[0]);
 recordAttempt(rows,QSaved,"Saved");
 bindDownloads(rows,2,&current,&otherVolume);
 assert(current.vol==2&&rows[0].outcome==QWaiting);
 beginAttempt(rows+1,1);
 recordAttempt(rows+1,QVerified,"Verified");
 bindDownloads(rows,2,&current,NULL);
 assert(!current.id&&rows[1].outcome==QWaiting);
 return 0;
}

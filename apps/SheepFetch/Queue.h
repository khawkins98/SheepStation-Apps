#pragma once
#include <string.h>

/* Results belong to a manifest position and destination, never a leaf name.
   A matching digest alone cannot establish that the rename succeeded. */
typedef enum { QWaiting, QActive, QSaved, QVerified, QStopped, QTimeout, QExists, QMissing, QLength, QDigest, QFailed } Outcome;
typedef struct {
 Outcome outcome,previous;
 int local,previousLocal;
 unsigned long attempts,bytes;
 char actual[65],message[180];
} TransferRow;

static void beginAttempt(TransferRow *row,int local){
 row->previous=row->outcome;
 row->previousLocal=row->local;
 row->attempts++;
 row->local=local;
 row->outcome=QActive;
 row->bytes=0;
 row->actual[0]=row->message[0]=0;
}
static void recordAttempt(TransferRow *row,Outcome outcome,const char *message){
 row->outcome=outcome;
 strcpy(row->message,message);
}
static int retryAction(const TransferRow *row,int local){
 return row->local==local&&(row->outcome==QStopped||row->outcome==QTimeout);
}
/* Selection only. Never wrap to the current item or repeat a failed job. */
static int nextWaiting(const TransferRow *rows,int count,int selected){
 for(int i=1;i<count;i++){
  int next=(selected+i)%count;
  if(rows[next].outcome==QWaiting)return next;
 }
 return -1;
}

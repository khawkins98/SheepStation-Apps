/* Exercise the exact production step with a URL Access memory-delivery double. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
typedef int32_t OSStatus;
typedef int32_t Size;
typedef uint32_t URLState;
enum {kURLDataAvailableState=21,kURLCompletedState=9,kURLTransactionCompleteState=6,
 kURLErrorOccurredState=7,WrongSize=-31701,Timeout=-31702,Network=-31703};
static uint32_t ticks,began,last;
static uint32_t TickCount(void){return ticks;}
static struct {uint32_t size;} items[1];
static struct {uint32_t bytes;} rows[1];
static int sel,file,digest,ref;
static URLState state,actualState;
static Size availability,length;
static unsigned char payload[4]={1,2,3,4};
static void *delivery;
static int buffers,releases,writes,hashed,idles;
static int stateError,errorError,availableError,bufferError,releaseError,writeError;
static int lateError,completeOnRelease,lateStateError,lateAvailableError;
static OSStatus detail;
static void idleDouble(void){idles++;}
static OSStatus stateDouble(int r,URLState *s){(void)r;*s=actualState;return stateError;}
static OSStatus errorDouble(int r,OSStatus *e){(void)r;*e=detail;return errorError;}
static OSStatus availableDouble(int r,Size *s){(void)r;*s=availability;return availableError;}
static OSStatus bufferDouble(int r,void **p,Size *n){(void)r;buffers++;*p=delivery;*n=length;return bufferError;}
static OSStatus releaseDouble(int r,void *p){(void)r;assert(p==delivery);releases++;if(completeOnRelease){actualState=9;availability=0;}if(lateError)detail=-45;if(lateStateError)stateError=-46;if(lateAvailableError)availableError=-47;return releaseError;}
static OSStatus writeExact(int f,void *p,Size n){(void)f;assert(p==payload&&n>0);writes++;return writeError;}
static void digestAdd(int *d,void *p,Size n){(void)d;assert(p==payload&&n>0);hashed++;}
static struct {
 void (*idle)(void);
 OSStatus (*state)(int,URLState*),(*error)(int,OSStatus*),(*available)(int,Size*),
 (*buffer)(int,void**,Size*),(*release)(int,void*);
} client={idleDouble,stateDouble,errorDouble,availableDouble,bufferDouble,releaseDouble};
#include "../apps/SheepFetch/Polling.h"
static void reset(void){
 ticks=100;began=last=100;items[0].size=4;rows[0].bytes=0;
 actualState=21;availability=4;length=4;delivery=payload;
 buffers=releases=writes=hashed=idles=0;
 stateError=errorError=availableError=bufferError=releaseError=writeError=0;
 lateError=completeOnRelease=lateStateError=lateAvailableError=0;detail=0;
}
int main(void){
 int done;
 reset();assert(!pollURL(&done)&&!done&&rows[0].bytes==4&&releases==1&&hashed==1);
 /* The EOF marker must be obtained and released despite zero availability. */
 availability=length=0;completeOnRelease=1;ticks++;
 assert(!pollURL(&done)&&done&&buffers==2&&releases==2&&last==100);
 assert(!pollURL(&done)&&done&&buffers==2); /* no read after completion */
 reset();availability=length=0;delivery=NULL;
 for(int i=0;i<20;i++)assert(!pollURL(&done)&&!done);
 assert(buffers==20&&releases==0&&last==100&&rows[0].bytes==0);
 ticks=1001;assert(pollURL(&done)==Timeout&&buffers==20);
 reset();began=0;last=ticks=7201;assert(pollURL(&done)==Timeout&&idles==0);
 reset();actualState=3;availability=0;assert(!pollURL(&done)&&!done&&buffers==0);
 reset();actualState=6;availability=0;assert(!pollURL(&done)&&done&&buffers==0);
 reset();length=0;availability=0;completeOnRelease=1;lateError=1;
 assert(pollURL(&done)==-45&&!done&&releases==1);
 reset();actualState=6;completeOnRelease=1;
 assert(!pollURL(&done)&&done&&buffers==1&&releases==1&&rows[0].bytes==4);
 reset();actualState=9;completeOnRelease=1;
 assert(!pollURL(&done)&&done&&buffers==1&&releases==1&&rows[0].bytes==4);
 reset();completeOnRelease=1;lateStateError=1;
 assert(pollURL(&done)==-46&&!done&&releases==1);
 reset();completeOnRelease=1;lateAvailableError=1;
 assert(pollURL(&done)==-47&&!done&&releases==1);
 reset();availability=length=0;ticks=101;
 assert(!pollURL(&done)&&!done&&releases==1&&last==100);
 ticks=1001;assert(pollURL(&done)==Timeout&&releases==1);
 reset();actualState=7;assert(pollURL(&done)==Network&&!done&&buffers==0);
 reset();stateError=-1;assert(pollURL(&done)==-1&&buffers==0);
 reset();errorError=-2;assert(pollURL(&done)==-2&&buffers==0);
 reset();availableError=-3;assert(pollURL(&done)==-3&&buffers==0);
 reset();bufferError=-4;assert(pollURL(&done)==-4&&releases==0);
 reset();releaseError=-5;assert(pollURL(&done)==-5&&releases==1&&!done);
 reset();writeError=-6;assert(pollURL(&done)==-6&&releases==1&&hashed==0&&rows[0].bytes==0);
 reset();length=-1;assert(pollURL(&done)==WrongSize&&releases==1&&writes==0);
 reset();length=5;assert(pollURL(&done)==WrongSize&&releases==1&&writes==0);
 reset();delivery=NULL;assert(pollURL(&done)==WrongSize&&releases==0&&writes==0);
 reset();detail=-128;assert(pollURL(&done)==-128&&buffers==0);
 puts("fetch polling: PASS (EOF, bounds, deadlines, errors and borrowed buffers)");
 return 0;
}

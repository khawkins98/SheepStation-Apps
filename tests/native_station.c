/* Exercise the production PPC client's guard and framing without executing
   the 68k stub. Real Mixed Mode dispatch is covered by the guest trials. */
#include <assert.h>
#include <stdint.h>
static int signatures, calls, interrupt, deny, busy;
#define STATION_TEST
#define STATION_WORD(a) ((a)==0x2860 ? ((signatures&1)?0x53485354u:0u) : ((signatures&2)?0x42616168u:0u))
#include "Station.h"
typedef unsigned char Str255[256];
typedef void *UniversalProcPtr;
static void MakeDataExecutable(void *code,size_t n){assert(code && n>0);}
static void CallUniversalProc(void *stub,int info,const unsigned char *request,uint32_t *reply){
    static const char prefix[]="[SHEEPSTATION-SETTINGS]disk1:";
    assert(stub && info==0x3f1 && !memcmp(request+1,prefix,sizeof prefix-1));
    const unsigned char *body=request+sizeof prefix;
    int length=request[0]-(sizeof prefix-1);
    calls++;
    if(interrupt==calls)return;
    reply[0]=0x53440101;
    if(*body=='I'){
        assert(length==1);
        reply[1]=busy?8:deny?1:7;reply[2]=1;reply[3]=512;
        return;
    }
    assert(!deny);
    reply[1]=16;
    if(*body=='B'){
        assert(length==19 && body[1]==0 && body[2]==1 && body[6]==1 && body[10]==6 && body[18]==7);
        reply[2]=0x12345678;
    }else{
        assert(!memcmp(body+1,"\x12\x34\x56\x78",4));
        if(*body=='R'){
            assert(length==27 && body[5]==0 && body[6]==0 && body[7]==1);
            assert(body[11]==1 && body[15]==6 && body[23]==7 && !memcmp(body+24,"Art",3));
        }else assert(*body=='E' && length==5);
    }
}
#include "StationNative.h"
typedef struct { char name[64]; int dir; uint64_t d,r; } Node;
static Node nodes[]={{"Root",1,4294967302ULL,7},{"Art",1,4294967302ULL,7}};
static int running, offline, showing, scan=1, n=1, scope, order[]={1};
static int completeUsage(int *tree){return *tree;}
#include "HostReport.h"
int main(void){
    char text[StationText];
    for(signatures=0;signatures<3;signatures++){
        assert(!stationNativeReport(text));
        assert(!strcmp(stationQuery(text,NULL,0),"Host disk info requires SheepStation"));
        assert(strstr(sendHostReport(),"requires SheepStation") && !calls);
    }
    signatures=3;interrupt=1;
    assert(!stationNativeReport(text));
    calls=0;
    assert(strstr(sendHostReport(),"not responding") && calls==1);
    interrupt=0;deny=1;
    assert(stationNativeReport(text) && strstr(text,"4294967808") && strstr(text,"off"));
    calls=0;
    assert(strstr(sendHostReport(),"Guest Services") && calls==1);
    deny=0;busy=1;calls=0;
    assert(strstr(sendHostReport(),"busy") && calls==1);
    busy=0;signatures=0;calls=0;
    assert(strstr(sendHostReport(),"requires SheepStation") && !calls);
    signatures=3;
    for(interrupt=1;interrupt<=4;interrupt++){
        calls=0;
        assert(!strstr(sendHostReport(),"Sent ") && calls==interrupt);
    }
    interrupt=0;calls=0;n=257;
    assert(strstr(sendHostReport(),"256") && !calls);
    n=1;scan=0;
    assert(strstr(sendHostReport(),"complete") && !calls);
    scan=1;
    assert(strstr(sendHostReport(),"Sent ") && calls==4);
    puts("PPC client guard, framing, interruption and recovery passed");
}

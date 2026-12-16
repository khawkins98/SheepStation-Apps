#include <assert.h>
#include <stdint.h>
static uint32_t first,second;
static int reads,mode,guards;
static uint32_t word(uint32_t addr){
    guards++;
    if(mode==3 && reads)return 0;
    return addr==0x2860?first:second;
}
#define STATION_TEST
#define STATION_WORD word
#include "Station.h"
static unsigned char source[StationLength];
static int readRecord(unsigned char *out){
    reads++;
    if((mode==1 && reads==2)||mode==4)return 0;
    memcpy(out,source,StationLength);
    if(mode==2 && reads==2)out[12]='B';
    return 1;
}
static void expect(int fault,const char *reason,int count,uint32_t now){
    char text[StationText]="stale";
    reads=guards=0;
    mode=fault;
    const char *result=stationQuery(text,readRecord,now);
    assert(reads==count);
    if(reason)assert(result && !strcmp(result,reason) && !text[0]);
    else assert(!result && !strcmp(text,"SheepStation  /  ATA image Atlas  /  2147483648 bytes"));
}
int main(void){
    assert(fread(source,1,StationLength,stdin)==StationLength && getchar()==EOF);
    uint32_t now=0xe0000000;
    expect(0,"Host disk info requires SheepStation",0,now);
    assert(guards==1);
    first=0x53485354;
    expect(0,"Host disk info requires SheepStation",0,now);
    first=0;second=0x42616168;
    expect(0,"Host disk info requires SheepStation",0,now);
    first=0x53485354;
    expect(4,"No disk service",1,now);
    expect(1,"Disk service changed. Retry",2,now);
    expect(2,"Disk service changed. Retry",2,now);
    expect(3,"Disk service changed. Retry",1,now);
    expect(0,"Disk information expired",1,now+11);
    expect(0,"Disk information expired",1,now-11);
    source[4]=2;
    expect(0,"Unsupported disk service",1,now);
    source[4]=1;source[5]=0;
    expect(0,"Disk information disabled",1,now);
    source[5]=1;source[12]='/';
    expect(0,"Invalid disk information",1,now);
    source[12]='A';
    expect(0,NULL,2,now);
    memset(source+28,'9',20);
    expect(0,"Invalid disk information",1,now);
    puts("Station guard, protocol, expiry, withdrawal and recovery passed");
}

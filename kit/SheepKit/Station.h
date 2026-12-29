#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../GuestTools/gt_host_guard.h"

/* Same short-circuit guard as gt_host_present, with a read that host tests
   can replace. Never execute a private trap. Signatures permit discovery
   only, not a privileged action. */
#ifndef STATION_WORD
#define STATION_WORD(addr) (*(const volatile uint32_t *)(uintptr_t)(addr))
#endif
static int stationPresent(void){
    return STATION_WORD(kGtSheepStationSigAddr)==kGtSheepStationSig &&
           STATION_WORD(kGtSheepStationSig2Addr)==kGtSheepStationSig2;
}

enum { StationLength=48, StationText=112 };
typedef int (*StationRead)(unsigned char *);
static int stationField(const unsigned char *p,int n,int numeric,char *out){
    int i=0;
    for(;i<n && p[i];i++){
        unsigned c=p[i];
        if(!(c>='0'&&c<='9') && (numeric || !((c>='a'&&c<='z')||
           (c>='A'&&c<='Z')||c=='-'||c=='_')))return 0;
        out[i]=c;
    }
    out[i]=0;
    if(!i || (numeric && out[0]=='0'))return 0;
    for(;i<n;i++)if(p[i])return 0;
    return 1;
}
/* Read twice so withdrawal, truncation or changed media during discovery
   cannot leave a previous result in the new report. This is advisory data. */
static const char *stationQuery(char *text,StationRead readRecord,uint32_t now){
    unsigned char a[StationLength],b[StationLength];
    char label[17],bytes[21];
    text[0]=0;
    if(!stationPresent())return "Host disk info requires SheepStation";
    if(!readRecord(a))return "No disk service";
    if(memcmp(a,"SSDI",4)||a[4]!=1||a[6]||a[7])return "Unsupported disk service";
    if(a[5]!=1)return "Disk information disabled";
    uint32_t stamp=((uint32_t)a[8]<<24)|((uint32_t)a[9]<<16)|((uint32_t)a[10]<<8)|a[11];
    if((now>stamp?now-stamp:stamp-now)>10)return "Disk information expired";
    if(!stationField(a+12,16,0,label)||!stationField(a+28,20,1,bytes)||
       (strlen(bytes)==20 && strcmp(bytes,"18446744073709551615")>0))
        return "Invalid disk information";
    if(!stationPresent()||!readRecord(b)||memcmp(a,b,StationLength))
        return "Disk service changed. Retry";
    snprintf(text,StationText,"SheepStation  /  ATA image %s  /  %s bytes",label,bytes);
    return NULL;
}
#ifndef STATION_TEST
#include <Multiverse.h>
#include "StationNative.h"
static int stationRead(unsigned char *raw){
    /* Existing Unix ExtFS transport. A host without the publisher simply
       returns file-not-found. Open data only, never resolve Finder aliases. */
    static const unsigned char path[]="\021Unix:Station Disk";
    FSSpec file;
    short ref;
    LONGINT length=0;
    if(FSMakeFSSpec(0,0,path,&file)||FSpOpenDF(&file,fsRdPerm,&ref))return 0;
    OSErr err=GetEOF(ref,&length);
    if(!err && length==StationLength)err=FSRead(ref,&length,raw);
    return !FSClose(ref)&&!err&&length==StationLength;
}
static void stationReport(char *text){
    if(stationNativeReport(text))return;
    /* LMGetTime is a 32-bit read from the Mac low-memory clock. Keep
       its address volatile because GCC treats a constant 0x020C as an
       out-of-bounds null access. ReadDateTime can fail on the 9.2.2 guest. */
    volatile uintptr_t clockAddress=0x020C;
    const char *reason=stationQuery(text,stationRead,STATION_WORD(clockAddress));
    if(reason)snprintf(text,StationText,"%s. Local disk tools remain available.",reason);
}
#endif

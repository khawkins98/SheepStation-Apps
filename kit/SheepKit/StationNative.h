// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
/* Mixed Mode stub from SheepStation Guest Tools sheepstation_settings.c.
   Two C-stack pointers, 32-bit result. The host only returns registers.
   Preserve d2/d3 and clear all replies before each guarded call. */
static uint16_t kGuestSettingsStub[] = {
    0x2f02,         /* move.l d2,-(sp) */
    0x2f03,         /* move.l d3,-(sp) */
    0x2f2f, 0x000c, /* move.l 12(sp),-(sp)  -> pstr */
    0x42a7,         /* clr.l  -(sp)         -> dummy return slot */
    0x7000,         /* moveq  #0,d0 */
    0x7200,         /* moveq  #0,d1 */
    0x7400,         /* moveq  #0,d2 */
    0x7600,         /* moveq  #0,d3 */
    0xfe67,         /* M68K_EMUL_OP_DEBUG_STR */
    0x508f,         /* addq.l #8,sp */
    0x226f, 0x0010, /* movea.l 16(sp),a1    -> out_regs */
    0x22c0,         /* move.l d0,(a1)+ */
    0x22c1,         /* move.l d1,(a1)+ */
    0x22c2,         /* move.l d2,(a1)+ */
    0x22c3,         /* move.l d3,(a1)+ */
    0x261f,         /* move.l (sp)+,d3 */
    0x241f,         /* move.l (sp)+,d2 */
    0x4e75          /* rts */
};

enum { StationInfo=1, StationExport=2, StationWritable=4, StationBusy=8, StationOK=16 };
static int stationCall(const unsigned char *body,size_t length,uint32_t reply[4]){
    static const char prefix[]="[SHEEPSTATION-SETTINGS]disk1:";
    static int synced;
    Str255 request;
    memset(reply,0,4*sizeof *reply);
    if(!stationPresent() || length>sizeof request-sizeof prefix)return 0;
    request[0]=sizeof prefix-1+length;
    memcpy(request+1,prefix,sizeof prefix-1);
    memcpy(request+sizeof prefix,body,length);
    if(!synced){
        MakeDataExecutable(kGuestSettingsStub,sizeof kGuestSettingsStub);
        synced=1;
    }
    CallUniversalProc((UniversalProcPtr)(void*)kGuestSettingsStub,0x3f1,request,reply);
    return reply[0]==0x53440101;
}
static int stationInfo(uint32_t reply[4]){
    return stationCall((const unsigned char*)"I",1,reply);
}
static int stationNativeReport(char *text){
    uint32_t reply[4];
    if(!stationInfo(reply))return 0;
    if(reply[1]==StationBusy)strcpy(text,"Station busy. Retry later.");
    else if(!(reply[1]&StationInfo))strcpy(text,"Station disk service disabled. Local tools remain available.");
    else{
        uint64_t bytes=((uint64_t)reply[2]<<32)|reply[3];
        char size[21],*p=size+20;
        *p=0;
        do{*--p='0'+bytes%10;bytes/=10;}while(bytes);
        snprintf(text,StationText,"SheepStation ATA 0 / %s bytes / %s / host export %s",p,
                 reply[1]&StationWritable?"read-write":"read-only",reply[1]&StationExport?"on":"off");
    }
    return 1;
}

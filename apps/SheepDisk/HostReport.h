#pragma once
/* Export only the displayed scope. The host assigns its own filename and
   receives no volume path, file contents, or script text. */
static void stationNumber(unsigned char *dst,uint64_t value,int width){
    while(width){dst[--width]=(unsigned char)value;value>>=8;}
}
static const char *sendHostReport(void){
    if(!stationPresent())return "Host export requires SheepStation. Command-S saves locally.";
    if(running||offline||showing||!completeUsage(&scan))
        return "Choose a complete live map. Local results are unchanged.";
    if(n>256)return "Over 256 rows. Open a smaller folder or save locally.";
    uint32_t reply[4];
    if(!stationInfo(reply))return "Disk service not responding. Command-S saves locally.";
    if(reply[1]==StationBusy)return "Host busy. Retry or use Command-S to save locally.";
    if(!(reply[1]&StationExport))return "Check Guest Services permissions. Command-S saves locally.";
    unsigned char msg[87];
    msg[0]='B';
    stationNumber(msg+1,n,2);
    stationNumber(msg+3,nodes[scope].d,8);
    stationNumber(msg+11,nodes[scope].r,8);
    if(!stationCall(msg,19,reply)||reply[1]!=StationOK||!reply[2])
        return "Host did not start the report. Command-S saves locally.";
    stationNumber(msg+1,reply[2],4);
    for(int i=0;i<n;i++){
        const Node *item=nodes+order[i];
        size_t length=strlen(item->name);
        if(!length||length>63)return "Invalid item name. Nothing published.";
        msg[0]='R';
        stationNumber(msg+5,i,2);
        msg[7]=!!item->dir;
        stationNumber(msg+8,item->d,8);
        stationNumber(msg+16,item->r,8);
        memcpy(msg+24,item->name,length);
        if(!stationCall(msg,24+length,reply)||reply[1]!=StationOK)
            return "Host export interrupted. Command-S saves locally.";
    }
    msg[0]='E';
    if(!stationCall(msg,5,reply)||reply[1]!=StationOK)
        return "Export not confirmed. Check host permissions and existing SheepDisk.txt.";
    return "Sent SheepDisk.txt to the host inbox. Both forks counted.";
}

#pragma once

/* A fixed size, big-endian Classic Mac record. The complement covers the
   schedule origin as well as both consent flags. Never adopt a namesake. */
typedef struct {
    uint32_t magic,seconds,origin,automatic,ask,guard;
} PanelPrefs;
enum { Minute=60, Day=86400, Week=7*Day };
static PanelPrefs prefs={ 'SU01',Week,0,0,0,0 };
static int savedPrefs;
static const char *notice;
static uint32_t lastCheck;

static uint32_t panelTime(void){
    /* As in Station.h, read the classic low-memory Time global. Repeated
       ReadDateTime calls can reset the emulated 9.2.2 clock to midnight. */
    volatile uintptr_t clockAddress=0x020C;
    return *(const volatile uint32_t *)clockAddress;
}
static uint32_t guardFor(PanelPrefs p){
    return ~(p.magic^p.seconds^p.origin^p.automatic^(p.ask<<1));
}
static int validPrefs(PanelPrefs p){
    return p.magic=='SU01'&&p.guard==guardFor(p)&&p.automatic<=1&&p.ask<=1&&
           (p.seconds==Minute||p.seconds==Day||p.seconds==Week)&&
           (p.automatic||!p.origin);
}
static OSErr prefsFile(FSSpec *file){
    Folder base;
    OSErr e=appFolder(&base);
    if(!e)*file=childSpec(base,"Sheep Update Prefs");
    return e;
}
static OSErr readPrefs(FSSpec *file,PanelPrefs *out){
    CInfoPBRec pb;
    OSErr e=fileInfo(file,&pb);
    if(e)return e;
    if(is_directory(&pb)||pb.hFileInfo.ioFlFndrInfo.fdCreator!='SUd1'||
       pb.hFileInfo.ioFlFndrInfo.fdType!='pref'||pb.hFileInfo.ioFlRLgLen||
       pb.hFileInfo.ioFlLgLen!=sizeof *out)return paramErr;
    short ref;
    e=FSpOpenDF(file,fsRdPerm,&ref);
    if(e)return e;
    e=readExact(ref,out,sizeof *out);
    e=closeRef(&ref,e);
    return e?e:validPrefs(*out)?noErr:paramErr;
}
static void loadPrefs(void){
    FSSpec file;
    PanelPrefs p;
    OSErr e=prefsFile(&file);
    if(!e){
        e=readPrefs(&file,&p);
        if(e==fnfErr)return;
    }
    if(e)notice="Cannot read Sheep Update Prefs. Using defaults.";
    else{prefs=p;savedPrefs=1;}
}
static void savePrefs(PanelPrefs p){
    FSSpec file;
    PanelPrefs disk;
    int created=0;
    short ref;
    OSErr e=prefsFile(&file);
    if(!e){
        e=readPrefs(&file,&disk);
        if(e==fnfErr&&!savedPrefs){
            e=FSpCreate(&file,'SUd1','pref',smSystemScript);
            created=!e;
        }else if(e||!savedPrefs||memcmp(&prefs,&disk,sizeof disk)){
            notice="Sheep Update Prefs changed or invalid. Not saved.";
            return;
        }
    }
    p.guard=guardFor(p);
    if(!e)e=FSpOpenDF(&file,fsWrPerm,&ref);
    if(!e){
        e=writeExact(ref,&p,sizeof p);
        e=closeRef(&ref,e);
    }
    if(!e)e=readPrefs(&file,&disk);
    if(e||memcmp(&p,&disk,sizeof disk)){
        if(created)FSpDelete(&file);
        notice="Cannot save. Check disk space and write access.";
        return;
    }
    prefs=p;savedPrefs=1;notice=NULL;
}
/* Use the in-session start time even if a read-only volume prevents saving. */
static int due(void){
    if(!prefs.automatic)return 0;
    uint32_t since=lastCheck>prefs.origin?lastCheck:prefs.origin;
    uint32_t now=panelTime();
    return now>=since&&now-since>=prefs.seconds;
}

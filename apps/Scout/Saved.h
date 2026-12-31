#pragma once
#include "Search.h"
#include "Owned.h"
static Search saved[SearchCount];
static int blocked[SearchCount];

/* Each slot owns a separate file. Never replace a different preference
   or truncate an existing search just to add one. */
static OSErr slotFile(int i,FSSpec *file,int create){
    Str255 name;
    short vol;LONGINT dir;
    OSErr err=FindFolder(kOnSystemDisk,kPreferencesFolderType,create,&vol,&dir);
    if(err)return err;
    char leaf[]="Scout Search 1";leaf[sizeof leaf-2]+=i;
    LabPString(name,leaf);
    return FSMakeFSSpec(vol,dir,name,file);
}
static OSErr readSearch(FSSpec *f,Search *s){
    CInfoPBRec pb;FInfo info;short ref;LONGINT length,n=sizeof *s;
    if(fileInfo(f,&pb)||is_directory(&pb)||pb.hFileInfo.ioFlRLgLen||
       FSpGetFInfo(f,&info)||info.fdType!='pref'||info.fdCreator!='ScOt'||
       (info.fdFlags&0x8000)||FSpOpenDF(f,fsRdPerm,&ref))return paramErr;
    int ok=!GetEOF(ref,&length)&&length==n&&!FSRead(ref,&n,s)&&n==sizeof *s&&validSearch(s);
    return !FSClose(ref)&&ok?noErr:paramErr;
}
static void loadSearches(void){
    for(int i=0;i<SearchCount;i++){
        FSSpec f;
        OSErr e=slotFile(i,&f,0);
        if(!e)e=readSearch(&f,saved+i);
        blocked[i]=e&&e!=fnfErr;
        if(e)memset(saved+i,0,sizeof *saved);
    }
}
static void changeSaved(int remove){
    Search s={{'S','c','S','1'},channel,!!LabValue(BothForks),""};
    s.both|=tree<<1|sizeFilter<<2|ageFilter<<4;
    if(s.both>1)s.signature[3]='2';
    strcpy(s.name,query);
    if(!validSearch(&s)){strcpy(statusLine,"Use a single-line name.");return;}
    loadSearches();
    int slot=-1;
    for(int i=0;i<SearchCount;i++){
        if(sameSearch(&s,saved+i)){
            if(!remove){strcpy(statusLine,"Already saved.");return;}
            FSSpec f;Search current;OwnedFile owner;
            if(slotFile(i,&f,0)||rememberFile(&owner,&f)||readSearch(&f,&current)||
               !sameSearch(&s,&current)||deleteOwned(&owner,&f))
                strcpy(statusLine,"Cannot remove this search.");
            else strcpy(statusLine,"Search removed.");
            return;
        }
        if(slot<0&&!blocked[i]&&!validSearch(saved+i))slot=i;
    }
    if(remove){strcpy(statusLine,"Select a saved search first.");return;}
    if(slot<0){strcpy(statusLine,"No slot free. Remove a saved search.");return;}
    FSSpec f={0};short ref;LONGINT n=sizeof s;
    strcpy(statusLine,"Could not save search.");
    if(slotFile(slot,&f,1)!=fnfErr||!f.name[0]||FSpCreate(&f,'ScOt','pref',smSystemScript))return;
    OwnedFile owner;
    if(rememberFile(&owner,&f))return;
    if(FSpOpenDF(&f,fsWrPerm,&ref)){deleteOwned(&owner,&f);return;}
    OSErr e=FSWrite(ref,&n,&s);
    if(!FSClose(ref)&&!e&&n==sizeof s)strcpy(statusLine,"Saved. Click a search to apply it.");
    else if(deleteOwned(&owner,&f))strcpy(statusLine,"Save failed. Check Preferences.");
}
static void applySearch(int i){
    Search *s=saved+i;
    if(!validSearch(s))return;
    EditSet(s->name);strcpy(query,s->name);
    channel=s->channel;LabSet(BothForks,s->both&1);
    tree=(s->both>>1)&1;sizeFilter=(s->both>>2)&3;ageFilter=s->both>>4;
    updateMenus();
    refresh();
}
static void clickSearch(Point pt){
    if(pt.h>=6&&pt.h<228&&pt.v>=23&&pt.v<151)applySearch((pt.v-23)/32);
}
static void drawSaved(void){
    boxFill(0,0,234,searches.bounds.bottom,LabSurface());
    font(10,bold,LabText());label(8,15,"Apply in this folder");
    for(int i=0;i<SearchCount;i++){
        int y=23+32*i;
        Search *s=saved+i;
        boxFill(6,y,222,32,i%2?FamilyMist:paper);
        font(10,bold,FamilySky);number(23,y+14,i+1);
        if(!validSearch(s)){
            font(10,0,muted);label(32,y+14,blocked[i]?"Unavailable":"Empty");continue;
        }
        font(10,bold,ink);clipped(32,y+14,190,s->name[0]?s->name:"Any name");
        font(10,0,muted);char desc[96];
        snprintf(desc,sizeof desc,"%s%s%s %s %s",names[s->channel],
                 s->both&1?" +forks":"",s->both&2?" +tree":"",
                 sizes[(s->both>>2)&3],ages[s->both>>4]);
        clipped(32,y+28,190,desc);
    }
    if(searches.bounds.bottom<180)return;
    font(10,0,LabText());label(8,175,"Command-K saves the current search.");
}

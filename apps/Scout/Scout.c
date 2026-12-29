#include "Selection.h"
#include "Edit.h"
#include "Family.h"
#include <stdio.h>
#include "Forks.h"
#include "Reveal.h"
#include "Handoff.h"
#include "UsageFolder.h"
#include "Search.h"
enum {limit=256,pitch=20,topRow=156,Rescan=1,ExportResults,Location,ShowFile,FindQuery,ScrollResults,AllFiles,Documents,Applications,Resources,BothForks,ClearName,SaveSearch,ForgetSearch,SearchDesktop,Subfolders,SizeFilter,AgeFilter,SendPane,ResetFilters};
static Folder directory;
static int startupDesktop,tree,sizeFilter,ageFilter;
static const char *sizes[]={"Any size","100 KiB+","1 MiB+","10 MiB+"};
static const char *ages[]={"Any date","24 hours","7 days","30 days"};
static void updateMenus(void){
    char label[80];
    LabRenameCommand(Subfolders,tree?"Search This Folder Only":"Include Subfolders");
    sprintf(label,"Size: %s",sizes[(sizeFilter+1)%4]);LabRenameCommand(SizeFilter,label);
    sprintf(label,"Modified: %s",ages[(ageFilter+1)%4]);LabRenameCommand(AgeFilter,label);
}
static short width=752,height=508;
enum { paneWidth=234 };
static LabPalette preview,searches;
static int page,step,fieldWidth,totals[4];
static char folder[256], query[32], statusLine[128];
static int channel, matches, order[limit], selected;
static const char *names[]={"All Files","Documents","Applications","Resources"};
typedef struct { char name[256], type[5], creator[5]; unsigned long data, resource, created, modified; long id; int parent, alias, locked; } Entry;
static Entry rows[limit];
/* Queue only real folders. A single shared entry budget bounds both the
   number of folders and total file rows, even in a deeply nested tree. */
static struct {long id; char path[256];} folders[limit+1];
static int count, first;
static unsigned long dataBytes, resourceBytes, scans;
static OSErr error;

/* Bound a synchronous pass to 256 catalog entries. Refuse ambiguous lengths
   and overflows rather than reporting false totals on large HFS+ files. */
static OSErr scan(void)
{
    short index;
    OSErr err;
    count = first = 0;
    dataBytes = resourceBytes = 0;
    ++scans;
    strcpy(folder,directory.id?"(Folder name unavailable)":"Application folder");
    if (!directory.id && (err=appFolder(&directory))) return err;
    {
        CInfoPBRec pb;
        Str255 name;
        memset(&pb,0,sizeof pb);
        pb.hFileInfo.ioVRefNum = directory.vol;
        pb.hFileInfo.ioDirID = directory.id;
        pb.hFileInfo.ioFDirIndex = -1;
        pb.hFileInfo.ioNamePtr = name;
        if (!PBGetCatInfoSync(&pb) && name[0]) {
            memcpy(folder,name+1,name[0]); folder[name[0]]=0;
        }
    }
    int seen=0,end=1;
    folders[0].id=directory.id;folders[0].path[0]=0;
    for(int dir=0;dir<end;dir++)for(index=1;;index++){
        Str255 name;
        CInfoPBRec pb;
        HFileInfo *f = &pb.hFileInfo;
        Entry *row;
        memset(&pb,0,sizeof pb);
        f->ioVRefNum = directory.vol;
        f->ioDirID = folders[dir].id;
        f->ioFDirIndex = index;
        f->ioNamePtr = name;
        err = PBGetCatInfoSync(&pb);
        if (err == fnfErr) break;
        if (err) return err;
        if (++seen > limit) return -32000;
        if (f->ioFlAttrib & 0x10) {
            if(tree){
                folders[end].id=pb.dirInfo.ioDrDirID;
                if(snprintf(folders[end].path,sizeof folders[end].path,"%s%.*s:",
                            folders[dir].path,(int)name[0],name+1)>=256)return -32002;
                end++;
            }
            continue;
        }
        if (f->ioFlLgLen < 0 || f->ioFlRLgLen < 0 ||
            dataBytes > 0xffffffffUL - f->ioFlLgLen ||
            resourceBytes > 0xffffffffUL - f->ioFlRLgLen) return -32001;
        row = &rows[count++];
        memcpy(row->type,&f->ioFlFndrInfo.fdType,4);
        memcpy(row->creator,&f->ioFlFndrInfo.fdCreator,4);
        memcpy(row->name,name+1,name[0]);
        row->name[name[0]] = 0;
        row->id = f->ioDirID;row->parent=dir;
        row->alias = f->ioFlFndrInfo.fdFlags & 0x8000;
        row->locked = f->ioFlAttrib & 1;
        row->created = f->ioFlCrDat;
        row->modified = f->ioFlMdDat;
        row->data = f->ioFlLgLen;
        row->resource = f->ioFlRLgLen;
        dataBytes += row->data;
        resourceBytes += row->resource;
    }
    return noErr;
}

static int maximum(void) { return matches>page?matches-page:0; }

static void repaint(int pos)
{
    first=pos<0?0:pos>maximum()?maximum():pos;
    LabRange(ScrollResults,first,maximum());
    LabPaletteRefresh(&preview);
    LabRefresh();
}

/* Cache only the current selection. Never resolve aliases, load resources
   or do File Manager work on exposure. A rescan invalidates every row. */
enum { sampleLimit=512 };
static Entry *sampled;
static char sample[sampleLimit+1];
static const char *notice;

static void inspect(Entry *e)
{
    FSSpec file={0};
    CInfoPBRec pb;
    HFileInfo *f=&pb.hFileInfo;
    short ref;
    OSErr err;
    unsigned i,n;
    if (sampled==e) return;
    sampled=e;
    sample[0]=0;
    notice=NULL;
    if (!e || e->alias) return;
    int wave=!strcmp(e->type,"WAVE");
    if (!wave && strcmp(e->type,"TEXT")) return;
    notice="Preview unavailable";
    n=strlen(e->name);
    if (!n || n>31 || strchr(e->name,':') || !e->id) return;
    file.vRefNum=directory.vol;
    file.parID=folders[e->parent].id;
    file.name[0]=n;
    memcpy(file.name+1,e->name,n);
    if (fileInfo(&file,&pb) || is_directory(&pb) || f->ioDirID!=e->id ||
        (f->ioFlFndrInfo.fdFlags & 0x8000) || memcmp(&f->ioFlFndrInfo.fdType,e->type,4) ||
        f->ioFlMdDat!=e->modified || (unsigned long)f->ioFlLgLen!=e->data) {
        notice="File changed or missing. Rescan.";
        return;
    }
    if (!e->data) { notice="Empty data fork"; return; }
    if (FSpOpenDF(&file,fsRdPerm,&ref)) return;
    n=e->data>sampleLimit?sampleLimit:e->data;
    err=readExact(ref,sample,n);
    if (FSClose(ref) || err) { sample[0]=0; return; }
    if(wave){
        WaveInfo info;
        static char audio[60];
        notice="Unrecognized WAV header";
        if(waveInfo((const unsigned char *)sample,n,&info)){
            snprintf(audio,sizeof audio,"PCM   %lu Hz   %u-bit   %u ch",info.rate,info.bits,info.channels);
            notice=audio;
        }
        sample[0]=0;return;
    }
    sample[n]=0;
    for (i=0;i<n;++i) {
        unsigned char c=sample[i];
        if (c=='\t') sample[i]=' ';
        else if ((c<32 && c!='\r' && c!='\n') || c==127) {
            sample[0]=0;
            notice="Nonprinting data. Preview hidden.";
            return;
        }
    }
    notice=NULL;
}

static void reveal(int pos)
{
    if (!matches) { inspect(NULL); selected=0; repaint(0); return; }
    selected=pos<0?0:pos>=matches?matches-1:pos;
    if(preview.visible) inspect(&rows[order[selected]]);
    repaint(selected<first?selected:selected>=first+page?selected-page+1:first);
}

static char lower(char c) { return c>='A'&&c<='Z'?c+32:c; }

static int contains(const char *s)
{
    int i;
    if (!query[0]) return 1;
    while (*s) {
        for (i=0;query[i] && lower(s[i])==lower(query[i]);++i) {}
        if (!query[i]) return 1;
        ++s;
    }
    return 0;
}

static void filterRows(void)
{
    int i;
    int both=LabValue(BothForks);
    unsigned long now=0;
    if(ageFilter)GetDateTime(&now);
    matches=0;
    memset(totals,0,sizeof totals);
    statusLine[0]=0;
    /* Count potential matches before applying the channel. Resources
       overlaps both file kinds, so its count is independent. */
    for (i=0;i<count;++i) {
        Entry *e=&rows[i];
        int app=!strcmp(e->type,"APPL");
        int eligible[]={1,!app,app,e->resource!=0};
        if (both && (!e->data || !e->resource)) continue;
        if (!contains(e->name)||!inRange(sizeFilter,ageFilter,e->data+e->resource,e->modified,now)) continue;
        for (int j=0;j<4;++j) totals[j]+=eligible[j];
        if (eligible[channel]) order[matches++]=i;
    }
    LabEnable(ClearName,*query!=0);
    LabEnable(ShowFile,matches!=0);LabEnable(SendPane,matches!=0);
    first=0;
    reveal(0);
}

static void refresh(void)
{
    sampled=NULL;
    error=scan();
    if (startupDesktop) strcpy(folder,"Desktop (startup disk)");
    filterRows();
}

static void choose(void)
{
    OSErr e=chooseFolder(&directory,"Choose a folder to search");
    if (!e) { startupDesktop=0; refresh(); return; }
    if (e==userCanceledErr) strcpy(statusLine,"Folder unchanged.");
    else sprintf(statusLine,"Cannot open folder (%d).",e);
    repaint(first);
}

static void searchDesktop(void)
{
    /* Finder combines several volumes on its desktop. Scout scans one
       catalog at a time. Never create a directory for a search. */
    Folder dest;
    OSErr e=FindFolder(kOnSystemDisk,kDesktopFolderType,false,&dest.vol,&dest.id);
    if (e) {
        sprintf(statusLine,"Desktop unavailable (%d). Folder unchanged.",e);
        repaint(first);
        return;
    }
    directory=dest;
    startupDesktop=1;
    refresh();
}

static void showFile(int commander)
{
    if(!matches)return;
    Entry *row=&rows[order[selected]];
    long parent=folders[row->parent].id;
    CInfoPBRec pb;Str255 name;
    LabPString(name,row->name);
    OSErr e=catalog(directory.vol,parent,name,0,&pb);
    if(e||is_directory(&pb)||pb.hFileInfo.ioDirID!=row->id){
        strcpy(statusLine,"File changed. Rescan and select it again.");
    }else if(commander){
        FSSpec folderSpec={0};
        e=catalog(directory.vol,parent,name,-1,&pb);
        if(!e&&name[0]>63)e=bdNamErr;
        if(!e){
            folderSpec.vRefNum=directory.vol;
            folderSpec.parID=pb.dirInfo.ioDrParID;
            memcpy(folderSpec.name,name,1+name[0]);
            e=sendSiblingItem("SheepCommander",'CmD1','lfol',&folderSpec,row->name,row->id);
        }
        if(e==fnfErr)strcpy(statusLine,"Result missing or changed. Rescan and select it again.");
        else if(e)sprintf(statusLine,"Check SheepCommander (%d) or use Finder.",e);
        else strcpy(statusLine,"Sent selection to SheepCommander.");
    }else{
        e=LabReveal(directory.vol,parent,row->name);
        if (e) sprintf(statusLine,"Finder selection failed (%d).",e);
        else strcpy(statusLine,"Selection verified in Finder.");
    }
    repaint(first);
}

static pascal OSErr fromDisk(const AppleEvent *event,AppleEvent *reply,long ref){
    (void)reply;(void)ref;
    FSSpec f;long id;
    OSErr e=siblingFile(event,&f);
    if(!e)e=usageFolder(&f,&id);
    if(e)return e;
    /* A cold launch can outlive a Finder rename and replacement. */
    DescType type;Size length;long selectedID;
    e=AEGetParamPtr((AppleEvent *)event,'cnid',typeWildCard,&type,(Ptr)&selectedID,sizeof selectedID,&length);
    if(e||type!=typeSInt32||length!=sizeof selectedID)return paramErr;
    if(id!=selectedID)return dirNFErr;
    directory=(Folder){f.vRefNum,id};startupDesktop=0;
    refresh();
    return noErr;
}

/* Each row fits 255 parent path bytes, 255 name bytes, two four-character
   signatures, two 32-bit sizes and separators. Keep the report off the stack. */
static char report[limit*592+1024];

static void saveResults(void)
{
    int i;
    OSErr err;
    char *p=report;
    p+=sprintf(p,"Scout search results\rFolder\t%s\rChannel\t%s\rName contains\t%s\rMatches\t%d\r",folder,names[channel],query,matches);
    p+=sprintf(p,"Scope\t%s\rMinimum size\t%s\rModified within\t%s\r",
               tree?"Subfolders included":"Current folder",sizes[sizeFilter],ages[ageFilter]);
    if (LabValue(BothForks)) p+=sprintf(p,"Both forks nonempty\tYes\r");
    if (error) p+=sprintf(p,"Partial scan\t%d\r",error);
    p+=sprintf(p,"\rRelative path\tType\tCreator\tData bytes\tResource bytes\tTotal bytes\r");
    for (i=0;i<matches;++i) {
        Entry *e=&rows[order[i]];
        p+=sprintf(p,"%s%s\t%.4s\t%.4s\t%lu\t%lu\t%lu\r",folders[e->parent].path,e->name,e->type,e->creator,e->data,e->resource,e->data+e->resource);
    }
    err=LabSaveText("Scout Results",report);
    if (err==userCanceledErr) strcpy(statusLine,"Export canceled.");
    else if (err==dupFNErr) strcpy(statusLine,"Choose a new name. File already exists.");
    else if (err) sprintf(statusLine,"Export failed (error %d).",err);
    else sprintf(statusLine,"Exported %d result%s.",matches,matches==1?"":"s");
    repaint(first);
}

static void changed(void)
{
    const char *s=EditRead();
    if (strcmp(s,query)) {
        strcpy(query,s);
        filterRows();
    }
}

static void edit(int c)
{
    if (c==30 || c==31) { reveal(selected+(c==30?-1:1)); return; }
    if (c==13 || c==3) { refresh(); return; }
    if (c==27) EditSet("");
    else EditType(c);
    changed();
}

static void pageIcon(int x,int y,int scale,int style)
{
    int i;
    unsigned long tone=style==2?0x806986:style==3?FamilySage:FamilySky;
    boxFill(x+scale,y+scale,12*scale,15*scale,0x999999);
    boxFill(x,y,12*scale,15*scale,ink);
    boxFill(x+scale,y+scale,10*scale,13*scale,paper);
    boxFill(x+scale,y+scale,10*scale,4*scale,tone);
    boxFill(x+8*scale,y+scale,3*scale,2*scale,0xb8cde0);
    for(i=0;i<3;i++) boxFill(x+3*scale,y+(7+2*i)*scale,(i==2?4:6)*scale,scale,0x687283);
}

static void channelIcon(int x,int y,int i)
{
    if (!i) {
        boxFill(x-16,y-9,32,21,ink);
        boxFill(x-16,y-13,13,5,ink);
        boxFill(x-15,y-12,11,6,0xc3d8f4);
        boxFill(x-15,y-8,30,4,0xbacdee);
        bevel(x-15,y-4,30,15,0x84a8da,0);
        boxFill(x-13,y-2,26,2,0xb7d2f3);
    } else if (i==1) pageIcon(x-12,y-15,2,1);
    else if (i==2) {
        boxFill(x-16,y-12,32,23,ink);
        bevel(x-15,y-11,30,21,0xc8beeb,0);
        boxFill(x-13,y-8,26,13,0x514384);
        boxFill(x-8,y+11,16,2,muted);
        boxFill(x-4,y-5,2,3,paper); boxFill(x+3,y-5,2,3,paper);
        boxFill(x-4,y+1,8,1,paper); boxFill(x-6,y,2,1,paper); boxFill(x+4,y,2,1,paper);
    } else {
        int j;
        for (j=0;j<3;++j) {
            boxFill(x-15+4*j,y+1-7*j,22,12,ink);
            bevel(x-14+4*j,y+2-7*j,20,10,j==2?FamilyMint:j==1?FamilyBlue:FamilyHoney,0);
        }
    }
}

static int kind(Entry *e)
{
    return !strcmp(e->type,"APPL")?2:e->resource?3:1;
}

static void drawSearch(unsigned long fg,unsigned long bg)
{
    char buf[64];
    familyBar(width,125,"Scout","File search");
    bevel(121,6,2,33,shade,1);
    font(12,bold,fg); clipped(135,20,width-425,folder);
    font(10,0,fg);
    sprintf(buf,"%s / %s / %s",tree?"Subfolders":"Here",sizes[sizeFilter],ages[ageFilter]);
    clipped(135,35,width-420,buf);

    for(int i=0;i<4;i++){
        int x=10+i*step;
        unsigned long text=i==channel?paper:fg;
        bevel(x,50,step-3,44,i==channel?FamilySky:bg,i==channel);
        channelIcon(x+24,72,i);
        font(10,bold,text);
        clipped(x+48,69,step-56,(char *)names[i]);
        font(10,0,text);
        sprintf(buf,"%d match%s",totals[i],totals[i]==1?"":"es");
        label(x+48,84,buf);
    }
    font(12,0,fg); label(14,120,"Name contains");
    LabFieldFrame(117,103,fieldWidth,23,1);
}

static void dateLabel(int x,int y,unsigned long time)
{
    DateTimeRec d;
    char buf[40];
    if (!time) { label(x,y,"Unknown"); return; }
    SecondsToDate(time,&d);
    sprintf(buf,"%04d-%02d-%02d  %02d:%02d",d.year,d.month,d.day,d.hour,d.minute);
    label(x,y,buf);
}

/* Use the current Geneva metrics and preserve hard line breaks. Only
   mark continuation when the last visible line or the sample runs out. */
static void excerpt(int x,int y,int lines,int more)
{
    char *p=sample;
    font(10,0,ink);
    while (*p && lines--) {
        int n=0,space=0;
        while (p[n] && p[n]!='\r' && p[n]!='\n' && TextWidth(p,0,n+1)<=188) {
            if (p[n]==' ') space=n+1;
            ++n;
        }
        if (p[n] && p[n]!='\r' && p[n]!='\n' && space) n=space;
        MoveTo(x,y);
        DrawText(p,0,n);
        p+=n;
        if (*p=='\r') { ++p; if (*p=='\n') ++p; }
        else if (*p=='\n') ++p;
        if (!lines && (*p || more)) DrawText("...",0,3);
        y+=13;
    }
}

static void inspector(void)
{
    int x=5,y=preview.bounds.bottom;
    boxFill(0,0,paneWidth,y,LabSurface());
    boxFill(5,5,paneWidth-10,23,FamilyNight);
    font(10,bold,paper);
    if (!matches) {label(13,21,"No file selected");return;}
    Entry *e=&rows[order[selected]];
    clipped(13,21,210,e->name);
    font(10,0,LabText());
    char buf[64];
    sprintf(buf,"%.4s   /   %.4s",*e->type?e->type:"----",*e->creator?e->creator:"----");
    label(12,44,buf);
    number(188,44,e->data+e->resource);label(192,44,"bytes");
    bevel(6,51,222,y-83,paper,1);
    if (*sample) {
        excerpt(x+9,66,(y-107)/13,e->data>sampleLimit);
        font(10,0,muted);label(14,y-39,"Modified");dateLabel(80,y-39,e->modified);
    }
    else {
        font(10,bold,ink);
        if (notice) clipped(14,72,206,(char *)notice);
        else {
            sprintf(buf,"%s%s",e->alias?"Finder alias":kind(e)==2?"Application":"Document",
                    e->locked?"  (locked)":"");
            label(14,72,buf);
        }
        font(10,0,muted);
        label(14,96,"Created");dateLabel(80,96,e->created);
        label(14,115,"Modified");dateLabel(80,115,e->modified);
    }
    meter(12,y-23,210,12,e->data,e->resource);
}

#include "Saved.h"

static unsigned idle(void){
    static int prepared,wasVisible;
    if(!prepared){
        prepared=1;
        Rect screen=qd.screenBits.bounds;
        int fits=screen.right>=width+paneWidth+32;
        int x=fits?(screen.right-width-paneWidth-16)/2:8;
        int y=(screen.bottom-height+36)/2;
        int left=fits?x+width+16:screen.right-paneWidth-9;
        MoveWindow(LabWindow(),x,y,false);
        loadSearches();
        LabPaletteOpen(&preview,"Preview",'P',"Scout Preview Prefs",'ScOt',
                       left,fits?y:y+156,paneWidth,fits?190:156,1,inspector);
        searches.click=clickSearch;
        LabPaletteOpen(&searches,"Saved Searches",'J',"Scout Searches Prefs",'ScOt',
                       fits?left:left-paneWidth-14,fits?y+214:y+156,paneWidth,fits?184:156,0,drawSaved);
    }
    if(wasVisible!=preview.visible){
        wasVisible=preview.visible;
        inspect(wasVisible&&matches?&rows[order[selected]]:NULL);
        LabPaletteRefresh(&preview);
    }
    return 10;
}

static void drawResults(void)
{
    int w=width;
    int type=w-340,creator=w-275,size=w-204,forks=w-100;
    int start[]={12,type,creator,size,forks,w-12};
    const char *titles[]={"Name","Type","Creator","Total bytes","Forks"};
    bevel(10,topRow-22,w-20,24+pitch*page,shade,1);
    font(10,bold,ink);
    for(int i=0;i<5;++i){
        bevel(start[i],topRow-20,start[i+1]-start[i],20,FamilyMist,0);
        label(start[i]+8,topRow-6,titles[i]);
    }
    for(int i=0;i<page;++i){
        int idx=first+i,y=topRow+i*pitch;
        int active=idx<matches && idx==selected;
        boxFill(12,y,w-40,pitch,active?labSelection(0):i%2?0xeff4fa:paper);
        if(idx>=matches) continue;
        Entry *e=&rows[order[idx]];
        pageIcon(19,y+2,1,kind(e));
        font(12,0,active?labSelection(1):ink);
        clipped(39,y+14,type-46,e->name);
        font(10,0,active?labSelection(1):muted);
        label(type+8,y+14,e->type[0]?e->type:"----");
        label(creator+8,y+14,e->creator[0]?e->creator:"----");
        font(10,0,active?labSelection(1):ink);
        number(forks-8,y+14,e->data+e->resource);
        meter(forks+8,y+5,56,10,e->data,e->resource);
    }
    if(!matches){
        int y=topRow+pitch*page/2;
        font(12,bold,ink); label(w/2-61,y-5,"No matching files");
        font(10,0,muted);
        label(w/2-125,y+15,count?"Check the name, channel and fork setting.":"Choose a different folder or rescan this one.");
    }
}

static void drawSelection(unsigned long fg)
{
    int y=topRow+pitch*page+9;
    char buf[128];
    bevel(10,y,width-20,49,FamilyMist,1);
    if(matches){
        Entry *e=&rows[order[selected]];
        pageIcon(20,y+8,2,kind(e));
        font(12,bold,ink); clipped(55,y+20,width-380,e->name);
        font(10,0,muted);
        sprintf(buf,"Selection %d of %d",selected+1,matches);
        clipped(55,y+36,width-380,e->parent?folders[e->parent].path:buf);
        for(int i=0;i<2;++i){
            int baseline=y+19+i*17;
            bevel(width-315,baseline-9,11,11,i?grape:sea,1);
            font(10,0,ink); label(width-298,baseline,i?"Res. bytes":"Data bytes");
            number(width-156,baseline,i?e->resource:e->data);
        }
    }else{
        font(12,0,muted); label(24,y+29,"No selection");
    }
    familyRule(0,height-29,width);
    font(10,bold,fg); sprintf(buf,"%d of %d files",matches,count);
    label(13,height-10,buf);
    font(10,0,fg);
    if(error&&*statusLine)snprintf(buf,sizeof buf,"Partial: %.90s",statusLine);
    else if(error==-32000)strcpy(buf,"Partial: 256 entries. Choose a smaller folder.");
    else if(error==-32002)strcpy(buf,"Partial: long path. Choose a deeper folder.");
    else if(error) sprintf(buf,"Partial scan (%d)   %.60s",error,statusLine);
    else if(*statusLine) strcpy(buf,statusLine);
    else sprintf(buf,"Scan %lu    Use the arrow keys to select a file.",scans);
    clipped(122,height-10,width-358,buf);
}

static void draw(void)
{
    unsigned long fg=LabText(),bg=LabSurface();
    TextMode(srcOr);
    boxFill(0,0,width,height,bg);
    drawSearch(fg,bg);
    drawResults();
    drawSelection(fg);
}

static void action(int id){
    if(id==SaveSearch||id==ForgetSearch){
        changeSaved(id==ForgetSearch);loadSearches();
        LabPaletteShow(&searches);LabPaletteRefresh(&searches);repaint(first);
    }
    if(id==BothForks)filterRows();
    if(id==ClearName)edit(27);
    if(id==Location)choose();
    if(id==SearchDesktop)searchDesktop();
    if(id==Rescan)refresh();
    if(id==ExportResults)saveResults();
    if(id==ShowFile||id==SendPane)showFile(id==SendPane);
    if(id==Subfolders){tree=!tree;updateMenus();refresh();}
    if(id==SizeFilter){sizeFilter=(sizeFilter+1)%4;updateMenus();filterRows();}
    if(id==AgeFilter){ageFilter=(ageFilter+1)%4;updateMenus();filterRows();}
    if(id==ResetFilters){
        tree=sizeFilter=ageFilter=channel=0;
        LabSet(BothForks,0);EditSet("");query[0]=0;
        updateMenus();refresh();
    }
    if(id==FindQuery)EditCommand(FieldSelect);
    if(id>=FieldCut&&id<=FieldClear){EditCommand(id);changed();}
    if(id>=AllFiles&&id<=Resources){channel=id-AllFiles;filterRows();}
    if(id==ScrollResults)repaint(LabValue(id));
}
static void click(Point p){
    if(p.v>=50&&p.v<94&&p.h>=10&&p.h<10+4*step&&(p.h-10)%step<step-3){
        action(AllFiles+(p.h-10)/step);
    }else if(p.v>=103&&p.v<126&&p.h>=117&&p.h<117+fieldWidth){
        EditClick(p);
    }else if(p.v>=topRow&&p.v<topRow+pitch*page&&p.h>=12&&p.h<width-28){
        int row=first+(p.v-topRow)/pitch;
        if(row<matches)reveal(row);
    }
}
int main(void){
    static const LabItem menu[]={
        {"Rescan",'R',Rescan},{"Export...",'S',ExportResults},{"Choose Folder...",'O',Location},
        {"Search Desktop",'D',SearchDesktop},{"Show in Finder",'E',ShowFile},{"Find...",'F',FindQuery},
        {"All Files",'1',AllFiles},{"Documents",'2',Documents},
        {"Applications",'3',Applications},{"Resources",'4',Resources},
        {"Include Subfolders",'U',Subfolders},{"Size: 100 KiB+",'L',SizeFilter},
        {"Modified: 24 hours",'T',AgeFilter},{"Reset Filters",'0',ResetFilters},
        {"Show in SheepCommander",'G',SendPane},
        {"Save Search",'K',SaveSearch},{"Remove Current Search",0,ForgetSearch},{"Toggle Both Forks",'B',BothForks},
        {"Quit",'Q',LabQuit},{NULL,0,0}
    };
    if(!LabBeginSized("Scout",&width,&height,624,408,menu))return 1;
    step=(width-17)/4;
    page=(height-248)/pitch;
    fieldWidth=width-353;
    if(!EditBegin(122,106,fieldWidth-10,sizeof query-1)||!EditCommands(EditAvailable))return 1;
    if(!LabButton(SearchDesktop,"Desktop",width-278,11,82)||
       !LabButton(Location,"Folder...",width-188,11,86)||
       !LabButton(Rescan,"Rescan",width-94,11,82)||
       !LabButton(ClearName,"Clear",width-225,103,64)||
       !LabCheck(BothForks,"Both forks > 0",width-148,105,138)||
       !LabButton(ShowFile,"Show in Finder",width-144,topRow+pitch*page+22,123)||
       !LabButton(SaveSearch,"Save Search",width-224,height-26,116)||
       !LabButton(ExportResults,"Export...",width-99,height-26,87)||
       !LabScroll(ScrollResults,width-28,topRow,page*pitch,page))return 1;
    refresh();
    AEEventHandlerUPP handoff=NewAEEventHandlerUPP(fromDisk);
    if(handoff&&AEInstallEventHandler('ScOt','find',handoff,0,false)){
        DisposeAEEventHandlerUPP(handoff);handoff=NULL;
    }
    LabRun((LabActions){draw,action,click,edit,idle});
    if(handoff&&!AERemoveEventHandler('ScOt','find',handoff,false))
        DisposeAEEventHandlerUPP(handoff);
    return 0;
}

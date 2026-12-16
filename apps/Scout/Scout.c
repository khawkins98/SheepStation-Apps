#include "Selection.h"
#include "Family.h"
#include <stdio.h>
#include "Forks.h"
#include "Reveal.h"
static Folder directory;
enum {limit=256,pitch=24,topRow=152,Rescan=1,ExportResults,Location,ShowFile,SelectQuery,FindQuery,ScrollResults};
static short width=710,height=440;
static int page,step,shift;
static char folder[256], query[32], statusLine[128];
static int channel, matches, order[limit], selected, cursorPos, selectAll;
static const char *names[]={"All Files","Documents","Applications","Resources"};
typedef struct { char name[256], type[5], creator[5]; unsigned long data, resource; } Entry;
static Entry rows[limit];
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
    strcpy(folder,"Application folder");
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
    for (index = 1; index <= limit+1; ++index) {
        Str255 name;
        CInfoPBRec pb;
        HFileInfo *f = &pb.hFileInfo;
        Entry *row;
        memset(&pb,0,sizeof pb);
        f->ioVRefNum = directory.vol;
        f->ioDirID = directory.id;
        f->ioFDirIndex = index;
        f->ioNamePtr = name;
        err = PBGetCatInfoSync(&pb);
        if (err == fnfErr) return noErr;
        if (err) return err;
        if (index > limit) return -32000;
        if (f->ioFlAttrib & 0x10) continue;
        if (f->ioFlLgLen < 0 || f->ioFlRLgLen < 0 ||
            dataBytes > 0xffffffffUL - f->ioFlLgLen ||
            resourceBytes > 0xffffffffUL - f->ioFlRLgLen) return -32001;
        row = &rows[count++];
        memcpy(row->type,&f->ioFlFndrInfo.fdType,4);
        memcpy(row->creator,&f->ioFlFndrInfo.fdCreator,4);
        memcpy(row->name,name+1,name[0]);
        row->name[name[0]] = 0;
        row->data = f->ioFlLgLen;
        row->resource = f->ioFlRLgLen;
        dataBytes += row->data;
        resourceBytes += row->resource;
    }
    return -32000;
}

static int maximum(void) { return matches>page?matches-page:0; }

static void repaint(int pos)
{
    first=pos<0?0:pos>maximum()?maximum():pos;
    LabRange(ScrollResults,first,maximum());
    LabRefresh();
}

static void reveal(int pos)
{
    if (!matches) { selected=0; repaint(0); return; }
    selected=pos<0?0:pos>=matches?matches-1:pos;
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
    matches=0;
    statusLine[0]=0;
    for (i=0;i<count;++i) {
        Entry *e=&rows[i];
        int app=!strcmp(e->type,"APPL");
        if ((channel==1 && app) || (channel==2 && !app) || (channel==3 && !e->resource)) continue;
        if (contains(e->name)) order[matches++]=i;
    }
    first=0;
    reveal(0);
}

static void refresh(void)
{
    error=scan();
    filterRows();
}

static void choose(void)
{
    OSErr e=chooseFolder(&directory,"Choose a folder to search");
    if (!e) { refresh(); return; }
    if (e==userCanceledErr) strcpy(statusLine,"Folder unchanged.");
    else sprintf(statusLine,"Cannot open folder (%d).",e);
    repaint(first);
}

static void showFile(void)
{
    if (!matches) strcpy(statusLine,"No matching files.");
    else {
        OSErr e=LabReveal(directory.vol,directory.id,rows[order[selected]].name);
        if (e) sprintf(statusLine,"Finder selection failed (%d).",e);
        else strcpy(statusLine,"Selection verified in Finder.");
    }
    repaint(first);
}

/* Each bounded catalog row fits 255 name bytes, two four-character
   signatures, two 32-bit sizes and separators. Keep the report off the stack. */
static char report[limit*320+1024];

static void saveResults(void)
{
    int i;
    OSErr err;
    char *p=report;
    p+=sprintf(p,"Scout search results\rFolder\t%s\rChannel\t%s\rName contains\t%s\rMatches\t%d\r",folder,names[channel],query,matches);
    if (error) p+=sprintf(p,"Partial scan\t%d\r",error);
    p+=sprintf(p,"\rName\tType\tCreator\tData bytes\tResource bytes\tTotal bytes\r");
    for (i=0;i<matches;++i) {
        Entry *e=&rows[order[i]];
        p+=sprintf(p,"%s\t%.4s\t%.4s\t%lu\t%lu\t%lu\r",e->name,e->type,e->creator,e->data,e->resource,e->data+e->resource);
    }
    err=LabSaveText("Scout Results",report);
    if (err==userCanceledErr) strcpy(statusLine,"Export canceled.");
    else if (err==dupFNErr) strcpy(statusLine,"Choose a new name. File already exists.");
    else if (err) sprintf(statusLine,"Export failed (error %d).",err);
    else sprintf(statusLine,"Exported %d result%s.",matches,matches==1?"":"s");
    repaint(first);
}

static void edit(int c)
{
    int n=strlen(query);
    if (c==30 || c==31) { reveal(selected+(c==30?-1:1)); return; }
    if (c==13 || c==3) { refresh(); return; }
    if (c==28 || c==29) {
        if (selectAll) cursorPos=c==28?0:n;
        else if (c==28 && cursorPos) --cursorPos;
        else if (c==29 && cursorPos<n) ++cursorPos;
        selectAll=0;
        repaint(first);
        return;
    }
    if (c!=27 && c!=8 && c<32) return;
    if (selectAll || c==27) {
        selectAll=cursorPos=n=0;
        query[0]=0;
    }
    if (c==8) {
        if (cursorPos) {
            memmove(query+cursorPos-1,query+cursorPos,n-cursorPos+1);
            --cursorPos;
        }
    } else if (c==127) {
        if (cursorPos<n) memmove(query+cursorPos,query+cursorPos+1,n-cursorPos);
    } else if (c>=32 && n<31) {
        memmove(query+cursorPos+1,query+cursorPos,n-cursorPos+1);
        query[cursorPos++]=c;
    }
    filterRows();
}

static void circle(int x,int y,int radius,unsigned long rgb)
{
    Rect r;
    SetRect(&r,x-radius,y-radius,x+radius,y+radius);
    color(rgb); PaintOval(&r);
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

static void draw(void)
{
    int i,y,x;
    char buf[128];
    TextMode(srcOr);
    unsigned long fg=LabText(),bg=LabSurface();
    boxFill(0,0,width,height,bg);
    familyBar(132,130,"Scout","File search");
    font(10,0,fg);clipped(12,60,117,folder);
    for(i=0;i<4;i++){
        x=136+i*step;
        bevel(x,5,step-3,56,i==channel?FamilySky:bg,i==channel);
        channelIcon(x+step/2,24,i);
        font(10,bold,i==channel?paper:fg);
        label(x+(step-TextWidth((Ptr)names[i],0,strlen(names[i])))/2,55,names[i]);
    }
    familyRule(0,66,width);
    font(12,bold,fg);label(15,98,"Name");
    bevel(68,79,398-shift,27,paper,1);
    font(12,0,ink);
    TextFont(4); /* Fit all 31 bytes even on the compact desktop. */
    if (selectAll) boxFill(75,84,TextWidth(query,0,strlen(query)),17,labSelection(0));
    if(selectAll)color(labSelection(1));
    if (!*query) {
        font(12,0,0x858585); label(80,97,"Type to search this folder");
    } else label(75,97,query);
    if (!selectAll) boxFill(75+TextWidth(query,0,cursorPos),84,1,17,ink);
    if (*query) {
        circle(451-shift,92,8,0x78838e);
        for (i=-3;i<=3;i++) {
            boxFill(451-shift+i,92+i,1,1,paper); boxFill(451-shift+i,92-i,1,1,paper);
        }
    }
    bevel(12,126,456-shift,28+pitch*page,0x999999,1);
    bevel(14,128,250-shift,24,FamilyMist,0);
    bevel(264-shift,128,83,24,FamilyMist,0);
    bevel(347-shift,128,119,24,FamilyMist,0);
    font(10,bold,ink); label(24,144,"File name"); label(275-shift,144,"Type"); label(360-shift,144,"Size in bytes");
    for (i=0;i<page;++i) {
        int idx=first+i;
        Entry *e;
        y=topRow+i*pitch;
        boxFill(14,y,436-shift,pitch,i%2?0xeff4fa:paper);
        if (idx>=matches) continue;
        e=&rows[order[idx]];
        if (idx==selected) {
            boxFill(14,y,436-shift,pitch,labSelection(0));

        }
        pageIcon(24,y+4,1,kind(e));
        font(12,0,idx==selected?labSelection(1):ink); clipped(46,y+16,209-shift,e->name);
        font(10,0,idx==selected?labSelection(1):muted); label(275-shift,y+16,e->type[0]?e->type:"----");
        font(12,0,idx==selected?labSelection(1):ink); number(439-shift,y+16,e->data+e->resource);
    }
    if (!matches) {
        font(12,bold,ink); label(163-shift/2,232,"No matching files");
        font(10,0,muted); label(126-shift/2,257,"Try a shorter name or another channel.");
    }
    bevel(481-shift,126,216,28+pitch*page,FamilyMist,1);
    bevel(483-shift,128,212,24,paper,0);
    font(10,bold,ink); label(495-shift,144,"File inspector");
    if (matches) {
        Entry *e=&rows[order[selected]];
        pageIcon(566-shift,159,4,kind(e));
        font(12,bold,ink);
        x=TextWidth(e->name,0,strlen(e->name));
        clipped(x>184?496-shift:589-shift-x/2,238,185,e->name);
        font(10,0,muted);
        sprintf(buf,"Type  %.4s     Creator  %.4s",e->type[0]?e->type:"----",e->creator[0]?e->creator:"----");
        label(589-shift-TextWidth(buf,0,strlen(buf))/2,256,buf);
        bevel(496-shift,266,186,2,shade,1);
        meter(497-shift,276,184,14,e->data,e->resource);
        for (i=0;i<2;++i) {
            y=309+i*18;
            boxFill(498-shift,y-9,9,9,i?grape:sea); color(ink);
            label(513-shift,y,i?"Resource":"Data");
            font(10,0,ink); number(680-shift,y,i?e->resource:e->data);
        }
        sprintf(buf,"%d of %d",selected+1,matches);
        font(10,0,muted); label(589-shift-TextWidth(buf,0,strlen(buf))/2,topRow+pitch*page-8,buf);
    }
    familyRule(0,height-34,width);
    font(10,bold,fg);sprintf(buf,"%d of %d files",matches,count);
    label(15,height-13,buf);
    font(10,0,fg);
    if(error)sprintf(buf,"Partial scan (%d)",error);
    else if(*statusLine)strcpy(buf,statusLine);
    else sprintf(buf,"Scan %lu    /    Command-E shows the selection in Finder",scans);
    clipped(152,height-13,width-167,buf);
}

static void action(int id){
    if(id==Location)choose();
    if(id==Rescan)refresh();
    if(id==ExportResults)saveResults();
    if(id==ShowFile)showFile();
    if(id==SelectQuery||id==FindQuery){selectAll=1;repaint(first);}
    if(id==ScrollResults)repaint(LabValue(id));
}
static void click(Point p){
    if(p.v>=5&&p.v<62&&p.h>=136&&p.h<136+4*step){
        channel=(p.h-136)/step;filterRows();
    }else if(p.v>=79&&p.v<106&&p.h>=68&&p.h<466-shift){
        if(p.h>=441-shift)edit(27);
        else{
            int n=strlen(query);
            selectAll=cursorPos=0;
            font(12,0,ink);TextFont(4);
            while(cursorPos<n&&75+TextWidth(query,0,cursorPos+1)<=p.h+3)++cursorPos;
            repaint(first);
        }
    }else if(p.v>=topRow&&p.v<topRow+pitch*page&&p.h>=14&&p.h<450-shift){
        int row=first+(p.v-topRow)/pitch;
        if(row<matches)reveal(row);
    }
}
int main(void){
    static const LabItem menu[]={
        {"Rescan",'R',Rescan},{"Export...",'S',ExportResults},{"Choose Folder...",'O',Location},
        {"Show in Finder",'E',ShowFile},{"Select All",'A',SelectQuery},{"Find...",'F',FindQuery},
        {"Quit",'Q',LabQuit},{NULL,0,0}
    };
    if(!LabBeginSized("Scout",&width,&height,624,408,menu))return 1;
    shift=710-width;step=(width-144)/4;page=(height-190)/pitch;
    if(!LabButton(Location,"Folder...",478-shift,81,70)||
       !LabButton(Rescan,"Rescan",555-shift,81,66)||
       !LabButton(ExportResults,"Export...",628-shift,81,71)||
       !LabScroll(ScrollResults,450-shift,topRow,page*pitch,page))return 1;
    refresh();
    LabRun((LabActions){draw,action,click,edit,NULL});
    return 0;
}

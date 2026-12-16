#pragma once
/* Indices follow the approved offers, skipping the historical Monitor 1 and 2. */
enum { PageSize=5, Groups=5 };
#include "Scenes.h"
_Static_assert(sizeof scenes/sizeof scenes[0]==Groups*82*37,"Check the collection strip");
static const struct {const char *name,*line;} groups[]={
    {"All Apps","From the desktop to the print shop"},
    {"File Cabinet","Find it, compare it and keep both forks."},
    {"Workbench","Write a script or look inside your Mac."},
    {"Sound","From a sound check to opening night"},
    {"Print Shop","Check the job before it goes to press."}
};
/* Catalog introductions describe everyday uses. Release notes stay tied to
   the exact package revision, including the three Monitor versions. */
static const char *const intro[Apps][4]={
    {"Where did the memory go?","Sort open applications","by memory use, then save","a snapshot for later."},
    {"Follow a large folder","down to the files inside.","Save a scan and compare","it after a cleanup."},
    {"Jump to the line that","stopped a script. Find","the same phrase elsewhere","before saving a copy."},
    {"Run a list of commands","and keep the transcript.","Open a disk report in","SheepDisk for a closer look."},
    {"Put two folders side by","side. Compare the files","and check both forks","after copying."},
    {"Pack a classic Mac file","with its Finder details.","Restore a copy without","losing its resource fork."},
    {"Bring in a list of files","from a trusted source.","Check each download","against its SHA-256 hash."},
    {"Hunt for a file by name.","Reveal it in the Finder","or save the matches as","a list for later."},
    {"Try a short AppleScript","and read its reply. Use","the script editor to make","changes between runs."},
    {"Listen to a WAV file or","generate a test tone.","Watch the waveform as","the sound plays."},
    {"Line up the music and","write a note for each cue.","Try a rehearsal with the","three clips in Cues."},
    {"Scan the job folder for","possible printing problems.","Save a report to review","with the print shop."},
    {"Page through a report","from PressCheck. Review","the files in a print job","before handing it off."},
    {"Practice an upgrade with","two copies of SheepMonitor.","Stage a release and try","recovering the last one."}
};
static const int shelf[Apps]={2,1,2,2,1,1,1,1,2,3,3,4,4,2};
static const unsigned long tint[]={0xd7e6ea,0xe6e4cc,0xe6dcec,0xf2e1d5,0xd3e6dc};
static char query[16],receiptCaption[50];
static int hits[Apps],found,cursor,zoom,available,preview;
static unsigned short pixels[216*360];

static void loadPreview(const char *name){
    Folder f;
    preview=0;
    if(depotFolder("Previews",0,&f))return;
    FSSpec file=childSpec(f,name);
    CInfoPBRec pb;
    short ref;
    if(fileInfo(&file,&pb)||is_directory(&pb)||pb.hFileInfo.ioFlLgLen!=sizeof pixels||
       FSpOpenDF(&file,fsRdPerm,&ref))return;
    OSErr e=readExact(ref,pixels,sizeof pixels);
    preview=!closeRef(&ref,e);
}
static void picture(const unsigned short *src,int width,int height,int x,int y,int step){
    /* Decode only fixed-size color words. No PICT commands or file-provided dimensions. */
    for(int j=0;j<height;j+=step){
        const unsigned short *scan=src+j*width;
        for(int i=0,k;i<width;i=k){
            unsigned long v=scan[i];
            for(k=i+step;k<width&&scan[k]==v;k+=step){}
            unsigned long rgb=((v>>10&31)*255/31<<16)|((v>>5&31)*255/31<<8)|(v&31)*255/31;
            boxFill(x+i/step,y+j/step,(k-i)/step,1,rgb);
        }
    }
}
static int lowerASCII(int c){return c>='A'&&c<='Z'?c+32:c;}
static int matches(const char *text){
    for(;*text;text++){
        int i=0;
        while(query[i]&&lowerASCII(text[i])==lowerASCII(query[i]))i++;
        if(!query[i])return 1;
    }
    return 0;
}
static void browse(int group,int app){
    category=group;
    found=cursor=zoom=0;
    for(int i=0;i<Apps;i++){
        const Release *r=&releases[FirstOffer+i];
        if(group&&shelf[i]!=group)continue;
        char description[160];
        snprintf(description,sizeof description,"%s %s %s %s",
                 intro[i][0],intro[i][1],intro[i][2],intro[i][3]);
        if(!matches(r->name)&&!matches(description)&&!matches(r->summary)&&!matches(r->notes))continue;
        if(i==app)cursor=found;
        hits[found++]=i;
    }
    LabVisible(ReviewButton,found!=0);
    if(found){
        selection=hits[cursor];
        const Release *r=&releases[FirstOffer+selection];
        Folder f;
        RecordV1 rec;
        OSErr e=depotFolder("Installed",0,&f);
        if(!e)e=installed(f,r->name,0,&rec,0);
        available=e==fnfErr||(!e&&read32(rec.head+68)<r->version);
        if(e)strcpy(receiptCaption,e==fnfErr?"Available":"Check receipt");
        else sprintf(receiptCaption,"Receipt for version %lu",(unsigned long)read32(rec.head+68));
        loadPreview(r->name);
    }
    LabRefresh();
}
static void openFeature(void){
    if(!found)return;
    chooseFeature=0;
    featured=&releases[FirstOffer+selection];
    navigate(Updates);
}
static void moveCursor(int i){
    if(i>=0&&i<found)browse(category,hits[i]);
}
static void enlarge(void){
    zoom=!zoom;
    LabVisible(ReviewButton,!zoom);
    LabRefresh();
}
static void searchKey(int c){
    int n=strlen(query);
    if(zoom){enlarge();return;}
    if(c==28&&category)browse(category-1,-1);
    else if(c==29&&category+1<Groups)browse(category+1,-1);
    else if(c==30)moveCursor(cursor-1);
    else if(c==31)moveCursor(cursor+1);
    else if(c==13||c==3)openFeature();
    else if(c==27){query[0]=0;browse(0,-1);}
    else if(c==8&&n){query[n-1]=0;browse(category,-1);}
    else if(c>=32&&c<127&&n<15){query[n]=c;query[n+1]=0;browse(category,-1);}
}
static void discoverClick(Point p){
    int x=p.h,y=p.v,start=cursor/PageSize*PageSize;
    if(zoom){enlarge();return;}
    if(x>=12&&x<472&&y>=9&&y<75)browse((x-12)/92,-1);
    if(x>=12&&x<209){
        if(y>=89&&y<115&&x>=182)searchKey(27);
        if(y>=118&&y<308)moveCursor(start+(y-118)/38);
        if(y>=318&&y<340&&x<88)moveCursor(start-PageSize);
        if(y>=318&&y<340&&x>=133)moveCursor(start+PageSize);
    }
    if(!found)return;
    if(preview&&x>=232&&x<412&&y>=157&&y<287)enlarge();
    if(x>=234&&x<414&&y>=308&&y<333){
        featured=&releases[FirstOffer+selection];chooseFeature=1;navigate(Updates);
    }
}
static void emblem(int x,int y,int index){
    Rect mark;SetRect(&mark,x,y,x+32,y+32);
    PlotIconID(&mark,0,0,index);
}
static void pager(int x,int y,int width,int first,int size,int limit){
    char s[32];
    int right=x+width-76;
    bevel(x,y,76,21,LabSurface(),0);bevel(right,y,76,21,LabSurface(),0);
    font(10,bold,first?LabText():0x909090);label(x+13,y+15,"Previous");
    font(10,bold,first+size<limit?LabText():0x909090);label(right+22,y+15,"Next");
    sprintf(s,"%d / %d",first/size+1,(limit+size-1)/size);
    font(10,0,ink);label(x+(width-TextWidth((Ptr)s,0,strlen(s)))/2,y+15,s);
}
static void categories(void){
    for(int i=0;i<Groups;i++){
        int x=12+92*i;
        const char *name=groups[i].name;
        bevel(x,9,90,66,i==category?0x476780:LabSurface(),i==category);
        picture(scenes+i*82*37,82,37,x+4,13,1);
        font(10,bold,i==category?paper:LabText());
        label(x+45-TextWidth((Ptr)name,0,strlen(name))/2,66,name);
    }
    font(14,bold,LabText());label(492,28,"SheepPkg");
}
static void paintFeature(void){
    char s[80];
    int start=cursor/PageSize*PageSize;
    bevel(11,89,198,258,paper,1);
    bevel(12,90,196,25,0xf0f4f6,1);
    font(11,0,query[0]?ink:muted);label(21,107,query[0]?query:"Type to search...");
    if(query[0])label(189,107,"x");
    for(int j=start;j<found&&j<start+PageSize;j++){
        int i=hits[j],y=118+(j-start)*38;
        boxFill(13,y,194,37,j==cursor?0x476780:paper);
        emblem(17,y+2,130+i);
        font(11,bold,j==cursor?paper:ink);label(56,y+22,releases[FirstOffer+i].name);
    }
    if(found>PageSize)pager(13,318,194,start,PageSize,found);
    else{
        sprintf(s,"%d application%s",found,found==1?"":"s");
        font(11,0,muted);label(24,333,s);
    }
    bevel(218,90,395,257,paper,1);
    if(!found){
        font(14,bold,ink);label(242,151,"No matching applications");
        font(12,0,muted);label(242,182,"Press Escape to show all applications.");return;
    }
    if(zoom){
        picture(pixels,360,216,235,99,1);font(11,0,muted);label(235,335,"Click to return to the application.");return;
    }
    const Release *r=&releases[FirstOffer+selection];
    boxFill(220,92,391,54,tint[category]);
    emblem(233,103,130+selection);
    font(15,bold,ink);label(276,115,r->name);
    font(10,0,muted);label(277,134,groups[category].line);
    sprintf(s,"Version %lu",r->version);label(525,116,s);
    if(preview){
        picture(pixels,360,216,232,158,2);
        font(10,0,muted);label(232,282,"Click picture to enlarge");
    }else{font(11,0,muted);label(238,212,"Preview unavailable");}
    font(11,0,ink);
    for(int i=0;i<4;i++)label(425,170+i*15,intro[selection][i]);
    boxFill(425,226,171,1,0xc9d1d6);
    font(10,bold,muted);label(425,244,receiptCaption);
    font(10,0,ink);sprintf(s,"%lu K package",(r->bytes+1023)/1024);label(425,262,s);
    label(425,280,"PowerPC, Mac OS 9.2");
    boxFill(232,295,364,1,0xc9d1d6);
    bevel(234,308,180,23,LabSurface(),0);
    font(12,0,LabText());label(262,324,available?"Review Install...":"Review Status...");
}

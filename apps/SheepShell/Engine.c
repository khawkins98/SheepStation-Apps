#include "Engine.h"
#include "Station.h"
#include <Multiverse.h>
#include "CatalogUsage.h"
#include <stdint.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* Fixed budgets for the synchronous UI. A slow disk may still block a single
   File Manager call. Do not retry failed reads or chase Finder aliases. */
enum {
    kLine = 90, kMaxLines = 64, kCommand = 511, kPath = 511,
    kArgs = 8, kVisits = 256, kDepth = 8, kRead = 8192,
    kRoots = 32, kParents = 32, kRootID = 2,
    kNotDir = -31001, kLongPath = -31002, kNoVolume = -31003,
    kAboveRoot = -31004, kTooDeep = -31005
};

typedef struct { short volume; int32_t id; } Location;
typedef struct {
    Location parent;
    int32_t folderID;
    char name[256], type[5], creator[5];
    int32_t data, resource;
    int folder;
} Item;

static Location home, cwd;
static short (*revealCallback)(short,long,const char *);
void ShellSetReveal(short (*callback)(short,long,const char *)){revealCallback=callback;}
static char currentPath[kPath+1];
static OSErr initError;
static void (*output)(const char *);
static int lines, truncated, pipeFold;
static const char *pipePattern;
static int contains(const char *s,size_t len,const char *pattern,int insensitive);

/* A Mac filename or type code may contain control bytes. They must never
   turn a single catalog record into multiple terminal lines. */
static void sendBytes(const char *text, size_t n)
{
    char line[kLine+1];
    if (pipePattern && !contains(text,n,pipePattern,pipeFold)) return;
    do {
        size_t i, take=n>kLine?kLine:n;
        if (lines>=kMaxLines) { truncated=1; return; }
        for (i=0;i<take;i++) {
            unsigned char c=(unsigned char)text[i];
            line[i]=(c<32 || c==127)?' ':text[i];
        }
        line[take]=0;
        output(line);
        ++lines;
        text+=take;
        n-=take;
    } while (n);
}

static void message(int warning,const char *fmt,...)
{
    char s[kPath+192];
    int n;
    va_list ap;
    const char *saved=pipePattern;
    va_start(ap,fmt);
    n=vsnprintf(s,sizeof s,fmt,ap);
    va_end(ap);
    if (n<0 || (size_t)n>=sizeof s) {
        sendBytes("Record too long.",16);
        return;
    }
    if (warning) pipePattern=NULL;
    sendBytes(s,(size_t)n);
    pipePattern=saved;
}

#define say(...) message(0,__VA_ARGS__)
#define warnLine(...) message(1,__VA_ARGS__)

static void problem(const char *what, OSErr err)
{
    const char *why;
    switch (err) {
        case fnfErr: why="File not found"; break;
        case dirNFErr: why="Folder not found"; break;
        case kNotDir: why="Expected a folder"; break;
        case kLongPath: why="Path or name too long"; break;
        case kAboveRoot: why="Already at volume root"; break;
        case kNoVolume: why="Volume not found"; break;
        case kTooDeep: why="Too many path components"; break;
        default: warnLine("%s: File Manager error %d",what,err); return;
    }
    warnLine("%s: %s",what,why);
}

static unsigned char fold(unsigned char c)
{
    return c>='A' && c<='Z' ? (unsigned char)(c-'A'+'a') : c;
}

static int contains(const char *s, size_t len, const char *pattern, int insensitive)
{
    size_t i,j,n=strlen(pattern);
    for (i=0;i+n<=len;++i) {
        for (j=0;j<n;++j) {
            unsigned char a=s[i+j], b=pattern[j];
            if (insensitive ? fold(a)!=fold(b) : a!=b) break;
        }
        if (j==n) return 1;
    }
    return 0;
}

/* Only '*' and '?' are metacharacters. A plain pattern is a substring.
   Track the last star so repeated wildcards never recurse exponentially. */
static int matches(const char *s,const char *pattern)
{
    const char *star=NULL, *next=NULL;
    if (!strpbrk(pattern,"*?")) return contains(s,strlen(s),pattern,1);
    while (*s) {
        if (*pattern=='*') { star=++pattern; next=s; }
        else if (*pattern=='?' || fold(*s)==fold(*pattern)) { ++s; ++pattern; }
        else if (star) { s=++next; pattern=star; }
        else return 0;
    }
    while (*pattern=='*') ++pattern;
    return !*pattern;
}

static OSErr catalog(Location loc,short index,const char *name,Item *out)
{
    CInfoPBRec pb;
    HFileInfo *f=&pb.hFileInfo;
    Str255 pname;
    OSErr err;
    size_t n=name?strlen(name):0;
    if (n>255) return kLongPath;
    pname[0]=(unsigned char)n;
    if (n) memcpy(pname+1,name,n);
    memset(&pb,0,sizeof pb);
    f->ioVRefNum=loc.volume;
    f->ioNamePtr=pname;
    f->ioDirID=loc.id;
    f->ioFDirIndex=index;
    err=PBGetCatInfoSync(&pb);
    if (err) return err;
    memset(out,0,sizeof *out);
    out->parent=loc;
    memcpy(out->name,pname+1,pname[0]);
    out->folder=(f->ioFlAttrib & 0x10)!=0;
    if (out->folder) {
        out->folderID=pb.dirInfo.ioDrDirID;
        if (index==-1) out->parent.id=pb.dirInfo.ioDrParID;
    } else {
        out->data=f->ioFlLgLen;
        out->resource=f->ioFlRLgLen;
        memcpy(out->type,&f->ioFlFndrInfo.fdType,4);
        memcpy(out->creator,&f->ioFlFndrInfo.fdCreator,4);
    }
    return noErr;
}

static Location child(const Item *it)
{
    Location loc={it->parent.volume,it->folderID};
    return loc;
}

static OSErr describe(Location loc,char *result)
{
    int i;
    size_t used=0;
    result[0]=0;
    for (i=0;i<kParents;++i) {
        Item it;
        size_t n;
        OSErr e=catalog(loc,-1,NULL,&it);
        if (e) return e;
        if (!it.folder) return kNotDir;
        n=strlen(it.name);
        if (n+used+1>kPath) return kLongPath;
        memmove(result+n+1,result,used+1);
        memcpy(result,it.name,n);
        result[n]=':';
        used+=n+1;
        if (loc.id==kRootID) return noErr;
        loc=it.parent;
    }
    return kTooDeep;
}

void ShellInit(void)
{
    ProcessSerialNumber me={0,kCurrentProcess};
    ProcessInfoRec pi;
    FSSpec app;
    memset(&pi,0,sizeof pi);
    pi.processInfoLength=sizeof pi;
    pi.processAppSpec=&app;
    initError=GetProcessInformation(&me,&pi);
    if (!initError) {
        home.volume=app.vRefNum;
        home.id=app.parID;
        cwd=home;
        initError=describe(home,currentPath);
    }
    if (initError) strcpy(currentPath,"(folder unavailable)");
}

int ShellFolder(short *volume,int32_t *directory)
{
    if(initError)return initError;
    *volume=cwd.volume;*directory=cwd.id;return 0;
}

const char *ShellPath(void)
{
    return currentPath;
}

static OSErr rootByName(const char *wanted,Location *out)
{
    int i;
    size_t n=wanted?strlen(wanted):0;
    for (i=1;i<=kRoots;i++) {
        HParamBlockRec pb;
        Str255 name;
        OSErr err;
        memset(&pb,0,sizeof pb);
        pb.volumeParam.ioNamePtr=name;
        pb.volumeParam.ioVolIndex=i;
        err=PBHGetVInfoSync(&pb);
        if (err==-35 || err==fnfErr) return wanted?kNoVolume:noErr;
        if (err) return err;
        if (!wanted) {
            say("%c %.*s:",pb.volumeParam.ioVRefNum==cwd.volume?'*':' ',(int)name[0],(char *)name+1);
        } else if (name[0]==n && contains((char *)name+1,n,wanted,1)) {
            out->volume=pb.volumeParam.ioVRefNum;
            out->id=kRootID;
            return noErr;
        }
    }
    if (!wanted) warnLine("Stopped after %d volumes.",kRoots);
    return wanted?kNoVolume:noErr;
}

/* Leave slash untouched because it is a valid Classic filename byte.
   Leading ':' starts at cwd. Interior empty components climb one level. */
static OSErr resolve(const char *path,Item *out)
{
    Location loc=cwd;
    char copy[kPath+1], *part, *sep;
    int steps=0;
    OSErr err;
    if (!path || !*path) return fnfErr;
    if (strlen(path)>kPath) return kLongPath;
    strcpy(copy,path);
    part=copy;
    if (*part==':') ++part;
    else if (!strncmp(part,"~:",2) || !strcmp(part,"~")) {
        loc=home;
        part+=part[1]?2:1;
    } else if ((sep=strchr(part,':'))!=NULL) {
        *sep=0;
        err=rootByName(part,&loc);
        if (!err) part=sep+1;
        else if (err==kNoVolume) {
            /* Also accept a local folder as the first component when no
               mounted volume matches. Keep tab completion and execution
               consistent for both "Samples:" and "Samples:Notes". */
            err=catalog(loc,0,part,out);
            if (err==fnfErr) return kNoVolume;
            if (err) return err;
            if (!out->folder) return kNotDir;
            loc=child(out);
            part=sep+1;
        } else return err;
    }
    while (*part) {
        if (++steps>kParents) return kTooDeep;
        sep=strchr(part,':');
        if (sep) *sep=0;
        if (!*part || !strcmp(part,"..")) {
            if (loc.id==kRootID) return kAboveRoot;
            err=catalog(loc,-1,NULL,out);
            if (err) return err;
            loc=out->parent;
        } else if (strcmp(part,".")) {
            err=catalog(loc,0,part,out);
            if (err) return err;
            if (!sep) return noErr;
            if (!out->folder) return kNotDir;
            loc=child(out);
        }
        if (!sep) break;
        part=sep+1;
    }
    return catalog(loc,-1,NULL,out);
}

static void changeFolder(const char *path)
{
    char candidate[kPath+1];
    Item it;
    OSErr err=resolve(path,&it);
    if (!err && !it.folder) err=kNotDir;
    if (!err) err=describe(child(&it),candidate);
    if (err) { problem(path,err); return; }
    cwd=child(&it);
    strcpy(currentPath,candidate);
    say("%s",currentPath);
}

static int measurable(const Item *it)
{
    /* Classic compatibility fields can clamp large HFS+ forks. Avoid an
       exact total when a size is negative or at the signed ceiling. */
    return it->data>=0 && it->resource>=0 &&
           it->data<INT32_MAX && it->resource<INT32_MAX;
}

static void showItem(const Item *it,int forks)
{
    if (!forks) say("%s%s",it->name,it->folder?":":"");
    else if (it->folder) say("%10s %10s  DIR   %s:","-","-",it->name);
    else if (!measurable(it)) say("%10s %10s  %-4s  %s","?","?",it->type,it->name);
    else say("%10ld %10ld  %-4s  %s",(long)it->data,(long)it->resource,it->type,it->name);
}

static void details(const Item *it)
{
    if (it->folder) { say("%s:  Folder",it->name); return; }
    say("%s",it->name);
    say("Type: %-4s   Creator: %-4s",*it->type?it->type:"----",*it->creator?it->creator:"----");
    if (measurable(it))
        say("Data: %ld   Resource: %ld   Total: %lu bytes",(long)it->data,(long)it->resource,
            (unsigned long)it->data+it->resource);
    else warnLine("Fork lengths unavailable or outside classic range.");
}

/* Retro68's pinned newlib omits 64-bit printf support. Pass strings instead. */
static void decimal(uint64_t n, char out[21])
{
    char *p=out+20;
    *p=0;
    do { *--p='0'+n%10; n/=10; } while (n);
    memmove(out,p,(size_t)(out+21-p));
}

static void formatSize(uint64_t n,int human,char out[24])
{
    static const char *units[]={"B","KiB","MiB","GiB","TiB","PiB","EiB"};
    unsigned unit=0;
    uint64_t scale=1;
    if (!human) { decimal(n,out); return; }
    while (unit<6 && n/scale>=1024) { ++unit; scale*=1024; }
    if (!unit) snprintf(out,24,"%lu B",(unsigned long)n);
    else snprintf(out,24,"%lu.%lu %s",(unsigned long)(n/scale),
        (unsigned long)((n%scale)*10/scale),units[unit]);
}

#ifndef ENGINE_HOST_TEST
/* Apple FL07 / FL08 and SheepStation GuestSystemReport's PPC32 adapter.
   PBHGetVInfo's scaled block counts cannot establish true HFS+ capacity.
   The 68K register call must carry all of D0, D1 and A0 so that the trap
   runs synchronously with a stack parameter block. */
#pragma pack(push,2)
typedef struct {
    HVolumeParam legacy;
    UInt32 totalHi,totalLo,freeHi,freeLo;
} VolumeBlock;
#pragma pack(pop)
_Static_assert(TARGET_CPU_PPC && sizeof(void*)==4 && __BYTE_ORDER__==__ORDER_BIG_ENDIAN__,
               "Extended capacity requires Classic PPC32 CFM");
_Static_assert(__builtin_offsetof(HVolumeParam,pfiller2)==24 &&
               __builtin_offsetof(VolumeBlock,totalHi)==122 &&
               __builtin_offsetof(VolumeBlock,freeHi)==130 && sizeof(VolumeBlock)==138,
               "XVolumeParam layout");
extern long CallOSTrapUniversalProc(UniversalProcPtr trap, ProcInfoType info, ...);
enum {
    kVolumeCall=kRegisterBased | (kTwoByteCode << 4)
      | ((kFourByteCode | (kRegisterD0 << 2)) << 11)
      | ((kFourByteCode | (kRegisterD1 << 2)) << 16)
      | ((kFourByteCode | (kRegisterA0 << 2)) << 21)
};
_Static_assert(kVolumeCall==0x02671822,"Synchronous FSDispatch");

static int capacity(short ref,uint64_t *total,uint64_t *available)
{
    VolumeBlock pb;
    long attrs;
    if (Gestalt(gestaltFSAttr,&attrs) || !(attrs & (1L<<5))) return 0;
    memset(&pb,0,sizeof pb);
    pb.legacy.ioVRefNum=ref;
    if ((OSErr)CallOSTrapUniversalProc(GetOSTrapAddress(_FSDispatch),kVolumeCall,
             (UInt32)0x12,(UInt32)_FSDispatch,&pb)) return 0;
    *total=((uint64_t)pb.totalHi<<32)|pb.totalLo;
    *available=((uint64_t)pb.freeHi<<32)|pb.freeLo;
    return pb.legacy.ioVRefNum==ref && *total && *available<=*total;
}
#endif

static void diskFree(int human)
{
    short i;
    int width=human?11:20;
    say("%*s %*s %*s   Volume",width,"Size",width,"Used",width,"Free");
    for (i=1;i<=kRoots;i++) {
        HParamBlockRec pb;
        Str255 name;
        OSErr err;
        uint64_t total,available;
        char size[24]="?",used[24]="?",freeText[24]="?";
        memset(&pb,0,sizeof pb);
        pb.volumeParam.ioNamePtr=name;
        pb.volumeParam.ioVolIndex=i;
        err=PBHGetVInfoSync(&pb);
        if (err==-35 || err==fnfErr) return;
        if (err) { problem("df",err); return; }
        if (capacity(pb.volumeParam.ioVRefNum,&total,&available)) {
            formatSize(total,human,size);
            formatSize(total-available,human,used);
            formatSize(available,human,freeText);
        }
        say("%*s %*s %*s   %.*s:",width,size,width,used,width,freeText,
            (int)name[0],(char *)name+1);
    }
    warnLine("Stopped after %d volumes.",kRoots);
}

typedef struct { Location loc; int prefix; short index; } Frame;
static Usage usage;
static int scanning,compact;
#include "Map.h"
static void (*interactive)(const char *);

int ShellEnter(short volume,int32_t folder){
    Location next={volume,folder};
    char path[kPath+1];
    OSErr e=describe(next,path);
    if(e)return e;
    cwd=next;
    strcpy(currentPath,path);
    return 0;
}
void ShellInteractive(void (*sink)(const char *)){interactive=sink;}
int ShellScanning(void){return scanning;}

static void printUsage(void){
    char text[192],human[24];
    usageText(&usage,text,sizeof text);
    char *bytes=strchr(text,'\r');
    *bytes++=0;
    if(strcmp(usage.state,"Complete"))warnLine("%s",text);
    else say("%s",text);
    say("%s",bytes);
    if(compact){
        formatSize(usage.items[0].d+usage.items[0].r,1,human);
        say("Known total: %s",human);
    }
    if(usage.largest&&output==interactive){
        UsageNode *item=&usage.items[usage.largest];
        say("Largest known file: %s  (Command-D reveals it)",item->name);
    }
}
int ShellRevealLargest(void){
    if(scanning||!usage.largest||!revealCallback)return paramErr;
    UsageNode *v=&usage.items[usage.largest];
    long parent=usage.items[v->parent].id;
    Str255 name;name[0]=strlen(v->name);memcpy(name+1,v->name,name[0]);
    CInfoPBRec pb;memset(&pb,0,sizeof pb);
    pb.hFileInfo.ioVRefNum=usage.volume;pb.hFileInfo.ioDirID=parent;pb.hFileInfo.ioNamePtr=name;
    OSErr e=PBGetCatInfoSync(&pb);
    if(e)return e;
    if((pb.hFileInfo.ioFlAttrib&16)||pb.hFileInfo.ioDirID!=v->id)return fnfErr;
    return revealCallback(usage.volume,parent,v->name);
}
int ShellPollUsage(int cancel){
    if(!scanning)return 0;
    if(cancel)usageStop(&usage);
    usageStep(&usage,catalogItem,32);
    if(!usage.state)return usage.count;
    scanning=0;lines=truncated=0;output=interactive;
    printUsage();output=NULL;
    return 0;
}
/* Apple Events have a synchronous reply. Use independent storage to keep
   a script from replacing the last interactive Finder selection. */
static Usage scripted;
int ShellTreeReport(short volume,int32_t folder,char *text,int capacity){
    usageStart(&scripted,volume,folder,"");
    while(!scripted.state)usageStep(&scripted,catalogItem,32);
    usageText(&scripted,text,capacity);
    return 0;
}

enum { kList, kFind, kUsage };

/* Iterative DFS keeps the stack small on Classic. One entry budget covers
   the complete walk, even when the hierarchy is cyclic or changing. */
static void walk(const Item *root,int mode,int forks,const char *pattern,int human)
{
    Frame stack[kDepth+1];
    char path[kPath+1]="";
    int depth=0,visited=0,found=0,files=0,dirs=0,partial=0;
    uint64_t data=0,rsrc=0;
    if (mode==kList && forks) say("%10s %10s  Type  Name","Data","Resource");
    stack[0]=(Frame){child(root),0,1};
    while (depth>=0 && !truncated) {
        Frame *level=&stack[depth];
        Item it;
        OSErr err;
        size_t len;
        if (!root->folder) { it=*root; depth=-1; }
        else {
            err=catalog(level->loc,level->index++,NULL,&it);
            if (err==fnfErr) { --depth; continue; }
            if (err) { problem("Partial scan",err); partial=1; --depth; continue; }
        }
        if (++visited>kVisits) {
            warnLine("Partial scan: stopped after %d entries.",kVisits);
            partial=1;
            break;
        }
        if (mode==kList) { showItem(&it,forks); continue; }
        len=strlen(it.name)+level->prefix;
        if (len+it.folder>kPath || (it.folder && depth==kDepth)) {
            warnLine("Partial scan: path or depth limit at %s",it.name);
            partial=1;
            continue;
        }
        strcpy(path+level->prefix,it.name);
        if (it.folder) {
            path[len++]=':';
            path[len]=0;
            ++dirs;
            stack[++depth]=(Frame){child(&it),(int)len,1};
        } else if (mode==kUsage) {
            if (measurable(&it)) {
                ++files;
                data+=it.data;
                rsrc+=it.resource;
            } else {
                warnLine("Unknown fork sizes: %s",path);
                partial=1;
            }
        }
        if (mode==kFind && matches(it.name,pattern)) {
            ++found;
            say("%s",path);
        }
    }
    if (truncated) return;
    if (mode==kUsage) {
        char a[24],b[24],t[24];
        formatSize(data,human,a);
        formatSize(rsrc,human,b);
        formatSize(data+rsrc,human,t);
        say("%d files, %d folders%s",files,dirs,partial?" (partial)":"");
        say("Data: %s   Resource: %s   Total: %s%s",a,b,t,human?"":" logical bytes");
    } else if (mode==kFind) say("%d match%s%s",found,found==1?"":"es",partial?" (partial)":"");
    else if (!visited && !partial) say("(empty folder)");
}

static void readText(const Item *it,const char *pattern,int insensitive)
{
    /* A single bounded read followed by close avoids keeping refs open
       while output callbacks run. One extra byte detects truncated input. */
    static char buf[kRead+1];
    FSSpec spec;
    short ref;
    OSErr err,closed;
    LONGINT n=sizeof buf;
    size_t len=strlen(it->name);
    int i,cut,found=0;
    if (it->folder) { warnLine("Expected a text file."); return; }
    if (!len || len>=sizeof spec.name) { problem(it->name,kLongPath); return; }
    spec.vRefNum=it->parent.volume;
    spec.parID=it->parent.id;
    spec.name[0]=(unsigned char)len;
    memcpy(spec.name+1,it->name,len);
    err=FSpOpenDF(&spec,fsRdPerm,&ref);
    if (err) { problem(it->name,err); return; }
    err=FSRead(ref,&n,buf);
    closed=FSClose(ref);
    if (err && err!=eofErr) { problem(it->name,err); return; }
    if (closed) { problem(it->name,closed); return; }
    if (n<0 || n>(LONGINT)sizeof buf) { warnLine("Invalid read length."); return; }
    cut=n>kRead;
    if (cut) n=kRead;
    if (memchr(buf,0,n)) { warnLine("Binary data fork. Use file for details."); return; }
    i=0;
    while (i<n && !truncated) {
        int begin=i;
        while (i<n && buf[i]!='\r' && buf[i]!='\n') ++i;
        if (!pattern || contains(buf+begin,(size_t)(i-begin),pattern,insensitive)) {
            sendBytes(buf+begin,(size_t)(i-begin));
            ++found;
        }
        if (i<n && buf[i++]=='\r' && i<n && buf[i]=='\n') ++i;
    }
    if (cut) warnLine("Partial read: first %d bytes only.",kRead);
    if (!found && pattern && !cut) say("No matches.");
}

/* Quotes preserve spaces, including trailing spaces in Classic names. */
static int words(const char *s,char *dst,char **args)
{
    int argc=0, left=kCommand;
    while (*s) {
        char quote=0;
        if (*s==' ' || *s=='\t') {
            if (--left<0) return -1;
            ++s;
            continue;
        }
        if (argc>=kArgs) return -1;
        args[argc++]=dst;
        while (*s) {
            char c=*s;
            if (!quote && (c==' ' || c=='\t')) break;
            if (--left<0) return -1;
            if (quote && c==quote) quote=0;
            else if (!quote && (c=='\'' || c=='"')) quote=c;
            else *dst++=c;
            ++s;
        }
        if (quote) return -2;
        *dst++=0;
    }
    return argc;
}

static void run(int argc,char **argv)
{
    Item it;
    int i=1, mode=-1, forks=0, human=0, insensitive=0;
    char *cmd=argv[0];
    const char *path=".", *pattern=NULL;
    OSErr err;
    if (!strcmp(cmd,"station")) {
        if(argc!=1){warnLine("Usage: station");return;}
        char report[StationText];
        stationReport(report);
        say("%s",report);
        diskFree(1);
        return;
    }
    if (!strcmp(cmd,"volumes") && argc==1) {
        err=rootByName(NULL,NULL);
        if (err) problem("volumes",err);
        return;
    }
    if (!strcmp(cmd,"df")) {
        if (argc==1 || (argc==2 && !strcmp(argv[1],"-h"))) diskFree(argc==2);
        else warnLine("Usage: df [-h]");
        return;
    }
    if (initError) { problem("Shell startup",initError); return; }
    if (!strcmp(cmd,"pwd")) { say("%s",currentPath); return; }
    if (!strcmp(cmd,"cd")) {
        if (argc>2) warnLine("Usage: cd [folder]");
        else changeFolder(argc==1?"~":argv[1]);
        return;
    }
    if (!strcmp(cmd,"reveal")) {
        if (argc!=2) { warnLine("Usage: reveal path"); return; }
        if (!revealCallback) { warnLine("Finder unavailable."); return; }
        err=resolve(argv[1],&it);
        if (!err) err=revealCallback(it.parent.volume,it.parent.id,it.name);
        if (err) problem(argv[1],err);
        else say("Finder selection verified: %s",it.name);
        return;
    }
    if (!strcmp(cmd,"ls")) {
        mode=kList;
        if (argc>i && (!strcmp(argv[i],"--forks") || !strcmp(argv[i],"-l"))) { forks=1; ++i; }
        if (argc>i+1) { warnLine("Usage: ls [--forks] [folder]"); return; }
    } else if (!strcmp(cmd,"du")) {
        mode=kUsage;
        if (argc>i && !strcmp(argv[i],"-h")) { human=1; ++i; }
        if (argc>i+1) { warnLine("Usage: du [-h] [path]"); return; }
    } else if (!strcmp(cmd,"find")) {
        mode=kFind;
        pattern="*";
        if (argc==2 && (!strcmp(argv[i],".") || !strcmp(argv[i],":"))) path=argv[i++];
        if (argc>i+1 && strcmp(argv[i],"-name")) path=argv[i++];
        if (argc>i && !strcmp(argv[i],"-name")) ++i;
        if (argc==i+1) pattern=argv[i++];
        else if (argc!=i || !strcmp(argv[i-1],"-name")) {
            warnLine("Usage: find [folder] [-name] pattern");
            return;
        }
    } else if (!strcmp(cmd,"grep")) {
        if (argc>i && !strcmp(argv[i],"-i")) { insensitive=1; ++i; }
        if (argc!=i+2) { warnLine("Usage: grep [-i] text file"); return; }
        pattern=argv[i++];
    } else if (!strcmp(cmd,"cat") || !strcmp(cmd,"file")) {
        if (argc!=2) { warnLine("Usage: %s path",cmd); return; }
    } else { warnLine("Unknown command: %s. Try help.",cmd); return; }
    if (argc>i) path=argv[i];
    err=resolve(path,&it);
    if (err) { problem(path,err); return; }
    if (mode==kUsage && it.folder) {
        if(scanning){warnLine("Stop the active scan first.");return;}
        usageStart(&usage,it.parent.volume,it.folderID,it.name);
        catalogIdentity(&usage);
        compact=human;
        if(output==interactive && !pipePattern){scanning=1;return;}
        while(!usage.state)usageStep(&usage,catalogItem,32);
        printUsage();
    }
    else if (mode>=0) walk(&it,mode,forks,pattern,human);
    else if (!strcmp(cmd,"file")) details(&it);
    else readText(&it,pattern,insensitive);
}

/* A pipe is an in-process line predicate only. Parsing both sides before
   dispatch keeps unsupported syntax from executing the left command. */
static int splitPipe(const char *line,char *copy,char **right)
{
    int n=0;
    char quote=0;
    *right=NULL;
    while (*line) {
        char c=*line++;
        if (n==kCommand) return -1;
        if (quote && c==quote) quote=0;
        else if (!quote && (c=='\'' || c=='"')) quote=c;
        else if (!quote && c=='|') {
            if (*right) return -2;
            *right=copy+n+1;
            c=0;
        }
        copy[n++]=c;
    }
    copy[n]=0;
    return quote?-3:0;
}

void ShellCommand(const char *line,void (*emit)(const char *line))
{
    char input[kCommand+1], buffer[kCommand+1], *argv[kArgs];
    char filter[kCommand+1], *fields[kArgs], *right;
    int argc,rc;
    if (!line || !emit) return;
    output=emit;
    truncated=lines=pipeFold=0;
    pipePattern=NULL;
    rc=splitPipe(line,input,&right);
    argc=rc?0:words(input,buffer,argv);
    if (rc==-3 || argc==-2) say("Unclosed quote.");
    else if (rc==-1 || argc<0) say("Input limit: %d bytes and %d words.",kCommand,kArgs);
    else if (rc==-2 || (right && (!argc || !strcmp(argv[0],"cd") || !strcmp(argv[0],"reveal"))))
        say("Use one read-only command | grep [-i] text");
    else if (argc) {
        if (right) {
            int n=words(right,filter,fields);
            if (n==2 && !strcmp(fields[0],"grep") && strcmp(fields[1],"-i"))
                pipePattern=fields[1];
            else if (n==3 && !strcmp(fields[0],"grep") && !strcmp(fields[1],"-i")) {
                pipeFold=1;
                pipePattern=fields[2];
            } else say("Usage: command | grep [-i] text");
        }
        if (!right || pipePattern) run(argc,argv);
        pipePattern=NULL;
        if (right && !lines) say("No matches.");
    }
    if (truncated) output("Partial output: line limit reached.");
    output=NULL;
}

/* Return the start of the final raw token, accepting an unfinished quote.
   Only the token at the end of the line is replaced. */
static int completionToken(const char *line,char *token,int *directories)
{
    char command[3]={0}, quote=0;
    int n=0,start=0,spaces=0,i;
    for (i=0;line[i];++i) {
        char c=line[i];
        if (i>=kCommand) return -1;
        if (!quote && c=='|') return -2;
        if (!quote && (c==' ' || c=='\t')) {
            if (!spaces && n) {
                if (n==2) memcpy(command,token,2);
                spaces=1;
            }
            start=i+1;
            n=0;
        } else if (quote && quote==c) quote=0;
        else if (!quote && (c=='\'' || c=='"')) quote=c;
        else token[n++]=c;
    }
    if (!spaces) return -2;
    token[n]=0;
    *directories=!strcmp(command,"cd");
    return start;
}

/* Re-quote literal pipes and whitespace so completion cannot turn a name
   into a filter or extra operand. A name with both quotes is assembled
   from adjacent double- and single-quoted pieces, like the parser. */
static int replaceToken(const char *line,int start,const char *value,char *out,int capacity)
{
    char buf[kCommand+1];
    int i=start,quote=strpbrk(value," \t'\"|")!=NULL;
    memcpy(buf,line,(size_t)start);
    if (quote && i<kCommand) buf[i++]='"';
    while (*value) {
        if (*value=='"') {
            if (i+5>kCommand) return -1;
            memcpy(buf+i,"\"'\"'\"",5);
            i+=5;
        } else {
            if (i>=kCommand || (unsigned char)*value<32) return -1;
            buf[i++]=*value;
        }
        ++value;
    }
    if (quote) {
        if (i>=kCommand) return -1;
        buf[i++]='"';
    }
    if (i>=capacity) return -1;
    buf[i]=0;
    memcpy(out,buf,(size_t)i+1);
    return 0;
}

int ShellCompletePath(const char *line,char *out,int capacity)
{
    char token[kCommand+1],prefix[kPath+1],common[256]={0};
    char *tail,*colon;
    int dirs,start,i,matchesFound=0,isDir=0;
    size_t base,n,shared=0;
    Location loc=cwd;
    if (!line || !out || capacity<=0) return -2;
    if (initError) return -3;
    start=completionToken(line,token,&dirs);
    if (start<0) return start;
    colon=strrchr(token,':');
    tail=colon?colon+1:token;
    base=(size_t)(tail-token);
    n=strlen(tail);
    memcpy(prefix,token,base);
    prefix[base]=0;
    if (base) {
        Item parent;
        if (resolve(prefix,&parent) || !parent.folder) return -3;
        loc=child(&parent);
    }
    for (i=1;i<=kVisits+1;++i) {
        Item it;
        OSErr err=catalog(loc,(short)i,NULL,&it);
        size_t j;
        if (err==fnfErr) break;
        if (err || i>kVisits) return -3;
        if (dirs && !it.folder) continue;
        for (j=0;j<n && fold(it.name[j])==fold(tail[j]);++j) {}
        if (j<n) continue;
        if (!matchesFound) {
            strcpy(common,it.name);
            shared=strlen(common);
            isDir=it.folder;
        } else {
            for (j=0;j<shared && fold(it.name[j])==fold(common[j]);++j) {}
            shared=j;
            common[shared]=0;
        }
        ++matchesFound;
    }
    if (!matchesFound) return 0;
    if (matchesFound==1 && isDir && !base) prefix[base++]=':';
    if (base+shared+(matchesFound==1 && isDir)>kPath) return -1;
    memcpy(prefix+base,common,shared);
    base+=shared;
    if (matchesFound==1 && isDir) prefix[base++]=':';
    prefix[base]=0;
    if (replaceToken(line,start,prefix,out,capacity)) return -1;
    return matchesFound;
}

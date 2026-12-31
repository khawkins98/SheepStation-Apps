/* Exercise the actual callbacks and registration with a simulated DragLib. */
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#define pascal
typedef int16_t OSErr;
typedef int32_t LONGINT;
typedef uint32_t OSType;
typedef unsigned char Boolean;
typedef void *WindowPtr,*GrafPtr,*RgnHandle,*ProcPtr,*UniversalProcPtr,*Ptr;
typedef int ConnectionID,SymClass,Point,Rect;
typedef void *DragRef;
typedef uint16_t DragTrackingMessage;
typedef UniversalProcPtr DragTrackingHandlerUPP,DragReceiveHandlerUPP;
enum {kDragTrackingEnterWindow=2,kDragTrackingInWindow=3,
      kDragTrackingLeaveWindow=4,kDragTrackingLeaveHandler=5,dragNotAcceptedErr=-1857};
extern OSErr InstallTrackingHandler(DragTrackingHandlerUPP,WindowPtr,void *);
extern OSErr InstallReceiveHandler(DragReceiveHandlerUPP,WindowPtr,void *);
extern OSErr RemoveTrackingHandler(DragTrackingHandlerUPP,WindowPtr);
extern OSErr RemoveReceiveHandler(DragReceiveHandlerUPP,WindowPtr);
extern OSErr CountDragItems(DragRef,unsigned short *);
extern OSErr GetDragItemReferenceNumber(DragRef,unsigned short,unsigned long *);
extern OSErr GetFlavorDataSize(DragRef,unsigned long,OSType,LONGINT *);
extern OSErr GetFlavorData(DragRef,unsigned long,OSType,void *,LONGINT *,unsigned long);
extern OSErr GetDragMouse(DragRef,Point *,Point *);
extern OSErr ShowDragHilite(DragRef,RgnHandle,Boolean);
extern OSErr HideDragHilite(DragRef);
#define NewDragTrackingHandlerUPP(p) ((DragTrackingHandlerUPP)(p))
#define NewDragReceiveHandlerUPP(p) ((DragReceiveHandlerUPP)(p))
#define DisposeDragTrackingHandlerUPP(p) DisposeRoutineDescriptor(p)
#define DisposeDragReceiveHandlerUPP(p) DisposeRoutineDescriptor(p)

typedef char Str255[256];
typedef struct {short vRefNum;int32_t parID;unsigned char name[64];} __attribute__((packed)) FSSpec;
typedef struct {OSType fileType,fileCreator;unsigned short fdFlags;FSSpec fileSpec;} HFSFlavor;
enum {flavorTypeHFS='hfs '};
typedef struct {struct {struct {OSType fdType;unsigned short fdFlags;} ioFlFndrInfo;
 LONGINT ioFlLgLen;} hFileInfo;int folder;} CInfoPBRec;
enum {noErr,kPowerPCArch,kReferenceCFrag,uppAEEventHandlerProcInfo,DocCap=24576};
static int view=10,doc=1,dirty,inDialog,opens,warnings,inside=1;
static int shows,hides,reads,removed,disposed,closed,failInstall,failRemove;
static int failBind,shortRead,openError;
static unsigned short items=1;
static LONGINT bytes=80;
static unsigned char payload[80];
static CInfoPBRec info={{{'TEXT',0},DocCap},0};
static WindowPtr window=&doc,port=&view;
static WindowPtr LabWindow(void){return window;}
static void note(const char *s){assert(s);warnings++;}
static OSErr openText(FSSpec *f){
 assert(port==window&&!dirty&&!inDialog&&f->name[0]==1);opens++;return openError;
}
static int fileInfo(FSSpec *f,CInfoPBRec *p){assert(f->name[1]=='x');*p=info;return 0;}
static int is_directory(CInfoPBRec *p){return p->folder;}
static void GetPort(GrafPtr *p){*p=port;}
static void SetPort(GrafPtr p){port=p;}
static void GlobalToLocal(Point *p){assert(port==window);*p-=20;}
static int PtInRect(Point p,Rect *r){return p==*r;}
static RgnHandle NewRgn(void){return &view;}
static void RectRgn(RgnHandle r,Rect *v){assert(r==v);}
static void DisposeRgn(RgnHandle r){assert(r);}
#define NewRoutineDescriptor(p,i,a) (p)
#define LabPString strcpy
#define GetSharedLibrary(n,a,b,c,m,e) ((void)(m),(void)(e),*(c)=1,0)
static void DisposeRoutineDescriptor(ProcPtr p){assert(p);disposed++;}
static void CloseConnection(int *c){assert(*c);*c=0;closed++;}
static OSErr install(ProcPtr p,WindowPtr w,void *c){
 assert(p&&w==window&&!c);return --failInstall==0;
}
static OSErr removeHandler(ProcPtr p,WindowPtr w){
 assert(p&&w==window);removed++;return failRemove;
}
static OSErr count(void *d,unsigned short *n){assert(d);*n=items;return 0;}
static OSErr item(void *d,unsigned short i,unsigned long *id){assert(d&&i==1);*id=7;return 0;}
static OSErr size(void *d,unsigned long i,OSType t,LONGINT *n){
 assert(d&&i==7&&t=='hfs ');*n=bytes;return 0;
}
static OSErr data(void *d,unsigned long i,OSType t,void *b,LONGINT *n,unsigned long off){
 assert(d&&i==7&&t=='hfs '&&*n==80&&!off);reads++;memcpy(b,payload,80);*n-=shortRead;return 0;
}
static OSErr mouse(void *d,Point *p,Point *q){assert(d&&q);*p=inside?30:0;return 0;}
static OSErr show(void *d,RgnHandle r,Boolean inset){
 assert(d&&r==&view&&inset&&port==window);shows++;return 0;
}
static OSErr hide(void *d){assert(d&&port==window);hides++;return 0;}
static int FindSymbol(int c,char *name,Ptr *out,int *kind){
 assert(c&&kind);
 if(failBind)return 1;
 #define ENTRY(s,f) if(!strcmp(name,#s)){*out=(Ptr)f;return 0;}
 ENTRY(InstallTrackingHandler,install) ENTRY(InstallReceiveHandler,install)
 ENTRY(RemoveTrackingHandler,removeHandler) ENTRY(RemoveReceiveHandler,removeHandler)
 ENTRY(CountDragItems,count) ENTRY(GetDragItemReferenceNumber,item)
 ENTRY(GetFlavorDataSize,size) ENTRY(GetFlavorData,data)
 ENTRY(GetDragMouse,mouse) ENTRY(ShowDragHilite,show) ENTRY(HideDragHilite,hide)
 return 1;
}
#include "../apps/SheepEdit/Drop.h"
static void track(short phase){
 assert(!trackText(phase,window,NULL,payload)&&port==&view);
}
static OSErr receive(void){
 OSErr e=receiveText(window,NULL,payload);assert(port==&view);return e;
}
static void reject(void){
 track(DropEnter);assert(!drops.highlight&&receive()==DropRejected&&!opens);
}
int main(void){
 failBind=1;assert(!beginDrops()&&closed==1);
 failBind=0;failInstall=2;assert(!beginDrops()&&closed==2&&removed==1&&disposed==2);
 assert(beginDrops());
 memcpy(payload,&info.hFileInfo.ioFlFndrInfo.fdType,4);
 payload[16]=1;payload[17]='x';
 inDialog=1;reject();assert(!warnings&&!reads);inDialog=0;
 dirty=1;reject();assert(warnings==1&&!reads);dirty=0;
 items=2;reject();items=1;
 bytes=81;reject();bytes=80;shortRead=1;reject();shortRead=0;
 payload[16]=64;reject();payload[16]=1;
 info.folder=1;reject();info.folder=0;
 info.hFileInfo.ioFlFndrInfo.fdFlags=0x8000;reject();info.hFileInfo.ioFlFndrInfo.fdFlags=0;
 info.hFileInfo.ioFlLgLen++;reject();info.hFileInfo.ioFlLgLen--;
 track(DropEnter);int previous=reads;track(DropInside);assert(shows==1&&reads==previous);
 inside=0;track(DropInside);assert(hides==1&&receive()==DropRejected);
 inside=1;track(DropEnter);track(DropLeave);assert(hides==2);
 track(DropEnter);info.hFileInfo.ioFlFndrInfo.fdType='APPL';
 assert(receive()==DropRejected&&!opens&&hides==3);
 info.hFileInfo.ioFlFndrInfo.fdType='TEXT';
 track(DropEnter);dirty=1;assert(receive()==DropRejected&&!opens);dirty=0;
 track(DropEnter);inDialog=1;assert(receive()==DropRejected&&!opens);inDialog=0;
 assert(receiveText(&view,NULL,payload)==DropRejected);
 openError=-50;assert(receive()==-50&&opens==1);
 openError=0;assert(!receive()&&opens==2);
 track(DropEnter);endDrops();assert(hides==shows&&removed==3&&disposed==4&&closed==3);
 assert(receive()==DropRejected);
 assert(beginDrops());failRemove=1;endDrops();
 assert(receive()==DropRejected&&disposed==4&&closed==3);
 return 0;
}

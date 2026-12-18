#pragma once
/* Classic PPC Drag.h calls missing from Multiversal. Resolve DragLib like
   URLClient so a missing extension cannot keep the editor from launching. */
typedef OSErr (*InstallDropProc)(UniversalProcPtr,WindowPtr,void *);
typedef OSErr (*RemoveDropProc)(UniversalProcPtr,WindowPtr);
static struct {
 ConnectionID connection;
 InstallDropProc installTrack,installReceive;
 RemoveDropProc removeTrack,removeReceive;
 OSErr (*count)(void *,unsigned short *);
 OSErr (*item)(void *,unsigned short,unsigned long *);
 OSErr (*size)(void *,unsigned long,OSType,LONGINT *);
 OSErr (*data)(void *,unsigned long,OSType,void *,LONGINT *,unsigned long);
 OSErr (*mouse)(void *,Point *,Point *);
 OSErr (*show)(void *,RgnHandle,Boolean);
 OSErr (*hide)(void *);
 WindowPtr window;
 UniversalProcPtr track,receive;
 RgnHandle region;
 int ready,eligible,tracking;
 void *highlight;
} drops;
static int receivingDrop;

enum {DropEnter=2,DropInside=3,DropLeave=4,DropExit=5,DropRejected=-1857};

/* HFSFlavor is two OSTypes, Finder flags and a word-aligned FSSpec.
   Read the exact wire length even when the compiler pads a struct. */
_Static_assert(sizeof(OSType)==4&&sizeof(FSSpec)==70,"Classic HFS flavor layout");
static int textItem(void *drag,FSSpec *file){
 unsigned short count=0,flags;
 unsigned long item;
 unsigned char bytes[10+sizeof *file];
 LONGINT size=0;
 OSType type;
 CInfoPBRec pb;
 if(drops.count(drag,&count)||count!=1||drops.item(drag,1,&item)||
    drops.size(drag,item,'hfs ',&size)||size!=sizeof bytes||
    drops.data(drag,item,'hfs ',bytes,&size,0)||size!=sizeof bytes)return 0;
 memcpy(&type,bytes,4);memcpy(&flags,bytes+8,2);memcpy(file,bytes+10,sizeof *file);
 if(type!='TEXT'||(flags&0x8000)||!file->name[0]||file->name[0]>63||
    memchr(file->name+1,':',file->name[0])||memchr(file->name+1,0,file->name[0]))return 0;
 if(fileInfo(file,&pb)||is_directory(&pb))return 0;
 return pb.hFileInfo.ioFlFndrInfo.fdType=='TEXT'&&
        !(pb.hFileInfo.ioFlFndrInfo.fdFlags&0x8000)&&
        pb.hFileInfo.ioFlLgLen>=0&&pb.hFileInfo.ioFlLgLen<=DocCap;
}
static int overText(void *drag){
 Point p,pinned;
 if(drops.mouse(drag,&p,&pinned))return 0;
 GlobalToLocal(&p);return PtInRect(p,&view);
}
static void clearHighlight(void){
 if(drops.highlight){
  drops.hide(drops.highlight);drops.highlight=NULL;
 }
}
static pascal OSErr trackText(short phase,WindowPtr w,void *context,void *drag){
 (void)context;
 if(!drops.ready||receivingDrop||drops.tracking)return noErr;
 drops.tracking=1;
 GrafPtr old;GetPort(&old);SetPort(drops.window);
 if(phase==DropLeave||phase==DropExit){
  clearHighlight();drops.eligible=0;
 }else if(w==drops.window&&(phase==DropEnter||phase==DropInside)){
  /* Inspect metadata once on entry, never read the fork while tracking. */
  if(phase==DropEnter){
   FSSpec file;
   drops.eligible=doc&&!dirty&&!inDialog&&textItem(drag,&file);
  }
  if(!drops.eligible||!doc||dirty||inDialog||!overText(drag))clearHighlight();
  else if(!drops.highlight&&!drops.show(drag,drops.region,true))drops.highlight=drag;
 }
 SetPort(old);drops.tracking=0;return noErr;
}
static pascal OSErr receiveText(WindowPtr w,void *context,void *drag){
 (void)context;
 if(!drops.ready||w!=drops.window||receivingDrop||drops.tracking||!doc)return DropRejected;
 GrafPtr old;GetPort(&old);SetPort(w);
 receivingDrop=1;clearHighlight();drops.eligible=0;
 OSErr result=DropRejected;
 if(!inDialog&&overText(drag)){
  FSSpec file;
  if(dirty)note("Save a copy or discard changes before dropping a file.");
  else if(!textItem(drag,&file))note("Drop one plain TEXT file up to 24 KiB. Use Open for other source files.");
  else if(!inDialog&&doc)result=openText(&file);
 }
 receivingDrop=0;SetPort(old);return result;
}

/* On removal failure keep the registered descriptor and its library alive
   until process exit. Both callbacks become inert before any teardown. */
static void endDrops(void){
 drops.ready=0;
 if(drops.highlight){
  GrafPtr old;GetPort(&old);SetPort(drops.window);clearHighlight();SetPort(old);
 }
 if(drops.track&&!drops.removeTrack(drops.track,drops.window)){
  DisposeRoutineDescriptor(drops.track);drops.track=NULL;
 }
 if(drops.receive&&!drops.removeReceive(drops.receive,drops.window)){
  DisposeRoutineDescriptor(drops.receive);drops.receive=NULL;
 }
 if(drops.region){DisposeRgn(drops.region);drops.region=NULL;}
 if(!drops.track&&!drops.receive&&drops.connection)CloseConnection(&drops.connection);
}
static int beginDrops(void){
 Ptr mainAddr=NULL;Str255 name,err;
 drops.window=LabWindow();
 LabPString(name,"DragLib");
 if(!drops.window||GetSharedLibrary(name,kPowerPCArch,kReferenceCFrag,
                                    &drops.connection,&mainAddr,err))return 0;
 #define BIND(field,symbol) do{Ptr addr=NULL;SymClass kind=0;LabPString(name,#symbol);\
  if(FindSymbol(drops.connection,name,&addr,&kind)||!addr)goto failed;\
  memcpy(&drops.field,&addr,sizeof addr);}while(0)
 BIND(installTrack,InstallTrackingHandler);BIND(removeTrack,RemoveTrackingHandler);
 BIND(installReceive,InstallReceiveHandler);BIND(removeReceive,RemoveReceiveHandler);
 BIND(count,CountDragItems);BIND(item,GetDragItemReferenceNumber);
 BIND(size,GetFlavorDataSize);BIND(data,GetFlavorData);
 BIND(mouse,GetDragMouse);BIND(show,ShowDragHilite);BIND(hide,HideDragHilite);
 #undef BIND
 drops.region=NewRgn();if(!drops.region)goto failed;
 RectRgn(drops.region,&view);
 /* Pascal OSErr (SInt16, window, refCon, drag), then three pointers. */
 UniversalProcPtr proc=NewRoutineDescriptor((ProcPtr)trackText,0x3fa0,GetCurrentArchitecture());
 if(!proc)goto failed;
 if(drops.installTrack(proc,drops.window,NULL)){DisposeRoutineDescriptor(proc);goto failed;}
 drops.track=proc;
 proc=NewRoutineDescriptor((ProcPtr)receiveText,uppAEEventHandlerProcInfo,GetCurrentArchitecture());
 if(!proc)goto failed;
 if(drops.installReceive(proc,drops.window,NULL)){DisposeRoutineDescriptor(proc);goto failed;}
 drops.receive=proc;drops.ready=1;return 1;
failed:
 endDrops();return 0;
}

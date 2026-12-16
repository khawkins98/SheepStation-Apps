#pragma once
#include <stddef.h>
/* DragLib exports are missing in the pinned PPC Multiversal declarations.
   HFS flavor order and sizes follow Apple's Drag.h. Keep FSSpec 2-byte aligned. */
typedef struct {OSType type,creator; unsigned short flags;FSSpec file;} LabDropFile;
_Static_assert(offsetof(LabDropFile,file)==10,"HFS drop alignment");
extern pascal OSErr InstallReceiveHandler(UniversalProcPtr,WindowPtr,void *);
extern pascal OSErr RemoveReceiveHandler(UniversalProcPtr,WindowPtr);
extern pascal OSErr CountDragItems(void *,unsigned short *);
extern pascal OSErr GetDragItemReferenceNumber(void *,unsigned short,unsigned long *);
extern pascal OSErr GetFlavorData(void *,unsigned long,OSType,void *,LONGINT *,unsigned long);
extern pascal OSErr InstallTrackingHandler(UniversalProcPtr,WindowPtr,void *);
extern pascal OSErr RemoveTrackingHandler(UniversalProcPtr,WindowPtr);
extern pascal OSErr GetFlavorFlags(void *,unsigned long,OSType,unsigned long *);
extern pascal OSErr ShowDragHilite(void *,RgnHandle,Boolean);
extern pascal OSErr HideDragHilite(void *);
static UniversalProcPtr dropHandler,tracking;
static int (*dropBlocked)(void);
static pascal OSErr trackDrop(short phase,WindowPtr w,void *context,void *drag){
 (void)context;
 if(phase==4)HideDragHilite(drag);
 if(phase!=2||(dropBlocked&&dropBlocked()))return noErr;
 unsigned short n;unsigned long item,flags;
 if(CountDragItems(drag,&n)||n!=1||GetDragItemReferenceNumber(drag,1,&item)||
    GetFlavorFlags(drag,item,'hfs ',&flags))return noErr;
 RgnHandle region=NewRgn();
 if(region){
  GrafPtr old;GetPort(&old);SetPort(w);
  RectRgn(region,&w->portRect);ShowDragHilite(drag,region,true);
  DisposeRgn(region);SetPort(old);
 }
 return noErr;
}
static WindowPtr dropWindow;
static OSErr (*acceptDrop)(FSSpec *);
static pascal OSErr receiveDrop(WindowPtr w,void *context,void *drag){
 (void)context;unsigned short n;unsigned long item;LabDropFile file;
 LONGINT size=sizeof file;
 if(w!=dropWindow||CountDragItems(drag,&n)||n!=1||
    GetDragItemReferenceNumber(drag,1,&item)||
    GetFlavorData(drag,item,'hfs ',&file,&size,0)||size!=sizeof file)return -1857;
 return acceptDrop(&file.file);
}
static void enableDrops(OSErr (*accept)(FSSpec *),void (*warn)(const char *)){
 /* LabRun shows the window after setup. FrontWindow at registration time
    may still belong to Finder, so always use the allocated document window. */
 dropWindow=LabWindow();acceptDrop=accept;
 /* Three four-byte parameters and OSErr use the same Mixed Mode descriptor
    as the Apple Event handler. Register only on the application window. */
 dropHandler=NewRoutineDescriptor((ProcPtr)receiveDrop,uppAEEventHandlerProcInfo,GetCurrentArchitecture());
 if(!dropWindow||!dropHandler||InstallReceiveHandler(dropHandler,dropWindow,NULL)){
  if(dropHandler)DisposeRoutineDescriptor(dropHandler);
  dropHandler=NULL;warn("Window drops unavailable.");
 }
 /* Pascal OSErr (SInt16, WindowPtr, refCon, DragRef). */
 tracking=NewRoutineDescriptor((ProcPtr)trackDrop,0x3fa0,GetCurrentArchitecture());
 if(tracking&&(!dropHandler||InstallTrackingHandler(tracking,dropWindow,NULL))){
  DisposeRoutineDescriptor(tracking);tracking=NULL;
 }
}
static void disableDrops(void){
 if(tracking){RemoveTrackingHandler(tracking,dropWindow);DisposeRoutineDescriptor(tracking);}
 if(dropHandler){RemoveReceiveHandler(dropHandler,dropWindow);DisposeRoutineDescriptor(dropHandler);}
}

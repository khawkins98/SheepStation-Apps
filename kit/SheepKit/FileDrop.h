#pragma once
#include <stddef.h>
#include <Drag.h>
static DragReceiveHandlerUPP dropHandler;
static DragTrackingHandlerUPP tracking;
static int (*dropBlocked)(void);
static pascal OSErr trackDrop(DragTrackingMessage phase,WindowPtr w,void *context,DragRef drag){
 (void)context;
 if(phase==kDragTrackingLeaveWindow)HideDragHilite(drag);
 if(phase!=kDragTrackingEnterWindow||(dropBlocked&&dropBlocked()))return noErr;
 UInt16 n;DragItemRef item;FlavorFlags flags;
 if(CountDragItems(drag,&n)||n!=1||GetDragItemReferenceNumber(drag,1,&item)||
    GetFlavorFlags(drag,item,flavorTypeHFS,&flags))return noErr;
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
static pascal OSErr receiveDrop(WindowPtr w,void *context,DragRef drag){
 (void)context;UInt16 n;DragItemRef item;HFSFlavor file;
 LONGINT size=sizeof file;
 if(w!=dropWindow||CountDragItems(drag,&n)||n!=1||
    GetDragItemReferenceNumber(drag,1,&item)||
    GetFlavorData(drag,item,flavorTypeHFS,&file,&size,0)||size!=sizeof file)return dragNotAcceptedErr;
 return acceptDrop(&file.fileSpec);
}
static void enableDrops(OSErr (*accept)(FSSpec *),void (*warn)(const char *)){
 /* LabRun shows the window after setup. FrontWindow at registration time
    may still belong to Finder, so always use the allocated document window. */
 dropWindow=LabWindow();acceptDrop=accept;
 /* Register only on the application window. */
 dropHandler=NewDragReceiveHandlerUPP(receiveDrop);
 if(!dropWindow||!dropHandler||InstallReceiveHandler(dropHandler,dropWindow,NULL)){
  if(dropHandler)DisposeDragReceiveHandlerUPP(dropHandler);
  dropHandler=NULL;warn("Window drops unavailable.");
 }
 tracking=NewDragTrackingHandlerUPP(trackDrop);
 if(tracking&&(!dropHandler||InstallTrackingHandler(tracking,dropWindow,NULL))){
  DisposeDragTrackingHandlerUPP(tracking);tracking=NULL;
 }
}
static void disableDrops(void){
 if(tracking){RemoveTrackingHandler(tracking,dropWindow);DisposeDragTrackingHandlerUPP(tracking);}
 if(dropHandler){RemoveReceiveHandler(dropHandler,dropWindow);DisposeDragReceiveHandlerUPP(dropHandler);}
}

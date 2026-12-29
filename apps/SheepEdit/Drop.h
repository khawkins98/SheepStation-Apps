#pragma once
/* Use generated Drag Manager types with optional DragLib loading, so a
   missing extension cannot keep the editor from launching. */
static struct {
 ConnectionID connection;
 __typeof__(&InstallTrackingHandler) installTrack;
 __typeof__(&InstallReceiveHandler) installReceive;
 __typeof__(&RemoveTrackingHandler) removeTrack;
 __typeof__(&RemoveReceiveHandler) removeReceive;
 __typeof__(&CountDragItems) count;
 __typeof__(&GetDragItemReferenceNumber) item;
 __typeof__(&GetFlavorDataSize) size;
 __typeof__(&GetFlavorData) data;
 __typeof__(&GetDragMouse) mouse;
 __typeof__(&ShowDragHilite) show;
 __typeof__(&HideDragHilite) hide;
 WindowPtr window;
 DragTrackingHandlerUPP track;
 DragReceiveHandlerUPP receive;
 RgnHandle region;
 int ready,eligible,tracking;
 DragRef highlight;
} drops;
static int receivingDrop;

enum {DropEnter=kDragTrackingEnterWindow,DropInside=kDragTrackingInWindow,
      DropLeave=kDragTrackingLeaveWindow,DropExit=kDragTrackingLeaveHandler,
      DropRejected=dragNotAcceptedErr};

/* Read one complete generated HFS flavor before inspecting its file. */
_Static_assert(sizeof(HFSFlavor)==80,"Classic HFS flavor layout");
static int textItem(DragRef drag,FSSpec *file){
 unsigned short count=0;
 unsigned long item;
 HFSFlavor flavor;
 LONGINT size=0;
 CInfoPBRec pb;
 if(drops.count(drag,&count)||count!=1||drops.item(drag,1,&item)||
    drops.size(drag,item,flavorTypeHFS,&size)||size!=sizeof flavor||
    drops.data(drag,item,flavorTypeHFS,&flavor,&size,0)||size!=sizeof flavor)return 0;
 *file=flavor.fileSpec;
 if(flavor.fileType!='TEXT'||(flavor.fdFlags&0x8000)||!file->name[0]||file->name[0]>63||
    memchr(file->name+1,':',file->name[0])||memchr(file->name+1,0,file->name[0]))return 0;
 if(fileInfo(file,&pb)||is_directory(&pb))return 0;
 return pb.hFileInfo.ioFlFndrInfo.fdType=='TEXT'&&
        !(pb.hFileInfo.ioFlFndrInfo.fdFlags&0x8000)&&
        pb.hFileInfo.ioFlLgLen>=0&&pb.hFileInfo.ioFlLgLen<=DocCap;
}
static int overText(DragRef drag){
 Point p,pinned;
 if(drops.mouse(drag,&p,&pinned))return 0;
 GlobalToLocal(&p);return PtInRect(p,&view);
}
static void clearHighlight(void){
 if(drops.highlight){
  drops.hide(drops.highlight);drops.highlight=NULL;
 }
}
static pascal OSErr trackText(DragTrackingMessage phase,WindowPtr w,void *context,DragRef drag){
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
static pascal OSErr receiveText(WindowPtr w,void *context,DragRef drag){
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
  DisposeDragTrackingHandlerUPP(drops.track);drops.track=NULL;
 }
 if(drops.receive&&!drops.removeReceive(drops.receive,drops.window)){
  DisposeDragReceiveHandlerUPP(drops.receive);drops.receive=NULL;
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
 DragTrackingHandlerUPP track=NewDragTrackingHandlerUPP(trackText);
 if(!track)goto failed;
 if(drops.installTrack(track,drops.window,NULL)){DisposeDragTrackingHandlerUPP(track);goto failed;}
 drops.track=track;
 DragReceiveHandlerUPP receive=NewDragReceiveHandlerUPP(receiveText);
 if(!receive)goto failed;
 if(drops.installReceive(receive,drops.window,NULL)){DisposeDragReceiveHandlerUPP(receive);goto failed;}
 drops.receive=receive;drops.ready=1;return 1;
failed:
 endDrops();return 0;
}

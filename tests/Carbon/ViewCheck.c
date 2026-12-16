#include <Carbon.h>
#include <stdio.h>
#include <string.h>
extern pascal LONGINT CreateNewWindow(UInt32,UInt32,const Rect*,WindowRef*);
extern pascal LONGINT CreateDataBrowserControl(WindowRef,const Rect*,UInt32,ControlHandle*);
extern pascal LONGINT GetDataBrowserViewStyle(ControlHandle,UInt32*);
extern pascal LONGINT SetDataBrowserViewStyle(ControlHandle,UInt32);
int main(void){
 WindowRef w=NULL;ControlHandle view=NULL;Rect box={120,132,490,850},inner={20,20,350,698};
 LONGINT carbon=0;short ge=Gestalt('cbon',&carbon);
 LONGINT err=CreateNewWindow(6,0,&box,&w);
 if(err||!w)return 1;
 err=CreateDataBrowserControl(w,&inner,'lstv',&view);
 ShowWindow(w);
 int step=0;
 for(;;){
  UInt32 style=0;Str255 title; EventRecord ev;
  if(!err)err=GetDataBrowserViewStyle(view,&style);
  title[0]=snprintf((char*)title+1,254,"ViewCheck   /   cbon %08lx (%d)   /   %d   /   %.4s   /   error %ld",
   (unsigned long)carbon,ge,step,(char*)&style,(long)err);
  SetWTitle(w,title);
  for(;;){
   if(!WaitNextEvent(everyEvent,&ev,6,0))continue;
   if(ev.what==keyDown)break;
   if(ev.what==updateEvt){
    WindowRef u=(WindowRef)ev.message;
    SetPortWindowPort(u);BeginUpdate(u);DrawControls(u);EndUpdate(u);
   }
  }
  if(++step>2||err)break;
  err=SetDataBrowserViewStyle(view,step==1?'clmv':'lstv');
 }
 DisposeWindow(w);return 0;
}

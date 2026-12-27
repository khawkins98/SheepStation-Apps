#include "LabKit.h"
#include "LabSave.h"
#include "Platinum.h"
#include <stdio.h>
#include <string.h>
/* Inside Macintosh, Interapplication Communication ch.10. Multiversal omits
   these declarations; AppleScriptLib supplies the classic CFM entry points. */
extern pascal ComponentInstance OpenDefaultComponent(OSType, OSType);
extern pascal OSErr CloseComponent(ComponentInstance);
extern pascal long OSALoad(ComponentInstance, const AEDesc *, long, long *);
extern pascal long OSAExecute(ComponentInstance, long, long, long, long *);
extern pascal long OSADisplay(ComponentInstance, long, DescType, long,
                              AEDesc *);
extern pascal long OSADispose(ComponentInstance, long);
extern pascal long OSACompile(ComponentInstance, const AEDesc *, long, long *);
extern pascal long OSAStore(ComponentInstance, long, DescType, long, AEDesc *);
extern pascal long OSASetActiveProc(ComponentInstance, UniversalProcPtr, long);
extern pascal long OSAScriptError(ComponentInstance, OSType, DescType,
                                  AEDesc *);
static char result[256];
static void draw(void){
 boxFill(0,0,490,104,LabSurface());font(14,bold,LabText());label(16,26,"CueSheet    /    AppleScript");
 font(12,0,LabText());clipped(16,58,458,result);label(16,84,"Read, advance, stop. Command-Q closes this test.");
}
static void check(void){
 const char script[]="tell application \"CueSheet\"\r"
  "set firstCue to armed cue\r"
  "set secondCue to advance cue\r"
  "set stoppedCue to stop playback\r"
  "return firstCue & \" / \" & secondCue & \" / \" & stoppedCue\rend tell";
 ComponentInstance c=OpenDefaultComponent('osa ','ascr');
 AEDesc src={typeNull,NULL},text={typeNull,NULL};long id=0,val=0;
 long e=c?AECreateDesc(typeChar,script,strlen(script),&src):paramErr;
 if(!e)e=OSACompile(c,&src,0,&id);
 if(!e)e=OSAExecute(c,id,0,0,&val);
 if(!e)e=OSADisplay(c,val,typeChar,0,&text);
 if(e)snprintf(result,sizeof result,"OSA error %ld",e);
 if(e==-2700)OSAScriptError(c,'errs',typeChar,&text);
 if(text.dataHandle){
  long n=GetHandleSize(text.dataHandle);
  if(n>0&&n<256){memcpy(result,*text.dataHandle,n);result[n]=0;}
  for(char *p=result;*p;p++)if(*p=='\t')*p=' ';
  AEDisposeDesc(&text);
 }
 if(src.dataHandle)AEDisposeDesc(&src);
 if(val)OSADispose(c,val);
 if(id)OSADispose(c,id);
 if(c)CloseComponent(c);
}
static void nop(int id){(void)id;}
int main(void){
 static const LabItem menu[]={{"Quit",'Q',LabQuit},{NULL,0,0}};
 if(!LabBegin("CueTest",490,104,menu))return 1;
 check();LabRun((LabActions){draw,nop,NULL,NULL,NULL});return 0;
}

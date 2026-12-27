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
static char linesOut[16][128];
static int count;
static void test(const char *labelText,const char *source,int run){
 ComponentInstance c=OpenDefaultComponent('osa ','ascr');
 AEDesc src={typeNull,NULL},text={typeNull,NULL};long id=0,val=0;
 long e=c?AECreateDesc(typeChar,source,strlen(source),&src):paramErr;
 if(!e)e=OSACompile(c,&src,0,&id);
 char *line=linesOut[count++];
 snprintf(line,128,"%s     %s",labelText,e?"compile error":"compiled");
 if(e){
  AEDesc range={typeNull,NULL};
  if(!OSAScriptError(c,'erng',typeAERecord,&range)){
   AEKeyword key; DescType t; LONGINT val32=0,len=0;
   if(!AEGetNthPtr(&range,1,typeWildCard,&key,&t,&val32,4,&len)){
    short small=0;memcpy(&small,&val32,2);
    snprintf(line,128,"%s     compile error     %.4s = %ld (%ld bytes)",labelText,
             (char*)&key,len==2?(long)small:(long)val32,(long)len);
   }
   AEDisposeDesc(&range);
  }
 }else if(run){
  e=OSAExecute(c,id,0,0,&val);
  if(!e)e=OSADisplay(c,val,typeChar,0,&text);
  if(e)snprintf(line,128,"%s     runtime error %ld",labelText,e);
  else if(text.dataHandle){
   long n=GetHandleSize(text.dataHandle);
   if(n>0&&n<60)snprintf(line,128,"%s     %.*s",labelText,(int)n,*text.dataHandle);
  }
 }
 if(text.dataHandle)AEDisposeDesc(&text);
 if(src.dataHandle)AEDisposeDesc(&src);
 if(val)OSADispose(c,val);
 if(id)OSADispose(c,id);
 if(c)CloseComponent(c);
}
static void draw(void){
 boxFill(0,0,670,470,LabSurface());font(18,bold,LabText());label(20,30,"AppleScript   /   Compatibility");
 font(12,0,LabText());
 for(int i=0;i<count;i++)clipped(20,60+i*26,630,linesOut[i]);
}
static void nop(int id){(void)id;}
int main(void){
 static const LabItem menu[]={{"Quit",'Q',LabQuit},{NULL,0,0}};
 if(!LabBegin("Script Delta",670,470,menu))return 1;
 test("AppleScript","return version as string",1);
 test("Mac CR","set x to 6\rreturn x * 7",1);
 test("Unix LF","set x to 6\nreturn x * 7",1);
 test("Windows CRLF","set x to 6\r\nreturn x * 7",1);
 test("Unicode to plain","return (\"Caf\216\" as Unicode text) as string",1);
 test("Short source","return )",0);
 static char buffer[34020];
 for(int i=0;i<34000;i+=10)memcpy(buffer+i,"-- abcdef\r",10);
 strcpy(buffer+34000,"return )");
 test("34K source",buffer,0);
 /* Shell and XML-RPC cases are compile-only. */
 test("Shell syntax","do shell script \"echo test\"",0);
 test("Classic path","return (path to desktop) as string",1);
 test("POSIX path","return POSIX path of (path to desktop)",1);
 test("POSIX file","return (POSIX file \"/\") as string",1);
 test("Unicode length","return length of (\"Caf\216\" as Unicode text)",1);
 test("Unicode split","set text item delimiters to \":\"\rreturn text item 2 of (\"a:b:c\" as Unicode text)",1);
 test("XML-RPC syntax","tell application \"http://example.invalid/RPC2\" to call xmlrpc {method name:\"demo.ping\", parameters:{}}",0);
 LabRun((LabActions){draw,nop,NULL,NULL,NULL});return 0;
}

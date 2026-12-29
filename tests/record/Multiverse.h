/* Host doubles cover routing and ownership, not Toolbox wire compatibility. */
#pragma once
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stddef.h>
#define pascal
typedef uint32_t OSType,DescType;
typedef int16_t OSErr;
typedef int Boolean,Size,Point;
typedef char *Ptr,**Handle,**AliasHandle;
typedef void *WindowPtr;
typedef struct EventRecord EventRecord;
typedef struct {unsigned char name[64];} FSSpec;
typedef struct {int high,low;} ProcessSerialNumber;
typedef struct {int type;Handle handle;} AppleEvent,AEAddressDesc;
typedef OSErr (*AEEventHandlerProcPtr)(const AppleEvent *,AppleEvent *,long);
typedef AEEventHandlerProcPtr AEEventHandlerUPP;
enum {noErr=0,paramErr=-50,memFullErr=-108,errAEEventNotHandled=-1708,errAEDescNotFound=-1701,
      keyDirectObject=1,typeFSS,typeChar,typeSInt32,typeWildCard,typeAlias,typeProcessSerialNumber,
      typeNull=0,kCurrentProcess=1,kAutoGenerateReturnID,kAnyTransactionID,kAEWaitReply,
      kAENeverInteract,kAENormalPriority};
static int failAt,removeError,installed,disposed,attempts,sendError,arrow,ticks,frontmost;
static struct {int arrow;} qd;
#define NewAEEventHandlerUPP(fn) (fn)
#define DisposeAEEventHandlerUPP(handler) (++disposed)
#define AEInstallEventHandler(...) (++attempts==failAt?memFullErr:(++installed,noErr))
#define AERemoveEventHandler(suite,verb,...) ((void)(verb),removeError?removeError:(--installed,noErr))
#define AECreateDesc(...) noErr
#define AECreateAppleEvent(...) noErr
static OSErr replyError=errAEDescNotFound;
static DescType replyType=typeSInt32;
static Size replySize=sizeof(int32_t);
static int32_t replyCode;
static OSErr AEGetParamPtr(AppleEvent *event,OSType key,DescType wanted,DescType *type,
                            Ptr data,Size limit,Size *length){
 if(key!='errn'||wanted!=typeWildCard||limit!=sizeof replyCode)return paramErr;
 *type=replyType;*length=replySize;
 *(int32_t *)data=replyCode;
 return replyError;
}
/* Copy before the handler's stack frame goes away. Preserve the byte
   count so a missing byte or extra C terminator cannot compare equal. */
static struct {
 AppleEvent *event;
 OSType key;
 DescType type;
 Size length;
 char data[256];
 unsigned writes;
} captured;
static OSErr AEPutParamPtr(AppleEvent *event,OSType key,DescType type,const void *data,Size length){
 captured.writes++;
 if(!event||!data||length<0||(size_t)length>sizeof captured.data){captured.event=NULL;return paramErr;}
 captured.event=event;captured.key=key;captured.type=type;captured.length=length;
 memcpy(captured.data,data,(size_t)length);
 return noErr;
}
static inline int repliedOnce(AppleEvent *reply,const char *expected){
 return captured.writes==1&&captured.event==reply&&captured.key==keyDirectObject&&
        captured.type==typeChar&&(size_t)captured.length==strlen(expected)&&
        !memcmp(captured.data,expected,strlen(expected));
}
/* NewAlias below always fails. A successful alias path needs a real handle double. */
static Size GetHandleSize(Handle handle){(void)handle;abort();}
#define AEDisposeDesc(...) ((void)0)
#define NewAlias(...) memFullErr
#define HLock(...) ((void)0)
#define DisposeHandle(...) ((void)0)
static int TickCount(void){return ticks;}
static int paletteWindow,otherWindow;
static WindowPtr frontWindow=&qd;
#define FrontWindow() frontWindow
#define SameProcess(me,front,same) (*(same)=frontmost,noErr)
#define SetCursor(cursor) ((void)(cursor),++arrow)
static int sendToSelf(void);
#define AESend(...) sendToSelf()

OSErr GetFrontProcess(ProcessSerialNumber *);

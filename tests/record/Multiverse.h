/* Host doubles cover routing and ownership, not Toolbox wire compatibility. */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#define pascal
typedef uint32_t OSType,DescType;
typedef int16_t OSErr;
typedef int Boolean,Size,Point;
typedef char *Ptr,**Handle,**AliasHandle;
typedef void *WindowPtr;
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
#define AEPutParamPtr(...) noErr
#define AEDisposeDesc(...) ((void)0)
#define NewAlias(...) memFullErr
#define HLock(...) ((void)0)
#define DisposeHandle(...) ((void)0)
static int TickCount(void){return ticks;}
#define FrontWindow() LabWindow()
#define SameProcess(me,front,same) (*(same)=frontmost,noErr)
#define SetCursor(cursor) ((void)(cursor),++arrow)
static int sendToSelf(void);
#define AESend(...) sendToSelf()

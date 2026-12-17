/* Exercise the local sender boundary without a running Event Manager. */
#include <assert.h>
#include <stdint.h>
typedef int16_t OSErr;
typedef uint32_t DescType;
typedef int32_t Size;
typedef char *Ptr;
typedef struct {
    short source;
    DescType sourceType, objectType;
    Size sourceSize, objectSize;
    uint32_t token;
    OSErr error;
} AppleEvent;
enum {noErr, kAELocalProcess, typeSInt16, typeSInt32, typeWildCard,
      keyDirectObject, errAEEventNotHandled=-1708, errAEWrongDataType=-1703};

static OSErr AEGetAttributePtr(AppleEvent *e, uint32_t key, DescType wanted,
                              DescType *type, short *out, Size cap, Size *size){
    assert(key=='esrc' && wanted==typeSInt16 && cap==sizeof *out);
    *type=e->sourceType; *out=e->source; *size=e->sourceSize;
    return e->error;
}
static OSErr AEGetParamPtr(AppleEvent *e, uint32_t key, DescType wanted,
                          DescType *type, Ptr out, Size cap, Size *size){
    assert(key==keyDirectObject && wanted==typeWildCard && cap==sizeof e->token);
    *type=e->objectType; *(uint32_t *)out=e->token; *size=e->objectSize;
    return noErr;
}
#define AEPutParamPtr(reply,key,type,buf,len) ((void)(reply),noErr)
#include <stdbool.h>
typedef uint32_t OSType;
typedef void (*AEEventHandlerProcPtr)(void);
typedef AEEventHandlerProcPtr AEEventHandlerUPP;
enum {paramErr=-50};
static int failPick, failRemoval, removed, disposed;
#define NewAEEventHandlerUPP(fn) (fn)
#define DisposeAEEventHandlerUPP(fn) (++disposed)
#define AEInstallEventHandler(suite,verb,...) ((verb)=='pick' && failPick)
#define AERemoveEventHandler(suite,verb,...) ((void)(verb),++removed,failRemoval)
static void receive(void){}
#define OVERVIEW_PROVIDER
#include "Overview.h"

int main(void){
    static const OverviewEvent verbs[]={{'Ov91','list'},{'Ov91','pick'}};
    assert(overviewBegin(verbs,2,receive));
    assert(!overviewBegin(verbs,2,receive));
    overviewEnd(); overviewEnd();
    assert(removed==2 && disposed==1);
    failPick=1;
    assert(!overviewBegin(verbs,2,receive));
    assert(removed==3 && disposed==2 && !overviewHandler);
    failRemoval=1;
    assert(!overviewBegin(verbs,2,receive));
    assert(removed==4 && disposed==2 && !overviewHandler);

    AppleEvent event={kAELocalProcess,typeSInt16,typeSInt32,2,4,42,0};
    uint32_t id=0;
    assert(!overviewRequest(&event,'list',&id));
    assert(!overviewRequest(&event,'pick',&id) && id==42);
    assert(overviewRequest(&event,'edit',&id)==errAEEventNotHandled);
    event.token=0;
    assert(overviewRequest(&event,'pick',&id)==errAEWrongDataType);
    event.token=42; event.objectSize=3;
    assert(overviewRequest(&event,'pick',&id)==errAEWrongDataType);
    event.objectSize=4; event.objectType=typeSInt16;
    assert(overviewRequest(&event,'pick',&id)==errAEWrongDataType);
    event.objectType=typeSInt32; event.source=7;
    assert(overviewRequest(&event,'list',&id)==errAEEventNotHandled);
    assert(overviewRequest(&event,'pick',&id)==errAEEventNotHandled);
    event.source=kAELocalProcess; event.sourceSize=1;
    assert(overviewRequest(&event,'list',&id)==errAEEventNotHandled);
    event.sourceSize=2; event.sourceType=typeSInt32;
    assert(overviewRequest(&event,'list',&id)==errAEEventNotHandled);
    event.error=-50;
    assert(overviewRequest(&event,'list',&id)==-50);
    assert(!overviewOffer(&event,NULL,0));
    assert(overviewOffer(&event,NULL,OverviewMax+1)!=noErr);
    return 0;
}

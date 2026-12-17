#pragma once
#include <stdint.h>
#include <string.h>

/* The OvL1 Apple Event descriptor is independent of alignment and byte
   order. IDs belong to one process lifetime, never a WindowPtr or index. */
enum { OverviewMax=8, OverviewTitle=63, OverviewBytes=1+OverviewMax*(5+OverviewTitle) };
typedef struct {uint32_t id; char title[OverviewTitle+1];} OverviewDoc;
static int overviewValid(const OverviewDoc *docs,int i,size_t n){
 if(!n||n>OverviewTitle||!docs[i].id)return 0;
 for(int j=0;j<i;j++)if(docs[j].id==docs[i].id)return 0;
 for(size_t j=0;j<n;j++){
  unsigned char c=docs[i].title[j];
  if(c<32||c==127)return 0;
 }
 return 1;
}
static inline size_t overviewPack(unsigned char out[OverviewBytes],const OverviewDoc *docs,int count){
 if(count<0||count>OverviewMax)return 0;
 size_t pos=0;out[pos++]=count;
 for(int i=0;i<count;i++){
  const char *end=memchr(docs[i].title,0,sizeof docs[i].title);
  if(!end)return 0;
  size_t n=end-docs[i].title;
  if(!overviewValid(docs,i,n))return 0;
  for(int shift=24;shift>=0;shift-=8)out[pos++]=docs[i].id>>shift;
  out[pos++]=n;memcpy(out+pos,docs[i].title,n);pos+=n;
 }
 return pos;
}
/* Discard the whole output on a negative result. No partial lists. */
static inline int overviewRead(OverviewDoc docs[OverviewMax],const unsigned char *in,size_t bytes){
 if(!bytes||bytes>OverviewBytes||in[0]>OverviewMax)return -1;
 size_t pos=1;
 for(int i=0;i<in[0];i++){
  if(bytes-pos<5)return -1;
  uint32_t id=0;
  for(int j=0;j<4;j++)id=(id<<8)|in[pos++];
  size_t n=in[pos++];
  if(n>OverviewTitle||n>bytes-pos)return -1;
  docs[i].id=id;memcpy(docs[i].title,in+pos,n);docs[i].title[n]=0;
  if(!overviewValid(docs,i,n))return -1;
  pos+=n;
 }
 return pos==bytes?in[0]:-1;
}

/* Never recycle an old grant, even when two consecutive documents have
   the same title. Exhaustion leaves application-only switching available. */
typedef struct {uint32_t last,active;} OverviewGrant;
static inline uint32_t overviewGrant(OverviewGrant *grant){
 if(grant->last==UINT32_MAX)return 0;
 return grant->active=++grant->last;
}
static inline void overviewRevoke(OverviewGrant *grant){grant->active=0;}

#ifdef OVERVIEW_PROVIDER
typedef struct {OSType suite,verb;} OverviewEvent;
static AEEventHandlerUPP overviewHandler;
static const OverviewEvent *overviewEvents;
static size_t overviewInstalled;
static void overviewEnd(void){
 int retained=0;
 while(overviewInstalled){
  OverviewEvent e=overviewEvents[--overviewInstalled];
  if(AERemoveEventHandler(e.suite,e.verb,overviewHandler,false))retained=1;
 }
 /* A failed removal may still refer to the UPP. In this case leave
    its storage alive until process exit, including partial setup. */
 if(overviewHandler&&!retained)DisposeAEEventHandlerUPP(overviewHandler);
 overviewHandler=NULL;
}
static int overviewBegin(const OverviewEvent *events,size_t count,AEEventHandlerProcPtr callback){
 if(overviewHandler)return 0;
 overviewHandler=NewAEEventHandlerUPP(callback);
 if(!overviewHandler)return 0;
 overviewEvents=events;
 while(overviewInstalled<count){
  OverviewEvent e=events[overviewInstalled];
  if(AEInstallEventHandler(e.suite,e.verb,overviewHandler,e.verb,false)){
   overviewEnd();return 0;
  }
  overviewInstalled++;
 }
 return 1;
}

/* Classic local senders need not have a raw PSN address descriptor. Ask
   the event manager for keyEventSourceAttr and fail closed on ambiguity. */
static OSErr overviewRequest(const AppleEvent *event,long verb,uint32_t *id){
 DescType type;Size n;short source;
 OSErr e=AEGetAttributePtr((AppleEvent*)event,'esrc',typeSInt16,&type,
                            &source,sizeof source,&n);
 if(e)return e;
 if(type!=typeSInt16||n!=sizeof source||source!=kAELocalProcess)return errAEEventNotHandled;
 if(verb=='list')return noErr;
 if(verb!='pick')return errAEEventNotHandled;
 e=AEGetParamPtr((AppleEvent*)event,keyDirectObject,typeWildCard,&type,(Ptr)id,sizeof *id,&n);
 return e||type!=typeSInt32||n!=sizeof *id||!*id?errAEWrongDataType:noErr;
}
static OSErr overviewOffer(AppleEvent *reply,const OverviewDoc *docs,int count){
 unsigned char packet[OverviewBytes];size_t size=overviewPack(packet,docs,count);
 return size?AEPutParamPtr(reply,keyDirectObject,'OvL1',packet,size):paramErr;
}
#endif

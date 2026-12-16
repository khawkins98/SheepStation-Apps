#include "Reveal.h"
#include <string.h>
#ifndef LAB_FINDER_WAIT
#define LAB_FINDER_WAIT 120
#endif
extern pascal OSErr CreateObjSpecifier(DescType,AEDesc *,DescType,AEDesc *,Boolean,AEDesc *);
static OSErr request(AEAddressDesc *finder,OSType suite,OSType verb,AEDesc *direct,AppleEvent *reply,DescType requested){
 AppleEvent ev={typeNull,NULL};
 OSErr e=AECreateAppleEvent(suite,verb,finder,kAutoGenerateReturnID,kAnyTransactionID,&ev);
 if(!e)e=AEPutParamDesc(&ev,keyDirectObject,direct);
 if(!e&&requested)e=AEPutParamPtr(&ev,'rtyp',typeType,&requested,sizeof requested);
 if(!e)e=AESend(&ev,reply,kAEWaitReply|kAENeverInteract,kAENormalPriority,LAB_FINDER_WAIT,NULL,NULL);
 if(!e){
  int32_t error=0;DescType t;Size n;
  OSErr x=AEGetParamPtr(reply,'errn',typeSInt32,&t,(Ptr)&error,4,&n);
  if(!x)e=error;else if(x!=errAEDescNotFound)e=x;
 }
 AEDisposeDesc(&ev);return e;
}
static OSErr verifySelection(AEAddressDesc *finder,FSSpec *expected){
 AEDesc prop={typeNull,NULL},container={typeNull,NULL},obj={typeNull,NULL},list={typeNull,NULL},item={typeNull,NULL};
 AppleEvent reply={typeNull,NULL},resolved={typeNull,NULL};DescType code='sele',type;
 AEKeyword key;FSSpec selected;Size size;int32_t count=0;
 OSErr e=AECreateDesc(typeType,&code,sizeof code,&prop);
 if(!e)e=CreateObjSpecifier('prop',&container,'prop',&prop,false,&obj);
#ifdef LAB_SELECTION_ALIAS
 /* Finder 9 can select a file on the desktop, then fail to resolve the
    returned object specifier in a second event. Ask for the alias with
    the selection itself. Accept only one item and check its entire FSSpec. */
 if(!e)e=request(finder,'core','getd',&obj,&reply,typeAlias);
 if(!e)e=AEGetParamDesc(&reply,keyDirectObject,typeWildCard,&item);
 if(!e&&item.descriptorType==typeAEList){
  e=AECountItems(&item,&count);
  if(!e&&count!=1)e=paramErr;
  if(!e)e=AEGetNthPtr(&item,1,typeFSS,&key,&type,(Ptr)&selected,sizeof selected,&size);
 }else if(!e){
  e=AEGetParamPtr(&reply,keyDirectObject,typeFSS,&type,(Ptr)&selected,sizeof selected,&size);
 }
#else
 if(!e)e=request(finder,'core','getd',&obj,&reply,0);
 if(!e)e=AEGetParamDesc(&reply,keyDirectObject,typeAEList,&list);
 if(!e)e=AECountItems(&list,&count);
 if(!e&&count!=1)e=paramErr;
 if(!e)e=AEGetNthDesc(&list,1,typeWildCard,&key,&item);
 if(!e)e=request(finder,'core','getd',&item,&resolved,typeAlias);
 if(!e)e=AEGetParamPtr(&resolved,keyDirectObject,typeFSS,&type,(Ptr)&selected,sizeof selected,&size);
#endif
 if(!e&&(size!=sizeof selected||type!=typeFSS||expected->vRefNum!=selected.vRefNum||
    expected->parID!=selected.parID||expected->name[0]!=selected.name[0]||
    memcmp(expected->name+1,selected.name+1,expected->name[0])))e=paramErr;
 AEDisposeDesc(&resolved);AEDisposeDesc(&item);AEDisposeDesc(&list);AEDisposeDesc(&reply);
 AEDisposeDesc(&obj);AEDisposeDesc(&prop);return e;
}
OSErr LabReveal(short volume,long parent,const char *name){
 size_t n=strlen(name);if(!n||n>63||parent<2)return paramErr;
 FSSpec expected={0};Str63 leaf;leaf[0]=n;memcpy(leaf+1,name,n);
 OSErr e=FSMakeFSSpec(volume,parent,leaf,&expected);
 if(e)return e;
 OSType sig='MACS';AEAddressDesc finder={typeNull,NULL};AEDesc file={typeNull,NULL};
 AppleEvent reply={typeNull,NULL};
 e=AECreateDesc(typeApplSignature,&sig,4,&finder);
 if(!e)e=AECreateDesc(typeFSS,&expected,sizeof expected,&file);
 if(!e)e=request(&finder,'misc','mvis',&file,&reply,0);
 if(!e)e=verifySelection(&finder,&expected);
 AEDisposeDesc(&reply);AEDisposeDesc(&file);AEDisposeDesc(&finder);
 if(!e){
  ProcessSerialNumber psn={0,kNoProcess};ProcessInfoRec pi;
  while(GetNextProcess(&psn)==noErr){
   memset(&pi,0,sizeof pi);pi.processInfoLength=sizeof pi;
   if(!GetProcessInformation(&psn,&pi)&&pi.processSignature==sig)return SetFrontProcess(&psn);
  }
  return -600;
 }
 return e;
}

#pragma once
#include "Forks.h"
#include <URLAccess.h>
/* Resolve the public classic URLAccessLib entry points at runtime. The app
   can still verify local files on machines where the extension is absent. */
typedef struct {
 ConnectionID connection;
 __typeof__(&URLNewReference) create;
 __typeof__(&URLOpen) open;
 __typeof__(&URLIdle) idle;
 __typeof__(&URLGetDataAvailable) available;
 __typeof__(&URLGetBuffer) buffer;
 __typeof__(&URLReleaseBuffer) release;
 __typeof__(&URLGetCurrentState) state;
 __typeof__(&URLGetError) error;
 __typeof__(&URLAbort) abort;
 __typeof__(&URLDisposeReference) dispose;
} URLClient;
static int bindClient(URLClient *c){
 Ptr mainAddr=NULL;Str255 name,err;LabPString(name,"URLAccessLib");
 if(GetSharedLibrary(name,kPowerPCArch,kReferenceCFrag,&c->connection,&mainAddr,err))return 0;
 #define ENTRY(field,symbol) do{Ptr addr=NULL;SymClass type=0;LabPString(name,symbol);\
  if(FindSymbol(c->connection,name,&addr,&type)||!addr){CloseConnection(&c->connection);return 0;}\
  memcpy(&c->field,&addr,sizeof addr);}while(0)
 ENTRY(create,"URLNewReference");ENTRY(open,"URLOpen");ENTRY(idle,"URLIdle");
 ENTRY(available,"URLGetDataAvailable");ENTRY(buffer,"URLGetBuffer");
 ENTRY(release,"URLReleaseBuffer");ENTRY(state,"URLGetCurrentState");
 ENTRY(error,"URLGetError");ENTRY(abort,"URLAbort");ENTRY(dispose,"URLDisposeReference");
 #undef ENTRY
 return 1;
}

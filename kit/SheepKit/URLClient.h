#pragma once
#include "Forks.h"
/* Resolve the public classic URLAccessLib entry points at runtime. The app
   can still verify local files on machines where the extension is absent. */
typedef struct {
 ConnectionID connection;
 LONGINT (*create)(const char*,void**);
 LONGINT (*open)(void*,FSSpec*,UInt32,void*,UInt32,void*);
 LONGINT (*idle)(void);
 LONGINT (*available)(void*,Size*);
 LONGINT (*buffer)(void*,void**,Size*);
 LONGINT (*release)(void*,void*);
 LONGINT (*state)(void*,UInt32*);
 LONGINT (*error)(void*,LONGINT*);
 LONGINT (*abort)(void*);
 LONGINT (*dispose)(void*);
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

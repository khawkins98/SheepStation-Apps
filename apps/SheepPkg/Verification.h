#pragma once
#include <string.h>

/* Bind the optional manual Verify action to this catalog row. A valid parcel
   trailer proves internal consistency, not identity with an earlier read. */
typedef struct { unsigned char hash[32]; int present; } Verification;
static void rememberPackage(Verification *v,const unsigned char *hash){
 memcpy(v->hash,hash,sizeof v->hash);
 v->present=1;
}
static int matchesPackage(const Verification *v,const unsigned char *hash){
 return !v->present||!memcmp(v->hash,hash,sizeof v->hash);
}

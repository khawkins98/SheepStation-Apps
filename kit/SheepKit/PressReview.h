#pragma once
#include <string.h>

/* Keep the review queue identical before and after the TSV handoff.
   A changed alias can need attention even after its bytes are accepted. */
static inline const char *pressAdvice(const char *kind,const char *change){
 if(!strcmp(change,"Removed"))return "Missing. Check the original path.";
 if(!strcmp(kind,"External"))return "Collect the external target.";
 if(!strcmp(kind,"Unresolved"))return "Locate the alias target.";
 if(!strcmp(kind,"Alias chain"))return "Check the entire alias chain.";
 if(!strcmp(change,"Added"))return "Confirm this addition belongs.";
 if(!strcmp(change,"Resource"))return "Compare resource contents.";
 if(!strcmp(change,"Data"))return "Compare document contents.";
 if(!strcmp(change,"Both forks"))return "Compare both forks.";
 if(!strcmp(change,"Metadata"))return "Check kind, creator and forks.";
 return NULL;
}

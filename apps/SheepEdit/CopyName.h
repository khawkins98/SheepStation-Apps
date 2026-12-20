#pragma once
#include <stdio.h>
#include <string.h>

/* Classic MacRoman leaves have 31 bytes. Reserve room for the marker
   and final extension, keeping at least one byte of the stem. */
static void suggestCopyName(char out[32],const char *name){
 static const char marker[]=" copy";
 int limit=31-(sizeof marker-1);
 const char *ext=strrchr(name,'.');
 int stem=strlen(name);
 if(ext&&ext!=name&&ext[1]&&(int)strlen(ext)<limit){
  stem=ext-name;limit-=strlen(ext);
 }else ext="";
 snprintf(out,32,"%.*s%s%s",stem<limit?stem:limit,name,marker,ext);
 /* Truncating a full-length copy can recreate its own name. The File
    Manager still decides whether the proposed destination exists. */
 if(!stem||!strcmp(out,name))strcpy(out,"Source copy");
}

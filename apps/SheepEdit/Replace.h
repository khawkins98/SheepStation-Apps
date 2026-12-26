#pragma once
#include "SourceText.h"

/* Work in a separate buffer so even a late overflow leaves the source
   and its undo snapshot intact. Consume each original match once. */
static int replaceMatches(char *out,const char *in,const char *find,const char *replacement){
 size_t len=strlen(find),size=strlen(replacement),used=0;
 int count=0;
 if(!len)return 0;
 while(*in){
  if(!strncmp(in,find,len)){
   if(used+size>DocCap)return -1;
   memcpy(out+used,replacement,size);
   used+=size;in+=len;count++;
  }else{
   if(used==DocCap)return -1;
   out[used++]=*in++;
  }
 }
 out[used]=0;
 return returnsIn(out,used)>=RowCap?-1:count;
}

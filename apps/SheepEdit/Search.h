#pragma once
#include "SourceText.h"

/* Match wholly before the selection, just as Find Next starts after it.
   On wrap, search the remaining candidate offsets from the end. */
static int searchOffset(const char *text,int n,const char *q,int start,int end,
                        int previous,int *wrapped){
 *wrapped=0;
 if(!previous){
  int hit=findOffset(text,n,q,end);
  *wrapped=hit>=0&&hit<end;
  return hit;
 }
 int len=strlen(q);
 if(!len||len>n)return -1;
 int first=start-len;
 for(int i=first;i>=0;i--)
  if(!memcmp(text+i,q,len))return i;
 for(int i=n-len;i>=0&&i>first;i--){
  if(!memcmp(text+i,q,len)){*wrapped=1;return i;}
 }
 return -1;
}

#pragma once
#include <string.h>
/* Bound both bytes and rows to keep classic TextEdit's signed QuickDraw
   coordinates representable even when a document contains mostly returns. */
enum {DocCap=24576,RowCap=900};
static int normalizeText(char *s,int n){
 int j=0;
 for(int i=0;i<n;i++){
  unsigned char c=s[i];
  if(c==13&&i+1<n&&s[i+1]==10)i++;
  if(c==10)c=13;
  if((c<32&&c!=13&&c!=9)||c==127)return -1;
  s[j++]=(char)c;
 }
 s[j]=0;return j;
}
static int returnsIn(const char *s,int n){
 int count=0;for(int j=0;j<n;j++)if(s[j]==13)count++;
 return count;
}
static int lineBounds(const char *s,int n,const char *q,int *a,int *b){
 int line=0,start=0;
 for(;*q;q++){
  if(*q<'0'||*q>'9')return 0;
  line=line*10+(*q-'0');if(line>RowCap)return 0;
 }
 if(!line)return 0;
 while(--line){
  while(start<n&&s[start]!=13)start++;
  if(start>=n)return 0;
  start++;
 }
 *a=start;
 while(start<n&&s[start]!=13)start++;
 *b=start;return 1;
}
static int findOffset(const char *text,int n,const char *q,int start){
 int len=strlen(q);if(!len||len>n)return -1;
 for(int k=0;k<n;k++){
  int i=(start+k)%n;
  if(i+len<=n&&!memcmp(text+i,q,len))return i;
 }
 return -1;
}

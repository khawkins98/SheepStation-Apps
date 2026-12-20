#pragma once
#include "SourceText.h"

/* A lightweight source outline, not an AppleScript parser. Only named
   declarations at the start of a logical line are navigation targets. */
static int handlerAt(const char *s,int a,int end){
 while(a<end&&(s[a]==' '||s[a]=='\t'))a++;
 if(end-a<4)return -1;
 if(!(((s[a]|32)=='o'&&(s[a+1]|32)=='n')||
      ((s[a]|32)=='t'&&(s[a+1]|32)=='o')))return -1;
 int i=a+2;
 if(s[i]!=' '&&s[i]!='\t')return -1;
 while(i<end&&(s[i]==' '||s[i]=='\t'))i++;
 return i==end||s[i]=='-'?-1:a;
}
typedef struct {int offset,line;} Match;
static int matchingLines(const char *s,int n,const char *q,Match *hits){
 int len=strlen(q),num=0,line=1;
 if(!len)return 0;
 for(int a=0;a<n&&num<RowCap;line++){
  int end=a;while(end<n&&s[end]!=13)end++;
  for(int i=a;i+len<=end;i++)if(!memcmp(s+i,q,len)){
   hits[num++]=(Match){i,line};break;
  }
  a=end+1;
 }
 return num;
}
static int handlerOffset(const char *s,int n,int pos,int direction){
 int first=-1,last=-1,previous=-1;
 for(int a=0;a<n;){
  int end=a;while(end<n&&s[end]!=13)end++;
  int start=handlerAt(s,a,end);
  if(start>=0){
   if(first<0)first=start;
   if(start>pos&&direction>0)return start;
   if(start<pos)previous=start;
   last=start;
  }
  a=end+1;
 }
 return direction>0?first:previous>=0?previous:last;
}

/* A command is a separate statement. Never splice it into the middle of
   a word or overwrite the user's selection. Keep the existing CR after
   the new statement, including in documents without a final return. */
static int insertionPoint(const char *s,int n,int start,int selectionEnd){
 int i=selectionEnd;
 if(i>start&&s[i-1]==13)return i-1;
 while(i<n&&s[i]!=13)i++;
 return i;
}

/* Search only full rows TextEdit can reach without scrolling past either
   end. A short document or stacked palettes may leave no clear row. */
typedef struct {int top,bottom;} CoveredBand;
static int selectionY(int top,int bottom,int h,int row,int rows,const CoveredBand bands[2]){
 int center=(top+bottom-h)/2,best=center,distance=bottom-top;
 for(int y=top;y+h<=bottom;y+=h){
  if(y>top+row*h||y+(rows-row)*h<bottom-h+1)continue;
  if((y<bands[0].bottom&&y+h>bands[0].top)||
     (y<bands[1].bottom&&y+h>bands[1].top))continue;
  int delta=y<center?center-y:y-center;
  if(delta<distance){best=y;distance=delta;}
 }
 return best;
}

#pragma once
#include <string.h>

/* A mark describes the last completed check of this pair. No mark ever
   follows a row index through a folder change or a new catalog scan. */
typedef enum {
 Unchecked,CheckedEqual,DataMismatch,ResourceMismatch,InfoMismatch,
 LengthMismatch,KindMismatch,BothFolders,OnlyHere,OffList,NameTaken
} Comparison;

typedef struct {
 char name[64];
 long dir,file;
 unsigned long d,r,modified,type,creator;
 unsigned short flags;
 Comparison check;
} Entry;

static Entry *findEntry(Entry *rows,int count,const char *name){
 int first=0;
 while(first<count){
  int middle=first+(count-first)/2;
  int order=strcmp(rows[middle].name,name);
  if(!order)return rows+middle;
  if(order<0)first=middle+1;else count=middle;
 }
 return NULL;
}
static Comparison comparison(const Entry *a,const Entry *b,int partial){
 if(!b)return partial?OffList:a->check==NameTaken?NameTaken:OnlyHere;
 if(a->dir||b->dir)return a->dir&&b->dir?BothFolders:KindMismatch;
 if(a->d!=b->d||a->r!=b->r)return LengthMismatch;
 return a->check==b->check?a->check:Unchecked;
}
static int sameDetails(const Entry *a,const Entry *b){
 return a->type==b->type&&a->creator==b->creator&&!((a->flags^b->flags)&0xfeff);
}
/* HFS dates alone cannot detect a same-second edit. These checks reject
   observable replacements during a yield, not arbitrary concurrent changes. */
static int sameSnapshot(const Entry *a,const Entry *b){
 return !a->dir&&!b->dir&&a->file&&a->file==b->file&&a->modified==b->modified&&
        a->d==b->d&&a->r==b->r&&sameDetails(a,b);
}
static const char *comparisonLabel(Comparison c){
 switch(c){
  case CheckedEqual:return "Verified";
  case DataMismatch:return "Data diff";
  case ResourceMismatch:return "Res diff";
  case InfoMismatch:return "Info diff";
  case LengthMismatch:return "Size diff";
  case KindMismatch:return "Kind diff";
  case BothFolders:return "Folder";
  case NameTaken:return "In use";
  case OnlyHere:return "Only";
  case OffList:return "?";
  default:return "Sizes";
 }
}

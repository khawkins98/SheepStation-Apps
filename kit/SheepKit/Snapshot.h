#pragma once
#include "Usage.h"
#include "Digest.h"
#include <stdlib.h>

/* Big endian, independent of host struct layout. Only complete measurements
   are transferable. Directory totals are reconstructed from leaf lengths. */
enum { SnapshotMax=128+UsageLimit*88 };
typedef struct { uint32_t id; int index; } FileIndex;
static int byID(const void *a,const void *b){
 uint32_t x=((const FileIndex*)a)->id,y=((const FileIndex*)b)->id;
 return (x>y)-(x<y);
}
static int indexUsage(const Usage *s,FileIndex *idx){
 for(int i=0;i<s->count;i++)idx[i]=(FileIndex){s->items[i].id,i};
 qsort(idx,s->count,sizeof *idx,byID);
 for(int i=1;i<s->count;i++)if(idx[i-1].id==idx[i].id)return 0;
 return 1;
}
static int completeUsage(const Usage *s){
 return s->state&&!strcmp(s->state,"Complete")&&s->disk[0]&&s->count>0&&s->count<=UsageLimit;
}
static int sameRoot(const Usage *a,const Usage *b){
 return a->items[0].id==b->items[0].id&&a->folderDate==b->folderDate&&
        a->volumeDate==b->volumeDate&&!strcmp(a->disk,b->disk);
}
static void seal(const unsigned char *data,size_t len,unsigned char *hash){
 Digest d;digestInit(&d);digestAdd(&d,data,len);digestEnd(&d,hash);
}
static size_t packUsage(const Usage *s,unsigned char *buf){
 if(!completeUsage(s))return 0;
 FileIndex *idx=malloc(s->count*sizeof *idx);
 if(!idx)return 0;
 int valid=indexUsage(s,idx);free(idx);if(!valid)return 0;
 memcpy(buf,"SDU1",4);put32(buf+4,s->count);
 put32(buf+8,s->volumeDate);put32(buf+12,s->folderDate);
 size_t n=strlen(s->disk);buf[16]=n;memcpy(buf+17,s->disk,n);
 unsigned char *p=buf+17+n;
 for(int i=0;i<s->count;i++){
  const UsageNode *v=s->items+i;
  n=strlen(v->name);
  put32(p,v->id);put32(p+4,v->parent);put32(p+8,v->dir?0:v->d);
  put32(p+12,v->dir?0:v->r);put32(p+16,v->modified);
  p[20]=v->dir;p[21]=n;memcpy(p+22,v->name,n);p+=22+n;
 }
 seal(buf,p-buf,p);return (size_t)(p-buf)+32;
}
/* Parse into scratch storage. Never replace the visible tree on failure. */
static int unpackUsage(Usage *s,const unsigned char *buf,size_t len){
 unsigned char hash[32];
 if(len<51||len>SnapshotMax||memcmp(buf,"SDU1",4))return 0;
 len-=32;seal(buf,len,hash);
 if(memcmp(buf+len,hash,32))return 0;
 uint32_t count=read32(buf+4);
 size_t n=buf[16],pos=17+n;
 if(!count||count>UsageLimit||!n||n>63||pos>len||memchr(buf+17,0,n))return 0;
 memset(s,0,sizeof *s);s->count=count;
 s->volumeDate=read32(buf+8);s->folderDate=read32(buf+12);
 memcpy(s->disk,buf+17,n);
 for(int i=0;i<s->count;i++){
  if(len-pos<22)return 0;
  const unsigned char *p=buf+pos;
  n=p[21];pos+=22+n;
  if(!n||n>63||pos>len||memchr(p+22,0,n)||memchr(p+22,':',n))return 0;
  UsageNode *v=s->items+i;
  uint32_t parent=read32(p+4);
  v->id=(int32_t)read32(p);v->dir=p[20];v->modified=read32(p+16);
  if(!v->id||v->dir>1)return 0;
  if(!i){if(parent||!v->dir)return 0;}
  else if(parent>=(uint32_t)i||!s->items[parent].dir)return 0;
  v->parent=parent;memcpy(v->name,p+22,n);
  v->d=read32(p+8);v->r=read32(p+12);
  if(v->d>=INT32_MAX||v->r>=INT32_MAX||(v->dir&&(v->d||v->r)))return 0;
  int depth=0;
  for(int j=i;j;){
   if(++depth>UsageDepth||(depth==UsageDepth&&v->dir))return 0;
   j=s->items[j].parent;
   s->items[j].d+=v->d;s->items[j].r+=v->r;
  }
  UsageNode *big=s->items+s->largest;
  if(!v->dir&&(!s->largest||v->d+v->r>big->d+big->r))s->largest=i;
 }
 if(pos!=len)return 0;
 FileIndex *idx=malloc(count*sizeof *idx);if(!idx)return 0;
 int ok=indexUsage(s,idx);free(idx);
 if(ok)s->state="Complete";
 return ok;
}

enum { Added=1, Removed=2, Moved=4, Resized=8, Touched=16 };
typedef struct {int before,after,flags;} Change;
typedef struct {Change rows[2*UsageLimit];int count,added,removed,changed;} Comparison;
static int compareUsage(const Usage *a,const Usage *b,Comparison *diff){
 if(!completeUsage(a)||!completeUsage(b)||!sameRoot(a,b))return 0;
 FileIndex *x=malloc((a->count+b->count)*sizeof *x);
 if(!x)return 0;
 FileIndex *y=x+a->count;
 if(!indexUsage(a,x)||!indexUsage(b,y)){free(x);return 0;}
 diff->count=diff->added=diff->removed=diff->changed=0;
 for(int i=0,j=0;i<a->count||j<b->count;){
  Change row={-1,-1,0};
  if(i==a->count||(j<b->count&&y[j].id<x[i].id)){
   row.after=y[j++].index;row.flags=Added;diff->added++;
  }else if(j==b->count||x[i].id<y[j].id){
   row.before=x[i++].index;row.flags=Removed;diff->removed++;
  }else{
   row.before=x[i++].index;row.after=y[j++].index;
   const UsageNode *u=a->items+row.before,*v=b->items+row.after;
   if(u->dir!=v->dir){free(x);return 0;}
   if(strcmp(u->name,v->name)||a->items[u->parent].id!=b->items[v->parent].id)row.flags|=Moved;
   if(!u->dir){
    if(u->d!=v->d||u->r!=v->r)row.flags|=Resized;
    if(u->modified!=v->modified)row.flags|=Touched;
   }
   if(!row.flags)continue;
   diff->changed++;
  }
  diff->rows[diff->count++]=row;
 }
 free(x);return 1;
}

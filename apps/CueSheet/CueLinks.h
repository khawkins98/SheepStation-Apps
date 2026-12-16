#pragma once
#include <string.h>

enum { Max=24 };
typedef struct {char path[256],note[256];int unavailable;} Cue;

static char *cueLeaf(Cue *cue){
 char *p=strrchr(cue->path,':');
 return p?p+1:cue->path;
}

/* Each positive ID identifies a possible replacement in the same HFS
   folder. Compare *all* original paths before changing any. Two distinct
   sources may share a name, even when case differences hide the collision.
   Repeated use of the very same source is safe to repair together. */
static int repairCues(Cue *cues,int n,const Cue *matches,const long *ids){
 int repair[Max]={0},changed=0;
 for(int i=0;i<n;i++){
  if(!cues[i].unavailable||ids[i]<=0||!matches[i].path[0])continue;
  repair[i]=1;
  for(int j=0;j<n;j++)
   if(ids[i]==ids[j]&&strcmp(cues[i].path,cues[j].path)){repair[i]=0;break;}
 }
 for(int i=0;i<n;i++)if(repair[i]){
  strcpy(cues[i].path,matches[i].path);
  cues[i].unavailable=0;
  changed++;
 }
 return changed;
}

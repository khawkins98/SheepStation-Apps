#include "../apps/CueSheet/CueLinks.h"
#include <assert.h>
#include <stdio.h>

int main(void){
 Cue show[Max]={
  {"Old:Cues:Intro.wav","Start",1},
  {"Old:Cues:Intro.wav","Reprise",1},
  {"Old:Cues:Other.wav","Keep",0},
  {"Old:Cues:Bell.wav","House",1},
  {"Old:Effects:bell.wav","Stage",1},
  {"::Cues:Curtain.wav","Still missing",1},
  {"::Cues:Unsupported.wav","Bad header",1},
  {"::Cues:Other.wav","Ambiguous with good file",1},
  {"Unqualified.wav","Unqualified",1}
 };
 Cue matches[Max]={
  {"New:Intro.wav","",0},{"New:Intro.wav","",0},{"New:Other.wav","",0},
  {"New:Bell.wav","",0},{"New:Bell.wav","",0},{"New:Curtain.wav","",0},
  {"","",0},{"New:Other.wav","",0},{"New:Unqualified.wav","",0}
 };
 long ids[Max]={11,11,12,13,13,0,15,12,16};
 assert(!strcmp(cueLeaf(show+5),"Curtain.wav"));
 assert(!strcmp(cueLeaf(show+8),"Unqualified.wav"));
 assert(repairCues(show,9,matches,ids)==3);
 assert(!strcmp(show[0].path,"New:Intro.wav")&&!show[0].unavailable);
 assert(!strcmp(show[1].path,"New:Intro.wav")&&!show[1].unavailable);
 assert(!strcmp(show[0].note,"Start")&&!strcmp(show[1].note,"Reprise"));
 assert(!strcmp(show[2].path,"Old:Cues:Other.wav")&&!show[2].unavailable);
 assert(!strcmp(show[3].path,"Old:Cues:Bell.wav"));
 assert(!strcmp(show[4].path,"Old:Effects:bell.wav"));
 assert(!strcmp(show[5].path,"::Cues:Curtain.wav"));
 assert(!strcmp(show[6].path,"::Cues:Unsupported.wav"));
 assert(!strcmp(show[7].path,"::Cues:Other.wav"));
 for(int i=3;i<8;i++)assert(show[i].unavailable);
 assert(!strcmp(show[8].path,"New:Unqualified.wav")&&!show[8].unavailable);
 assert(repairCues(show,9,matches,ids)==0);
 for(int i=0;i<Max;i++){
  snprintf(show[i].path,256,"Old:%d.wav",i);
  memset(show[i].note,'N',255);show[i].note[255]=0;
  show[i].unavailable=1;
  memset(matches[i].path,'P',255);matches[i].path[0]='A'+i;matches[i].path[255]=0;
  ids[i]=60+i;
 }
 assert(repairCues(show,Max,matches,ids)==Max);
 for(int i=0;i<Max;i++){
  assert(!strcmp(show[i].path,matches[i].path));
  assert(strlen(show[i].note)==255&&!show[i].unavailable);
 }
 puts("CueSheet relink checks passed");
 return 0;
}

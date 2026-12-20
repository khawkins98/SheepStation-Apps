#pragma once
/* Slot zero is the built-in demonstration. Keep file references for the
   session only. At most one decoded clip occupies the sample buffer. */
enum { TrackLimit=8 };
typedef struct {FSSpec file;unsigned frames,rate;} Track;
static int trackIndex(const Track *list,int count,const FSSpec *file){
 for(int i=1;i<count;i++){
  const FSSpec *s=&list[i].file;
  if(s->vRefNum==file->vRefNum&&s->parID==file->parID&&
     s->name[0]==file->name[0]&&!memcmp(s->name+1,file->name+1,s->name[0]))return i;
 }
 return count;
}
static int trackAt(int y,int count){
 int i=(y-22)/20;
 return y>=22&&i<count?i:-1;
}
static int advanceTrack(int enabled,int index,int count,unsigned begin,unsigned end,unsigned length){
 return enabled&&!begin&&end==length&&index+1<count;
}

/* A failed read can leave the playlist cursor on a different row from
   the decoded audio. Removing that row must preserve the loaded clip. */
static int removeRow(Track *list,int *count,int *current,int row){
 if(row<=0||row>=*count)return 0;
 memmove(list+row,list+row+1,(*count-row-1)*sizeof *list);
 --*count;
 if(row==*current)*current=0;
 else if(row<*current)--*current;
 return 1;
}

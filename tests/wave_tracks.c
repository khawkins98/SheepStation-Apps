#include <assert.h>
#include <string.h>
typedef struct {short vRefNum;long parID;unsigned char name[64];} FSSpec;
#include "../apps/WaveDeck/Tracks.h"

#include "../apps/WaveDeck/Export.h"
#include "../apps/CueSheet/CuePCM.h"

static void selection(unsigned lanes){
 /* Ignore both guard frames. Split the selection at an export block boundary. */
 int16_t source[2051*2]={1,2,-32768,32767},decoded[2049*2];
 unsigned char file[44+2049*4];
 source[2049*2]=-1;source[2049*2+1]=256;
 source[2050*2]=3;
 unsigned bytes=2049*2*lanes;
 waveHeader(file,2049,44100,lanes);
 waveBlock(file+44,source+2,2048,lanes);
 waveBlock(file+44+2048*2*lanes,source+2049*2,1,lanes);
 assert(le32(file+4)==36+bytes&&le32(file+40)==bytes);
 assert(le32(file+28)==44100*2*lanes);
 assert(file[44]==0&&file[45]==128);
 Audio a;
 assert(!parse(&a,file,43+bytes));
 assert(parse(&a,file,44+bytes));
 assert(a.frames==2049&&a.rate==44100&&a.bits==16&&a.channels==lanes);
 decode(a,decoded);
 for(unsigned i=0;i<2049;i++){
  assert(decoded[2*i]==source[2*i+2]);
  assert(decoded[2*i+1]==source[2*i+1+lanes]);
 }
}

int main(void){
 selection(1);selection(2);
 Track list[TrackLimit]={0};
 FSSpec file={1,2,{3,'o','n','e'}};
 assert(trackIndex(list,1,&file)==1);
 list[1].file=file;
 assert(trackIndex(list,TrackLimit,&file)==1);
 file.parID++;
 assert(trackIndex(list,2,&file)==2);
 file.parID--;file.vRefNum++;
 assert(trackIndex(list,2,&file)==2);
 file.vRefNum--;file.name[0]--;
 assert(trackIndex(list,TrackLimit,&file)==TrackLimit);
 assert(trackAt(21,8)==-1&&trackAt(22,8)==0);
 assert(trackAt(41,2)==0&&trackAt(42,2)==1&&trackAt(62,2)==-1);
 assert(trackAt(181,8)==7&&trackAt(182,8)==-1);
 assert(advanceTrack(1,0,2,0,40,40));
 assert(!advanceTrack(0,0,2,0,40,40));
 assert(!advanceTrack(1,0,2,1,40,40));
 assert(!advanceTrack(1,0,2,0,39,40));
 assert(!advanceTrack(1,1,2,0,40,40));

 /* All file paths have gone offline. Free a slot while the demonstration
    remains loaded, then remove a row before and after a decoded WAV. */
 int count=TrackLimit,current=0;
 for(int i=1;i<count;i++)list[i].file.parID=i;
 assert(!removeRow(list,&count,&current,0));
 assert(!removeRow(list,&count,&current,count));
 assert(removeRow(list,&count,&current,1));
 assert(count==TrackLimit-1&&current==0&&list[1].file.parID==2);
 assert(trackIndex(list,count,&file)==count);
 current=3;
 assert(removeRow(list,&count,&current,1));
 assert(current==2&&list[current].file.parID==4);
 assert(removeRow(list,&count,&current,count-1));
 assert(current==2&&list[current].file.parID==4);
 assert(removeRow(list,&count,&current,current));
 assert(current==0&&count==TrackLimit-4);
}

#include <assert.h>
#include <string.h>
typedef struct {short vRefNum;long parID;unsigned char name[64];} FSSpec;
#include "../apps/WaveDeck/Tracks.h"

int main(void){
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
}

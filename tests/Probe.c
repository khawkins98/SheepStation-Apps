#include <Multiverse.h>
#include <stdio.h>
#include "../apps/WaveDeck/pcm.h"

int main(void){
 static unsigned char payload[]={0,128,255};
 Audio audio={payload,8000,3,8,1};
 int16_t pcm[6]={0};
 decode(audio,pcm);
 char report[120];
 int length=snprintf(report,sizeof report,"PPC %s %d %d %d %d %d %d\r",RUN_ID,
                     pcm[0],pcm[1],pcm[2],pcm[3],pcm[4],pcm[5]);
 if(length<=0||length>=(int)sizeof report)return 1;

 /* LaunchAPPLServer creates out and collects its contents after quit. */
 short ref;
 if(FSOpen((ConstStr255Param)"\003out",0,&ref))return 1;
 LONGINT written=length;
 OSErr error=SetFPos(ref,fsFromLEOF,0);
 if(!error)error=FSWrite(ref,&written,report);
 OSErr closeError=FSClose(ref);
 return error||written!=length||closeError||FlushVol(NULL,0);
}

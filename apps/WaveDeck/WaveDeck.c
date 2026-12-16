#include "LabSave.h"
#include "Family.h"
#include "pcm.h"
#include <stdio.h>
enum {width=568,height=337,OpenClip=1,MakeClip,PlayClip,StopClip};
static ExtSoundHeader hdr;
static SndChannelPtr channel;
static short samples[524288*2];
static unsigned rate,frames,bits,channels,start,progress,peaks[2][250];
static char title[256],status[96];
static void redraw(void){LabRefresh();}
static void stop(void){
 if(channel){SndDisposeChannel(channel,true);channel=NULL;}
 strcpy(status,"Stopped");progress=0;redraw();
}
static void analyze(void){
 memset(peaks,0,sizeof(peaks));
 for(unsigned i=0;i<frames;i++)for(unsigned c=0;c<2;c++){
  int s=samples[2*i+c];
  unsigned *v=&peaks[c][i*250/frames],m=s<0?-s:s;
  if(m>*v)*v=m;
 }
 strcpy(status,"Ready");redraw();
}
static void generate(void){
 stop();rate=44100;frames=rate*4;bits=16;channels=2;
 strcpy(title,"Counterpoint  /  Triangle pair");
 for(unsigned i=0;i<frames;i++)for(unsigned c=0;c<2;c++){
  int phase=(i*(c?550:330))%rate;
  int tri=(phase<22050?phase:44100-phase)*2-22050;
  int beat=rate/(c?4:2),t=i%beat;
  int env=t<400?t*(beat-400)/400:beat-t;
  samples[i*2+c]=tri*env/beat;
 }
 analyze();
}
static void play(void){
 stop();
 OSErr e=SndNewChannel(&channel,sampledSynth,0xc0,NULL);
 hdr.samplePtr=(Ptr)samples;hdr.numChannels=2;hdr.sampleRate=(Fixed)(rate<<16);
 hdr.baseFrequency=60;hdr.encode=extSH;hdr.numFrames=frames;hdr.sampleSize=16;
 SndCommand cmd={bufferCmd,0,(LONGINT)&hdr};
 if(!e)e=SndDoCommand(channel,&cmd,true);
 if(e){stop();sprintf(status,"Sound Manager error %d",e);}
 else{start=TickCount();strcpy(status,"Playing");}
 redraw();
}
static void openWav(void){
 LabOptions opts={0};LabReply reply={0};FSSpec file;GrafPtr port;
 stop();
 OSErr e=NavGetDefaultDialogOptions(&opts.api);
 if(!e){
  LabPString(opts.api.windowTitle,"Open a WAV file");
  GetPort(&port);
  e=NavGetFile(NULL,&reply.api,&opts.api,NULL,NULL,NULL,NULL,NULL);SetPort(port);
  if(!e){
   e=reply.api.validRecord?LabSelection(&reply,&file):userCanceledErr;
   NavDisposeReply(&reply.api);
  }
 }
 short ref;LONGINT n=0;Ptr data=NULL;Audio audio;
 if(!e)e=FSpOpenDF(&file,fsRdPerm,&ref);
 if(!e){
  e=GetEOF(ref,&n);
  if(!e&&(n<12||n>3145728))e=paramErr;
  if(!e&&!(data=NewPtr(n)))e=memFullErr;
  if(!e)e=FSRead(ref,&n,data);
  FSClose(ref);
 }
 if(!e&&!parse(&audio,(U8*)data,n))e=paramErr;
 if(!e){
  decode(audio,samples);frames=audio.frames;rate=audio.rate;
  channels=audio.channels;bits=audio.bits;
  memcpy(title,file.name+1,file.name[0]);title[file.name[0]]=0;analyze();
 }else if(e==userCanceledErr)strcpy(status,"Open canceled");
 else if(e==paramErr)strcpy(status,"Unsupported or too long. Choose a short PCM WAV.");
 else sprintf(status,"Open error %d",e);
 if(data)DisposePtr(data);
 redraw();
}
static void draw(void){
 char b[96];
 unsigned long fg=LabText(),bg=LabSurface();
 boxFill(0,0,width,height,bg);
 familyBar(width,170,"WaveDeck","PCM player");
 font(12,bold,fg);clipped(178,21,372,title);
 font(10,0,fg);
 sprintf(b,"%u Hz    /    %u bit    /    %s",rate,bits,channels==1?"Mono":"Stereo");
 label(178,36,b);
 bevel(12,55,544,181,FamilyNight,1);
 /* Match the ruler to elapsed time. The channel position is a TickCount
    estimate, not a Sound Manager sample-accurate seek position. */
 for(int i=0;i<=20;i++){
  int x=41+i*25;
  boxFill(x,84-i%5,1,i%5?3:6,FamilyBlue);
  if(i%5==0){
   unsigned cs=(frames*5*i)/rate;
   sprintf(b,"%u.%02u",cs/100,cs%100);
   font(10,0,FamilyMist);label(x-TextWidth(b,0,strlen(b))/2,77,b);
   boxFill(x,91,1,132,FamilyGrid);
  }
 }
 for(int j=0;j<2;j++){
  int y=124+65*j;
  unsigned long rgb=j?FamilyHoney:FamilyMint;
  boxFill(41,y,500,1,0x657a89);font(10,bold,rgb);label(23,y+4,j?"R":"L");
  for(int x=0;x<250;x++){
   int h=peaks[j][x]*29/32768;
   boxFill(41+2*x,y-h,2,2*h+1,rgb);
   if(h>4)boxFill(41+2*x,y-h,2,1,FamilyMist);
  }
 }
 int head=500*progress/frames;
 boxFill(41+head,89,1,137,paper);
 for(int i=0;i<5;i++)boxFill(37+head+i,87+i,9-2*i,1,paper);
 bevel(40,243,502,9,shade,1);
 if(head)boxFill(41,244,head,7,FamilySky);
 font(10,bold,fg);
 sprintf(b,"%u.%02u s   /   %u.%02u s",progress/rate,progress*100/rate%100,frames/rate,frames*100/rate%100);
 label(431,283,b);
 familyFooter(width,height,status,channel?FamilyRust:FamilySage);
 number(492,326,frames);label(498,326,"frames");
}
static void action(int n){
 if(n==OpenClip)openWav();
 if(n==MakeClip)generate();
 if(n==PlayClip)play();
 if(n==StopClip)stop();
}
static void key(int c){
 if(c==' ')action(channel?StopClip:PlayClip);
}
static unsigned idle(void){
 if(!channel)return 30;
 SCStatus st;unsigned ticks=TickCount()-start;
 /* Early disposal truncates playback. Allow the channel to drain. */
 if(ticks>frames*60/rate+60&&((!SndChannelStatus(channel,sizeof(st),&st)&&!st.scChannelBusy)||ticks>frames*60/rate+120)){
  stop();progress=frames;strcpy(status,"Finished");
  return 30;
 }
 unsigned next=ticks*rate/60;
 if(next>frames)next=frames;
 if(next!=progress){
  int from=500*progress/frames,to=500*next/frames;
  progress=next;
  /* Restore just the swept columns and counter, outside native controls. */
  LabInvalidate(36+from,86,to-from+11,167);
  LabInvalidate(424,262,132,29);
 }
 return 4;
}
int main(void){
 static const LabItem menu[]={
  {"Open...",'O',OpenClip},{"Generate",'G',MakeClip},
  {"Play",'P',PlayClip},{"Stop",'.',StopClip},{"Quit",'Q',LabQuit},{NULL,0,0}
 };
 if(!LabBegin("WaveDeck",width,height,menu))return 1;
 for(int i=0;i<4;i++)if(!LabButton(menu[i].id,menu[i].title,15+i*99,265,90))return 1;
 generate();
 LabRun((LabActions){draw,action,NULL,key,idle});
 /* LabRun has disposed the window, so do not call stop() and repaint it. */
 if(channel)SndDisposeChannel(channel,true);
 return 0;
}

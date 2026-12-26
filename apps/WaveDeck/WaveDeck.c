#include "LabSave.h"
#include "Family.h"
#include "pcm.h"
#include <stdio.h>
enum {width=390,height=242,OpenClip=1,MakeClip,PlayClip,StopClip,SelectClip,PauseClip,
      PreviousClip,NextClip,RemoveClip,Advance,SendClip,
      columns=320,leftEdge=40,topEdge=79,bottomEdge=143};
static ExtSoundHeader hdr;
static SndChannelPtr channel;
static short samples[524288*2];
static unsigned rate,frames,bits,channels,start,progress;
static unsigned origin;
static enum { Idle, Playing, Paused } state;
static unsigned first,last,peak[2],live[2];
static int anchor,tracking;
typedef struct {int low,high;} Span;
static Span wave[2][columns];
static int column(unsigned frame){return frame*columns/frames;}
static unsigned boundary(int x){
 /* Round up to the first frame whose plotted column is at least x. */
 return (frames*x+columns-1)/columns;
}
static unsigned columnStart(int x){
 /* When a frame spans several pixels, cue the same sample we draw. */
 unsigned begin=boundary(x);
 return begin==boundary(x+1)?begin-1:begin;
}
static void measure(unsigned begin,unsigned end,unsigned *result){
 result[0]=result[1]=0;
 for(unsigned i=begin;i<end;i++)for(int c=0;c<2;c++){
  int v=samples[2*i+c];
  unsigned m=v<0?-v:v;
  if(m>result[c])result[c]=m;
 }
}
static char title[256],status[96];
#include "Tracks.h"
static LabPalette playlist,levels;
static Track tracks[TrackLimit];
static int current,selectedTrack,total=1;
static void redraw(void){
 char item[40];
 LabEnable(SendClip,selectedTrack==current&&last>first);
 LabEnable(PreviousClip,selectedTrack>0);
 LabEnable(NextClip,selectedTrack+1<total);
 LabEnable(RemoveClip,selectedTrack>0);
 if(selectedTrack)sprintf(item,"Remove Track %d from Playlist",selectedTrack+1);
 else strcpy(item,"Remove from Playlist");
 LabRenameCommand(RemoveClip,item);
 LabPaletteRefresh(&playlist);LabPaletteRefresh(&levels);LabRefresh();
}
static void transport(int next,unsigned frame,const char *message){
 if(next!=Playing&&channel){SndDisposeChannel(channel,true);channel=NULL;}
 state=next;
 progress=frame;
 LabTitle(PlayClip,state==Paused?"Resume":state==Playing?"Restart":"Play");
 LabEnable(PauseClip,state==Playing);
 LabEnable(StopClip,state!=Idle||progress!=first);
 strcpy(status,message);
 redraw();
}
static void stop(void){transport(Idle,first,"Stopped");}
/* Tracking a menu can suspend idle. Estimate from the current submission,
   even when the displayed clock has not repainted since the menu opened. */
static unsigned position(unsigned ticks){
 if(ticks>=(last-origin)*60/rate+1)return last;
 unsigned frame=origin+ticks*rate/60;
 return frame<last?frame:last;
}
static void pauseClip(void){
 if(state!=Playing)return;
 unsigned frame=position(TickCount()-start);
 if(frame<last)transport(Paused,frame,"Paused");
 else transport(Idle,last,"Finished");
}
static void selectRange(unsigned begin,unsigned end){
 first=begin;last=end;
 measure(first,last,peak);
 LabEnable(SelectClip,first||last!=frames);
 transport(Idle,first,first||last!=frames?"Selection ready":"Ready");
}
static void analyze(void){
 for(int x=0;x<columns;x++){
  unsigned begin=columnStart(x),end=boundary(x+1);
  for(int c=0;c<2;c++){
   int v=samples[2*begin+c];
   Span span={v,v};
   for(unsigned i=begin+1;i<end;i++){
    v=samples[2*i+c];
    if(v<span.low)span.low=v;
    if(v>span.high)span.high=v;
   }
   wave[c][x]=span;
  }
 }
 selectRange(0,frames);
}
static void generate(void){
 selectedTrack=current=0;stop();rate=44100;frames=rate*4;bits=16;channels=2;
 strcpy(title,"Counterpoint");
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
 /* A resume changes the submitted buffer, never the selected range. */
 origin=state==Paused&&progress>=first&&progress<last?progress:first;
 if(channel){SndDisposeChannel(channel,true);channel=NULL;}
 OSErr e=SndNewChannel(&channel,sampledSynth,0xc0,NULL);
 hdr.samplePtr=(Ptr)(samples+2*origin);hdr.numChannels=2;hdr.sampleRate=(Fixed)(rate<<16);
 hdr.baseFrequency=60;hdr.encode=extSH;hdr.numFrames=last-origin;hdr.sampleSize=16;
 SndCommand cmd={bufferCmd,0,(LONGINT)&hdr};
 if(!e)e=SndDoCommand(channel,&cmd,true);
 if(e){stop();sprintf(status,"Sound Manager error %d",e);}
 else{start=TickCount();
  live[0]=live[1]=0;transport(Playing,origin,first||last!=frames?"Playing selection":"Playing");}
 redraw();
}
static void loadError(OSErr e){
 if(e==userCanceledErr)strcpy(status,"Open canceled");
 else if(e==paramErr)strcpy(status,"Choose a shorter PCM WAV or check the file.");
 else sprintf(status,"Cannot read clip (%d). Check the source.",e);
 redraw();
}

/* Validate before replacing the current samples. Missing files and failed
   imports leave the selection and any resume point intact. */
static int loadFile(FSSpec *file,int index){
 short ref;LONGINT n=0;Ptr data=NULL;Audio audio;
 OSErr e=FSpOpenDF(file,fsRdPerm,&ref);
 if(!e){
  e=GetEOF(ref,&n);
  if(!e&&(n<12||n>3145728))e=paramErr;
  if(!e&&!(data=NewPtr(n)))e=memFullErr;
  if(!e)e=FSRead(ref,&n,data);
  FSClose(ref);
 }
 if(!e&&!parse(&audio,(U8*)data,n))e=paramErr;
 if(e){if(data)DisposePtr(data);loadError(e);return 0;}
 stop();
 decode(audio,samples);DisposePtr(data);
 frames=audio.frames;rate=audio.rate;channels=audio.channels;bits=audio.bits;
 memcpy(title,file->name+1,file->name[0]);title[file->name[0]]=0;
 tracks[index]=(Track){*file,frames,rate};
 if(index==total)total++;
 current=selectedTrack=index;analyze();return 1;
}
static void openWav(void){
 LabOptions opts={0};LabReply reply={0};FSSpec file;GrafPtr port;
 pauseClip();
 OSErr e=NavGetDefaultDialogOptions(&opts.api);
 if(!e){
  LabPString(opts.api.windowTitle,"Add a WAV to the playlist");
  GetPort(&port);
  e=NavGetFile(NULL,&reply.api,&opts.api,NULL,NULL,NULL,NULL,NULL);SetPort(port);
  if(!e){
   e=reply.api.validRecord?LabSelection(&reply,&file):userCanceledErr;
   NavDisposeReply(&reply.api);
  }
 }
 if(e){loadError(e);return;}
 int index=trackIndex(tracks,total,&file);
 if(index>=TrackLimit){strcpy(status,"Playlist full. Remove a file first.");redraw();return;}
 loadFile(&file,index);
}
static void choose(int i,int autoplay){
 if(i<0||i>=total)return;
 if(i==current){
  if(selectedTrack!=current){selectedTrack=current;strcpy(status,"Loaded track selected.");redraw();}
  return;
 }
 selectedTrack=i;
 pauseClip();
 if(!i)generate();
 else if(!loadFile(&tracks[i].file,i)){
  sprintf(status,"Track %d failed. Command-D removes it. Play uses %d.",i+1,current+1);
  redraw();return;
 }
 if(autoplay)play();
}
static void pickTrack(Point p){
 tracking=0;
 choose(trackAt(p.v,total),state==Playing);
}
static void removeTrack(void){
 int loaded=selectedTrack==current;
 if(!removeRow(tracks,&total,&current,selectedTrack))return;
 selectedTrack=current;
 if(loaded)generate();
 strcpy(status,"Removed from playlist. File unchanged.");redraw();
}
static void clockText(char *b,unsigned frame){
 unsigned ms=frame*1000/rate;
 sprintf(b,"%u.%03u",ms/1000,ms%1000);
}
static void counter(void){
 /* Fixed digit cells keep the decimal and seconds stationary. */
 static const unsigned masks[]={63,6,91,79,102,109,125,7,127,111};
 static const int bar[][4]={{2,0,8,2},{10,2,2,8},{10,12,2,8},{2,20,8,2},
                              {0,12,2,8},{0,2,2,8},{2,10,8,2}};
 unsigned cs=progress*100/rate;
 for(int i=3;i>=0;i--,cs/=10){
  int x=25+16*i+(i>=2?5:0);
  for(int k=0;k<7;k++){
   const int *r=bar[k];
   boxFill(x+r[0],53+r[1],r[2],r[3],masks[cs%10]&(1<<k)?0xbaffdd:0x263e42);
  }
 }
 boxFill(56,72,3,3,FamilyMint);
 font(12,0,FamilyMint);label(96,74,"s");
}
#include "Views.h"
static void track(int x){
 if(x<0)x=0;
 if(x>=columns)x=columns-1;
 int a=x<anchor?x:anchor,b=x>anchor?x:anchor;
 unsigned begin=columnStart(a),end=x==anchor?frames:boundary(b+1);
 if(begin!=first||end!=last)selectRange(begin,end);
}
static void click(Point p){
 if(p.h<leftEdge||p.h>=leftEdge+columns||p.v<topEdge||p.v>=bottomEdge)return;
 stop();
 tracking=1;anchor=p.h-leftEdge;track(anchor);
}
#include "Send.h"
static void action(int n){
 tracking=0;
 if(n==SendClip)sendClip();
 if(n==SelectClip){stop();selectRange(0,frames);}
 if(n==OpenClip)openWav();
 if(n==MakeClip)generate();
 if(n==PreviousClip)choose(selectedTrack-1,state==Playing);
 if(n==NextClip)choose(selectedTrack+1,state==Playing);
 if(n==RemoveClip)removeTrack();
 if(n==PlayClip)play();
 if(n==PauseClip)pauseClip();
 if(n==StopClip)stop();
}
static void key(int c){
 if(c==30||c==28)action(PreviousClip);
 if(c==31||c==29)action(NextClip);
 if(c==27)action(StopClip);
 if(c==' ')action(channel?StopClip:PlayClip);
}
static unsigned idle(void){
 static int prepared;
 if(!prepared){prepared=1;prepareViews();}
 if(tracking){
  Point p;GetMouse(&p);
  track(p.h-leftEdge);
  tracking=Button();
  return 1;
 }
 if(!channel)return 30;
 unsigned duration=(last-origin)*60/rate;
 SCStatus st;unsigned ticks=TickCount()-start;
 /* Poll only after the nominal end. Keep the existing two-second bound
    for a stuck channel. A full extra second before the first status
    check left nearly a second of silence between short playlist items. */
 if(ticks>duration&&((!SndChannelStatus(channel,sizeof(st),&st)&&!st.scChannelBusy)||ticks>duration+120)){
  transport(Idle,last,"Finished");
  /* Auditioning just a selection must never start another track. */
  if(advanceTrack(LabValue(Advance),current,total,first,last,frames))choose(current+1,1);
  return channel?1:30;
 }
 unsigned next=position(ticks);
 if(next!=progress){
  int from=column(progress),to=column(next);
  measure(progress,next,live);
  progress=next;
  /* Restore just the swept columns and counter, outside native controls. */
  LabInvalidate(leftEdge+from-5,78,to-from+11,67);
  LabInvalidate(22,50,86,27);
  LabPaletteRefresh(&levels);
 }
 return 4;
}
int main(void){
 static const LabItem menu[]={
  {"Add WAV...",'O',OpenClip},{"Generate",'G',MakeClip},
  {"Send Selection to CueSheet...",'S',SendClip},
  {"Play",'P',PlayClip},{"Pause",'H',PauseClip},{"Stop",'.',StopClip},
  {"Select All",'A',SelectClip},{"Previous",'[',PreviousClip},{"Next",']',NextClip},
  {"Remove from Playlist",'D',RemoveClip},{"Quit",'Q',LabQuit},{NULL,0,0}
 };
 if(!LabBegin("WaveDeck",width,height,menu))return 1;
 if(!LabButton(OpenClip,"Add WAV...",290,9,91)||
    !LabButton(PreviousClip,"Previous",10,156,79)||!LabButton(PlayClip,"Play",95,156,78)||
    !LabButton(PauseClip,"Pause",179,156,66)||!LabButton(StopClip,"Stop",251,156,60)||
    !LabButton(NextClip,"Next",317,156,63)||!LabCheck(Advance,"Play next track",14,185,146))return 1;
 tracks[0].frames=44100*4;tracks[0].rate=44100;
 generate();
 LabRun((LabActions){draw,action,click,key,idle});
 if(channel)SndDisposeChannel(channel,true);
 return 0;
}

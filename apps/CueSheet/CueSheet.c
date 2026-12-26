#include "ToolboxPPC.h"
#include "LabKit.h"
#include "Forks.h"
#include "Family.h"
#include "Selection.h"
#include "CueParse.h"
#include "CueLinks.h"
#include "CuePCM.h"
#include "CueStream.h"
#include <stdio.h>
enum {Load=1, Save, Add, Link, Remove, Up, Down, Go, Halt, Next, Prev, EditNote, Stay, Recent1, Recent2, Recent3, CheckLinks, RepairLinks, OrderScroll, ArmLive, Rows=7, RowTop=139, RowHeight=20};
static Cue show[Max],temp[Max];
static char sheet[Max*514+1],status[150];
static TEHandle text;
static short W=720,H=414;
static Rect view;
static int count=3,sel,top,editing,front,dirty,playing=-1,inDialog;
static char title[256]="Untitled";
static Folder base;
static ExtSoundHeader hdr;
static SndChannelPtr channel;
static short samples[524288*2];
static unsigned rate,frames,start,progress,peaks[300];
static char *leaf(int i);
#include "Monitor.h"
static void msg(const char *s){snprintf(status,sizeof status,"%s",s);LabRefresh();}
static void style(void){TextFont(3);TextFace(0);TextSize(12);ForeColor(blackColor);BackColor(whiteColor);}
void LabDocumentActivate(int active){
 front=active;style();if(front&&editing)TEActivate(text);else TEDeactivate(text);
}
static void focus(int on){editing=on;LabDocumentActivate(front);LabRefresh();}
static void disableDrops(void);
static void transport(void);
static void stop(void){
 if(channel)SndDisposeChannel(channel,true);
 cueStreamClose();
 channel=NULL;playing=-1;progress=0;transport();
}
void LabDocumentDispose(void){stop();disableDrops();TEDeactivate(text);TEDispose(text);}
static void documentName(const FSSpec *file){
 Str255 name;
 if(file){memcpy(title,file->name+1,file->name[0]);title[file->name[0]]=0;}
 LabPString(name,title);SetWTitle(LabWindow(),name);
}
static void selectCue(int i){
 focus(0);status[0]=0;sel=i;
 if(i<top)top=i;
 if(i>=top+Rows)top=i-Rows+1;
 int last=count>Rows?count-Rows:0;
 if(top>last)top=last;
 LabRange(OrderScroll,top,last);
 transport();
 style();int n=strlen(show[i].note);
 TESetText((Ptr)show[i].note,n,text);TESetSelect(n,n,text);TESelView(text);
}
static char *leaf(int i){return cueLeaf(&show[i]);}
static OSErr choose(FSSpec *f,const char *labelText){
 LabOptions opt={0};LabReply rep={0};GrafPtr port;
 OSErr e=NavGetDefaultDialogOptions(&opt.api);if(e)return e;
 opt.api.dialogOptionFlags&=~(1UL<<7);LabPString(opt.api.windowTitle,labelText);
 inDialog=1;GetPort(&port);e=NavGetFile(NULL,&rep.api,&opt.api,NULL,NULL,NULL,NULL,NULL);SetPort(port);inDialog=0;
 if(!e){e=rep.api.validRecord?LabSelection(&rep,f):userCanceledErr;NavDisposeReply(&rep.api);}
 return e;
}
static int pathFor(FSSpec *f,char *dst){
 Str255 name;CInfoPBRec pb;long id=f->parID;
 int n=f->name[0];memcpy(dst,f->name+1,n);dst[n]=0;
 while(id>=2){
  if(catalog(f->vRefNum,id,name,-1,&pb)||!name[0]||n+name[0]+1>255)return 0;
  memmove(dst+1+name[0],dst,n+1);memcpy(dst,name+1,name[0]);dst[name[0]]=':';
  n+=name[0]+1;id=pb.dirInfo.ioDrParID;
 }
 return !strpbrk(dst,"\t\r\n");
}
#include "Recent.h"
static void transport(void){
 /* Keep note editing and Stop available during playback. Do not offer
    commands that would open a file dialog and starve audio refills. */
 LabPaletteRefresh(&monitor);
 LabEnable(ArmLive,playing>=0);
 LabEnable(Go,!channel);
 LabEnable(Halt,channel!=NULL);
 for(int i=Load;i<=Link;i++)LabEnable(i,!channel&&(i!=Add||count<Max));
 LabEnable(Remove,!channel&&count>1);
 LabEnable(Up,!channel&&sel>0);
 LabEnable(Down,!channel&&sel+1<count);
 LabEnable(Prev,sel>0);
 LabEnable(Next,sel+1<count);
 for(int i=Recent1;i<=Recent3;i++)LabEnable(i,!channel&&prefs.paths[i-Recent1][0]);
 LabEnable(CheckLinks,!channel);
 LabEnable(RepairLinks,!channel);
 LabEnable(Stay,!channel);
}

static OSErr loadSound(FSSpec *f){
 short ref=0;LONGINT n=0;Ptr data=NULL;Audio audio;
 OSErr e=FSpOpenDF(f,fsRdPerm,&ref);
 if(!e)e=GetEOF(ref,&n);
 if(!e&&(n<12||n>3145728))e=paramErr;
 if(!e&&!(data=NewPtr(n)))e=memFullErr;
 if(!e)e=readExact(ref,data,n);
 e=closeRef(&ref,e);
 if(!e&&!parse(&audio,(U8*)data,n))e=paramErr;
 if(!e){
  decode(audio,samples);frames=audio.frames;rate=audio.rate;
  memset(peaks,0,sizeof peaks);
  for(unsigned i=0;i<frames;i++){
   int s=samples[i*2];unsigned m=s<0?-s:s,*v=peaks+i*300/frames;if(m>*v)*v=m;
  }
 }
 if(data)DisposePtr(data);
 return e;
}
/* Retain the original application-relative semantics of the bundled
   ::Cues paths. Picker replacements use absolute Classic paths. */
static OSErr resolveCue(int i,FSSpec *file){
 Str255 p;LabPString(p,show[i].path);
 return FSMakeFSSpec(base.vol,base.id,p,file);
}
static int unavailable(void){
 int n=0;
 for(int i=0;i<count;i++)n+=show[i].unavailable;
 return n;
}
enum LinkTask { StartupScan, CheckList, RepairList };
static void checkLinks(enum LinkTask task){
 int repair=task==RepairList;
 Folder dir;
 if(repair&&chooseFolder(&dir,"Match unavailable clips by filename")){
  msg("Folder unchanged. No links replaced.");return;
 }
 long ids[Max]={0};
 for(int i=0;i<count;i++){
  FSSpec f;
  show[i].unavailable=resolveCue(i,&f)||cueStreamCheck(&f);
  if(!repair)continue;
  char *name=leaf(i);size_t n=strlen(name);
  if(!n||n>31)continue;
  Str255 part;CInfoPBRec pb;LabPString(part,name);
  if(catalog(dir.vol,dir.id,part,0,&pb)||is_directory(&pb))continue;
  /* GetCatInfo returns the file number in place of the parent ID. */
  ids[i]=pb.hFileInfo.ioDirID;
  temp[i].path[0]=0;
  if(show[i].unavailable&&!FSMakeFSSpec(dir.vol,dir.id,part,&f)&&!cueStreamCheck(&f))
   if(!pathFor(&f,temp[i].path))temp[i].path[0]=0;
 }
 int fixed=repair?repairCues(show,count,temp,ids):0,missing=unavailable();
 if(fixed)dirty=1;
 LabPaletteRefresh(&monitor);
 if(missing){
  int i=0;while(!show[i].unavailable)i++;
  /* The rehearsal opens ready for cue one. Explicit document checks
     still navigate to the first broken link for repair. */
  if(task!=StartupScan)selectCue(i);
  if(task==StartupScan)snprintf(status,sizeof status,"Cue %02d offline. Command-K selects the first missing cue.",i+1);
  else if(repair)snprintf(status,sizeof status,"Relinked %d. Still unavailable: %d. Command-L for one clip.",fixed,missing);
  else snprintf(status,sizeof status,"%d unavailable. Command-R for folder or Command-L for one clip.",missing);
  LabRefresh();
 }else if(fixed)msg("Links repaired. Check playback and save a copy.");
 else msg("All WAV headers checked. Press Go to start.");
}
static int armedAfterGo(void){
 return !prefs.stay&&sel+1<count?sel+1:sel;
}
static void go(void){
 if(channel)return;
 FSSpec file;
 frames=progress=0;
 OSErr e=resolveCue(sel,&file);
 int streaming=0;
 if(!e)e=cueStreamStart(&file,&channel,samples,&rate,&frames,peaks,&streaming);
 if(!e&&!streaming)e=loadSound(&file);
 show[sel].unavailable=e!=noErr;
 if(e){snprintf(status,sizeof status,"Cue %d unavailable (%d). Relink to a PCM WAV.",sel+1,e);LabPaletteRefresh(&monitor);LabRefresh();return;}
 if(!streaming){
 e=SndNewChannel(&channel,sampledSynth,0xc0,NULL);
 hdr.samplePtr=(Ptr)samples;hdr.numChannels=2;hdr.sampleRate=(Fixed)(rate<<16);
 hdr.baseFrequency=60;hdr.encode=extSH;hdr.numFrames=frames;hdr.sampleSize=16;
 SndCommand cmd={bufferCmd,0,(LONGINT)&hdr};
 if(!e)e=SndDoCommand(channel,&cmd,true);
 }
 if(e){stop();msg("Sound Manager could not play this cue.");return;}
 start=TickCount();playing=sel;
 selectCue(armedAfterGo());
 LabRefresh();
}
static void save(void){
 sheet[0]=0;
 for(int i=0;i<count;i++)sprintf(sheet+strlen(sheet),"%.255s\t%.255s\r",show[i].path,show[i].note);
 FSSpec file;
 inDialog=1;
 OSErr e=LabSaveDocument("Cue list",sheet,'CuSh','CuLs',&file);
 inDialog=0;
 if(e)msg(e==dupFNErr?"Choose a new name. Existing file preserved.":"Save canceled or failed.");
 else{dirty=0;documentName(&file);msg("Saved a copy. Sound files remain linked.");remember(&file);transport();}
}
int LabMayClose(int interactive){
 if(inDialog)return 0;
 if(!dirty)return 1;
 if(!interactive)return 0;
 /* A modal question would starve the cooperative audio refill. */
 if(channel){msg("Stop playback before closing a modified cue list.");return 0;}
 inDialog=1;int choice=LabAskSave(title);inDialog=0;
 if(choice==LabSaveFirst)save();
 return choice==LabDontSave||!dirty;
}
static OSErr openScore(FSSpec *file,int interactive){
 if(dirty&&!interactive){msg("Save a copy before opening another show.");return userCanceledErr;}
 FSSpec f=*file;short ref=0;LONGINT n=0;
 OSErr e=FSpOpenDF(&f,fsRdPerm,&ref);
 if(!e)e=GetEOF(ref,&n);
 if(!e&&(n<1||n>(LONGINT)sizeof(sheet)-1))e=paramErr;
 if(!e)e=readExact(ref,sheet,n);
 e=closeRef(&ref,e);
 if(e||memchr(sheet,0,n)){msg("Open canceled or failed. Current show retained.");return paramErr;}
 sheet[n]=0;int k=0;
 for(char *p=sheet;*p;){
  char *end=p+strcspn(p,"\r\n");
  if(*end){char c=*end;*end++=0;if(c=='\r'&&*end=='\n')end++;}
  if(k>=Max||!cue_parse(p,temp[k].path,temp[k].note)){msg("Invalid cue list. Current show retained.");return paramErr;}
  k++;p=end;
 }
 /* Validate first. Saving uses sheet but leaves the parsed candidate in temp. */
 if(!LabMayClose(interactive))return userCanceledErr;
 dirty=0;documentName(file);
 memcpy(show,temp,k*sizeof(Cue));count=k;selectCue(0);frames=0;checkLinks(CheckList);remember(file);transport();return noErr;
}
/* Launching CueSheet can take long enough for a different WAV to
   acquire the exported name. Do not change the show in that case. */
static int sameClip(FSSpec *file,long expected){
 CInfoPBRec pb;
 return !expected||(!fileInfo(file,&pb)&&!is_directory(&pb)&&
        pb.hFileInfo.ioDirID==expected);
}
static OSErr appendCheckedClip(FSSpec *file,int relink,long expected){
 char path[256];
 if(!relink&&count>=Max){msg("All 24 slots used. Remove a cue or open another show.");return paramErr;}
 if(!sameClip(file,expected))return fnfErr;
 if(!pathFor(file,path)){msg("Check the disk or move the WAV to a shorter path and try again.");return paramErr;}
 if(cueStreamCheck(file)){msg("Check the file and choose a readable PCM WAV.");return paramErr;}
 if(!sameClip(file,expected))return fnfErr;
 if(!relink){sel=count++;show[sel].note[0]=0;}
 strcpy(show[sel].path,path);show[sel].unavailable=0;dirty=1;frames=0;selectCue(sel);
 msg(relink?"Relinked. Note preserved.":"Cue added.");return noErr;
}
static OSErr appendClip(FSSpec *file,int relink){
 return appendCheckedClip(file,relink,0);
}
#include "Drop.h"
#include "Handoff.h"
static pascal OSErr addSelection(const AppleEvent *event,AppleEvent *reply,long ref){
 (void)reply;(void)ref;
 if(inDialog||channel||editing)return errAEEventNotHandled;
 FSSpec file;
 OSErr e=siblingFile(event,&file);
 if(e||!file.name[0]||memchr(file.name+1,0,file.name[0])||
    memchr(file.name+1,':',file.name[0]))return paramErr;
 long expected=0;DescType type;Size length;
 e=AEGetParamPtr((AppleEvent *)event,'cnid',typeWildCard,&type,(Ptr)&expected,sizeof expected,&length);
 /* WaveDeck 5 and 6 sent only the file. */
 if(e==errAEDescNotFound)expected=0;
 else if(e||type!=typeSInt32||length!=sizeof expected||!expected)return paramErr;
 e=appendCheckedClip(&file,0,expected);
 if(!e)msg("WaveDeck cue added. Save a copy of this show to keep it.");
 return e;
}
static void action(int id){
 if(id==OrderScroll){top=LabValue(id);LabRefresh();return;}
 if(id==ArmLive){if(playing>=0)selectCue(playing);return;}
 if(id==Halt){stop();msg("Stopped.");return;}
 if(id==Go){go();return;}
 if(id==Next||id==Prev){
  int i=sel+(id==Next?1:-1);if(i>=0&&i<count)selectCue(i);
  return;
 }
 if(id==EditNote){focus(1);TESetSelect(0,(**text).teLength,text);msg("Editing the armed cue.");return;}
 if(channel){msg("Stop playback first. You can still update notes.");return;}
 if(id==Save){save();return;}
 if(id==CheckLinks||id==RepairLinks){checkLinks(id==RepairLinks?RepairList:CheckList);return;}
 if(id==Stay){
  prefs.stay=LabValue(Stay);
  msg(writePreferences()?(prefs.stay?"Hold on. Go keeps this cue armed.":"Hold off. Go advances when another cue follows."):"Preference changed for this session only.");
  return;
 }
 if(id>=Recent1&&id<=Recent3){
  Str255 name;FSSpec f;LabPString(name,prefs.paths[id-Recent1]);
  if(!name[0]||FSMakeFSSpec(0,0,name,&f))msg("Recent cue list unavailable. Use Open.");
  else openScore(&f,1);
  return;
 }
 if(id==Load){FSSpec f;if(!choose(&f,"Open cue list"))openScore(&f,1);return;}
 if(id==Add||id==Link){
  FSSpec file;
  if(!choose(&file,"Choose a PCM WAV"))appendClip(&file,id==Link);
  return;
 }else if(id==Remove){
  if(count<=1){msg("Keep at least one cue. Relink it to start a new show.");return;}
  memmove(show+sel,show+sel+1,(count-sel-1)*sizeof(Cue));
  if(sel==--count)sel--;

 }else if(id==Up||id==Down){
  int i=sel+(id==Up?-1:1);if(i<0||i>=count)return;
  Cue a=show[i];show[i]=show[sel];show[sel]=a;sel=i;
 }else return;
 dirty=1;frames=0;selectCue(sel);
 msg(id==Remove?"Removed from list. Sound file preserved.":"Running order updated.");
}
static void key(int c){
 if(c==27){action(Halt);focus(0);return;}
 if(!editing){
  if(c==13||c==3||c==' ')action(Go);
  if(c==30)action(Prev);
  if(c==31)action(Next);
  return;
 }
 if(c==13||c==3){focus(0);msg("Note ready.");return;}
 if((c<28&&c!=8)||c==127)return;
 int n=(**text).teLength;
 if(c>=32&&n>=255&&(**text).selStart==(**text).selEnd){msg("Note limit is 255 bytes.");return;}
 style();TEKey(c,text);TESelView(text);
 n=(**text).teLength;char *s=show[sel].note;
 if(n!= (int)strlen(s)||memcmp(s,*(**text).hText,n)){
  memcpy(s,*(**text).hText,n);s[n]=0;dirty=1;
  if(playing<0||playing==sel)LabPaletteRefresh(&monitor);
 }
 Point caret=TEGetPoint((**text).selEnd,text);
 if(caret.v>view.bottom)TEPinScroll(0,view.bottom-caret.v,text);
 LabRefresh();
}
static void click(Point p){
 if(PtInRect(p,&view)){focus(1);style();TEClick(p,false,text);msg("Editing the armed cue.");}
 else if(p.h>=11&&p.h<W-27&&p.v>=RowTop&&p.v<RowTop+Rows*RowHeight){
  int i=top+(p.v-RowTop)/RowHeight;if(i<count)selectCue(i);
 }
}
static unsigned columns(void){return W/2-26<300?W/2-26:300;}
static int waveLeft(void){return W/2+12;}
/* Streamed clips may add peaks ahead of playback. Invalidate those
   buckets as well as both positions of the moving playhead. */
static void waveChange(unsigned from,unsigned to){
 if(!frames||from==to)return;
 unsigned width=columns(),left=from*width/frames,right=to*width/frames;
 if(left)left--;
 if(right>=width)right=width-1;
 LabInvalidate(waveLeft()+left,51,right-left+1,25);
}
static void display(void){
 int mid=W/2,right=waveLeft(),width=mid-34;
 char b[96];
 bevel(10,8,W-20,74,FamilyNight,1);
 boxFill(mid,15,1,60,FamilySky);
 font(10,bold,FamilyHoney);
 sprintf(b,"ARMED  %02d",sel+1);label(22,25,b);
 font(10,0,paper);
 if(show[sel].unavailable)label(110,25,channel?"Offline   Stop to relink":"Offline   Relink or retry Go");
 else if(prefs.stay){sprintf(b,"Hold keeps %02d armed",sel+1);label(110,25,b);}
 else if(sel+1==count)label(110,25,"Last cue stays armed");
 else{sprintf(b,"Go plays %02d, then arms %02d",sel+1,armedAfterGo()+1);label(110,25,b);}
 font(14,bold,paper);clipped(22,46,width,leaf(sel));
 font(10,0,FamilyBlue);clipped(22,67,width,show[sel].path);
 if(!channel){
  font(10,bold,FamilyMint);label(right,25,"STOPPED");
  font(12,bold,paper);
  if(show[sel].unavailable){
   label(right,46,"WAV unavailable");
   font(10,0,paper);label(right,67,"Relink one clip or use Find Missing for a folder.");
  }else{
   int next=armedAfterGo();
   sprintf(b,"After Go    %02d    %s",next+1,next==sel?"Stays armed":show[next].unavailable?"Offline":"");
   label(right,46,b);
   font(12,0,paper);clipped(right,67,width,leaf(next));
  }
  return;
 }
 font(10,bold,FamilyMint);sprintf(b,"LIVE  %02d",playing+1);label(right,25,b);
 sprintf(b,"%u.%02u s   /   %u.%02u s",progress/rate,(progress%rate)*100/rate,frames/rate,(frames%rate)*100/rate);
 font(10,bold,paper);label(W-173,25,b);
 font(14,bold,paper);clipped(right,45,width,leaf(playing));
 unsigned span=columns(),cursor=progress*span/frames;
 for(unsigned x=0;x<span;x++){
  unsigned peak=0;
  for(unsigned k=x*300/span;k<(x+1)*300/span;k++)
   if(peaks[k]>peak)peak=peaks[k];
  int h=peak*12/32768;
  boxFill(right+x,63-h,1,1+2*h,x<cursor?FamilyMint:FamilySky);
 }
 if(cursor<span)boxFill(right+cursor,51,1,25,paper);
}
static void runningOrder(void){
 char b[64];
 int missing=unavailable();
 bevel(10,119,W-20,161,paper,1);
 bevel(11,120,W-22,19,platinum,0);
 font(10,bold,ink);
 sprintf(b,"Order   %02d / %02d",sel+1,count);label(19,134,b);
 label(134,134,"WAV file");label(323,134,"Stage note");
 sprintf(b,"%d offline",missing);label(W-94,134,missing?b:"Link");
 for(int j=0;j<Rows&&top+j<count;j++){
  int i=top+j,y=RowTop+j*RowHeight,active=i==sel;
  unsigned long fg=active&&front?labSelection(1):ink;
  boxFill(11,y,W-38,RowHeight,active?(front?labSelection(0):platinum):(j%2?FamilyMist:paper));
  font(12,bold,fg);sprintf(b,"%02d",i+1);label(19,y+14,b);
  font(10,bold,fg);
  if(i==playing)label(45,y+14,"Live");
  if(active)label(78,y+14,"Armed");
  font(12,active?bold:0,fg);clipped(134,y+14,179,leaf(i));
  font(10,0,fg);clipped(323,y+14,W-427,show[i].note);
  if(show[i].unavailable){
   font(10,bold,active?fg:FamilyRust);label(W-94,y+14,"Offline");
  }
 }
}
static void draw(void){
 char b[96];unsigned long fg=LabText();
 boxFill(0,0,W,H,LabSurface());
 display();runningOrder();
 sprintf(b,"Stage note for %02d    %s",sel+1,leaf(sel));
 font(10,bold,fg);clipped(12,328,W-318,b);
 font(10,0,fg);
 label(W-295,328,editing?(channel?"Return ends editing. Escape stops playback.":"Return ends editing."):
       channel?"Command-E edits. Escape stops playback.":"Command-E edits. Return plays the armed cue.");
 LabFieldFrame(12,337,W-24,48,editing);style();TEUpdate(&view,text);
 font(10,bold,fg);label(12,405,dirty?"Modified":"CueSheet");
 font(10,0,fg);
 if(status[0])clipped(85,405,W-97,status);
 else if(channel){
  label(85,405,"Live file");clipped(136,405,W-148,show[playing].path);
 }else label(85,405,"Select a row to arm a cue. Go plays it once.");
 /* Restore the window brush for the Control Manager checkbox. */
 unsigned long bg=LabSurface();
 RGBColor surface={(bg>>16)*257,((bg>>8)&255)*257,(bg&255)*257};
 RGBBackColor(&surface);
}
static unsigned idle(void){
 if(front&&editing){style();TEIdle(text);}
 if(!channel)return 10;
 unsigned before=cueStream.loaded;
 if(cueStreamPump(channel)){stop();msg("Audio stream interrupted.");return 10;}
 if(cueStream.loaded>before)waveChange(before,cueStream.loaded);
 SCStatus st;unsigned ticks=TickCount()-start;
 if(cueStreamQueued()&&ticks>frames*60/rate+60&&((!SndChannelStatus(channel,sizeof(st),&st)&&!st.scChannelBusy)||ticks>frames*60/rate+120)){
  stop();msg("Playback finished.");
 }else{
  unsigned n=ticks*rate/60;if(n>frames)n=frames;
  if(secondsLeft(frames,n,rate)!=secondsLeft(frames,progress,rate))LabPaletteRefresh(&monitor);
  if(n!=progress){waveChange(progress,n);progress=n;LabInvalidate(W-174,11,160,19);}
 }
 return 4;
}
static pascal OSErr automate(const AppleEvent *a,AppleEvent *reply,long id){
 (void)a;
 if(inDialog)return errAEEventNotHandled;
 if(id==Next&&sel+1<count)action(Next);
 if(id==Halt)action(Halt);
 char line[272];snprintf(line,sizeof line,"%d\t%s",sel+1,leaf(sel));
 return AEPutParamPtr(reply,keyDirectObject,typeChar,(Ptr)line,strlen(line));
}
int main(void){
 static const LabItem menu[]={{"Open...",'O',Load},{"Save a Copy...",'S',Save},{"Add WAV...",'N',Add},{"Relink...",'L',Link},{"Check WAV Links",'K',CheckLinks},{"Find Missing WAVs...",'R',RepairLinks},{"Remove Cue",'D',Remove},{"Move Up",'U',Up},{"Move Down",'J',Down},{"Edit Note",'E',EditNote},{"Arm Live Cue",'Y',ArmLive},{"Next Cue",'T',Next},{"Previous Cue",'B',Prev},{"Go",'G',Go},{"Stop",'.',Halt},{"Hold Cue",'H',Stay},{"Open Recent 1",'1',Recent1},{"Open Recent 2",'2',Recent2},{"Open Recent 3",'3',Recent3},{"Quit",'Q',LabQuit},{NULL,0,0}};
 if(!LabBeginSized("CueSheet",&W,&H,624,414,menu))return 1;
 style();SetRect(&view,17,340,W-17,382);text=TENew(&view,&view);if(!text)return 1;
 TEAutoView(true,text);
 if(!LabButton(Go,"Go",10,89,75)||!LabButton(Halt,"Stop",91,89,75)||
    !LabCheck(Stay,"Hold cue",175,91,84)||
    !LabButton(Prev,"Previous",260,89,87)||!LabButton(Next,"Next",353,89,62)||
    !LabButton(Load,"Open...",W-196,89,77)||!LabButton(Save,"Save Copy...",W-113,89,103)||
    !LabScroll(OrderScroll,W-27,RowTop,Rows*RowHeight,Rows)||
    !LabButton(Up,"Move Up",10,287,88)||!LabButton(Down,"Move Down",104,287,100)||
    !LabButton(Remove,"Remove",210,287,80)||!LabButton(Add,"Add WAV...",W-317,287,96)||
    !LabButton(Link,"Relink...",W-215,287,78)||!LabButton(RepairLinks,"Find Missing...",W-131,287,121))return 1;
 readPreferences();labelRecent();
 LabSet(Stay,prefs.stay);enableCueDrops();
 appFolder(&base);
 const char *initial[]={"::Cues:Bell.wav\tHouse lights to half. Stand by for the opening scene.","::Cues:Crossfade.wav\tBlue wash on the backdrop. Bring up stage left.","::Cues:Curtain.wav\tCurtain call. Fade to black after the final chord."};
 for(int i=0;i<3;i++)cue_parse(initial[i],show[i].path,show[i].note);
 documentName(NULL);selectCue(0);checkLinks(StartupScan);
 AEEventHandlerUPP ae=NewAEEventHandlerUPP(automate);
 if(ae){
  AEInstallEventHandler('CuSh','read',ae,0,false);
  AEInstallEventHandler('CuSh','next',ae,Next,false);
  AEInstallEventHandler('CuSh','stop',ae,Halt,false);
 }
 AEEventHandlerUPP clip=NewAEEventHandlerUPP(addSelection);
 if(clip&&AEInstallEventHandler('CuSh','clip',clip,0,false)){
  DisposeAEEventHandlerUPP(clip);clip=NULL;
 }
 openMonitor();
 LabRun((LabActions){draw,action,click,key,idle});
 if(clip&&!AERemoveEventHandler('CuSh','clip',clip,false))DisposeAEEventHandlerUPP(clip);
 return 0;
}

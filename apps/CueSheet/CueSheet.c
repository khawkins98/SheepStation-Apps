#include "ToolboxPPC.h"
#include "LabKit.h"
#include "Forks.h"
#include "Family.h"
#include "CueParse.h"
#include "CueLinks.h"
#include "CuePCM.h"
#include "CueStream.h"
#include <stdio.h>
enum {Load=1, Save, Add, Link, Remove, Up, Down, Go, Halt, Next, Prev, EditNote, Stay, Recent1, Recent2, Recent3, CheckLinks, RepairLinks, Rows=7};
static Cue show[Max],temp[Max];
static char sheet[Max*514+1],status[150]="Select a cue and press Return. Go arms the following cue.";
static TEHandle text;
static short W=720,H=422;
static Rect view;
static int count=3,sel,top,editing,front,dirty,playing=-1,inDialog;
static char title[256]="Untitled";
static Folder base;
static ExtSoundHeader hdr;
static SndChannelPtr channel;
static short samples[524288*2];
static unsigned rate,frames,start,progress,peaks[300];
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
 focus(0);sel=i;
 if(i<top)top=i;
 if(i>=top+Rows)top=i-Rows+1;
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
 LabEnable(Go,!channel);
 LabEnable(Halt,channel!=NULL);
 for(int i=Load;i<=Down;i++)LabEnable(i,!channel);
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
static void checkLinks(int repair){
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
 if(missing){
  int i=0;while(!show[i].unavailable)i++;
  selectCue(i);
  if(repair)snprintf(status,sizeof status,"Relinked %d. Still unavailable: %d. Command-L for one clip.",fixed,missing);
  else snprintf(status,sizeof status,"%d unavailable. Command-R for folder or Command-L for one clip.",missing);
  LabRefresh();
 }else if(fixed)msg("Links repaired. Check playback and save a copy.");
 else msg("All WAV headers checked. Press Go to start.");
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
 if(e){snprintf(status,sizeof status,"Cue %d unavailable (%d). Relink to a PCM WAV.",sel+1,e);LabRefresh();return;}
 if(!streaming){
 e=SndNewChannel(&channel,sampledSynth,0xc0,NULL);
 hdr.samplePtr=(Ptr)samples;hdr.numChannels=2;hdr.sampleRate=(Fixed)(rate<<16);
 hdr.baseFrequency=60;hdr.encode=extSH;hdr.numFrames=frames;hdr.sampleSize=16;
 SndCommand cmd={bufferCmd,0,(LONGINT)&hdr};
 if(!e)e=SndDoCommand(channel,&cmd,true);
 }
 if(e){stop();msg("Sound Manager could not play this cue.");return;}
 start=TickCount();playing=sel;transport();
 selectCue(!prefs.stay&&sel+1<count?sel+1:sel);
 msg("Playing. Edit the armed cue or press Escape to stop.");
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
 memcpy(show,temp,k*sizeof(Cue));count=k;selectCue(0);frames=0;checkLinks(0);remember(file);transport();return noErr;
}
static OSErr appendClip(FSSpec *file,int relink){
 char path[256];
 if(!relink&&count>=Max){msg("Show full. Up to 24 cues.");return paramErr;}
 if(!pathFor(file,path)||cueStreamCheck(file)){msg("Choose a supported PCM WAV.");return paramErr;}
 if(!relink){sel=count++;show[sel].note[0]=0;}
 strcpy(show[sel].path,path);show[sel].unavailable=0;dirty=1;frames=0;selectCue(sel);
 msg(relink?"Relinked. Note preserved.":"Cue added.");return noErr;
}
#include "Drop.h"
static void action(int id){
 if(id==Halt){stop();msg("Stopped.");return;}
 if(id==Go){go();return;}
 if(id==Next||id==Prev){
  int i=sel+(id==Next?1:-1);if(i>=0&&i<count)selectCue(i);
  return;
 }
 if(id==EditNote){focus(1);TESetSelect(0,(**text).teLength,text);msg("Type a note. Return ends editing.");return;}
 if(channel){msg("Stop playback first. You can still update notes.");return;}
 if(id==Save){save();return;}
 if(id==CheckLinks||id==RepairLinks){checkLinks(id==RepairLinks);return;}
 if(id==Stay){
  prefs.stay=LabValue(Stay);
  msg(writePreferences()?(prefs.stay?"Go keeps this cue armed.":"Go arms the following cue."):"Preference changed for this session only.");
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
  msg("Removed from list. Sound file preserved.");
 }else if(id==Up||id==Down){
  int i=sel+(id==Up?-1:1);if(i<0||i>=count)return;
  Cue a=show[i];show[i]=show[sel];show[sel]=a;sel=i;msg("Running order updated.");
 }else return;
 dirty=1;frames=0;selectCue(sel);
}
static void key(int c){
 if(c==27){action(Halt);focus(0);return;}
 if(!editing){
  if(c==13||c==3||c==' ')go();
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
 }
 Point caret=TEGetPoint((**text).selEnd,text);
 if(caret.v>view.bottom)TEPinScroll(0,view.bottom-caret.v,text);
 LabRefresh();
}
static void click(Point p){
 if(PtInRect(p,&view)){focus(1);style();TEClick(p,false,text);msg("Return ends editing.");}
 else if(p.h>=16&&p.h<323&&p.v>=92&&p.v<330){
  int i=top+(p.v-92)/34;if(i<count)selectCue(i);
 }
}
static unsigned columns(void){return W<685?W-385:300;}
static int waveLeft(void){return 339+(W-354-columns())/2;}
/* Keep the existing trace visible between ticks. Streamed clips may add
   peaks ahead of playback, so also repaint newly decoded buckets. */
static void waveChange(unsigned from,unsigned to){
 if(!frames||from==to)return;
 unsigned width=columns(),left=from*width/frames,right=to*width/frames;
 if(left)left--;
 if(right>=width)right=width-1;
 LabInvalidate(waveLeft()+left,122,right-left+1,57);
}
static void draw(void){
 char b[96];unsigned long fg=LabText();
 boxFill(0,0,W,H,LabSurface());familyBar(W,146,"CueSheet",dirty?"Modified":"Rehearsal");
 bevel(15,62,309,270,paper,1);bevel(16,63,307,28,platinum,0);
 font(10,bold,ink);label(29,82,"RUNNING ORDER");sprintf(b,"%02d / %02d",sel+1,count);label(257,82,b);
 int missing=unavailable();
 if(missing){font(10,bold,ink);sprintf(b,"%d offline",missing);label(161,82,b);}
 for(int j=0;j<Rows&&top+j<count;j++){
  int i=top+j,y=92+j*34,active=i==sel;
  boxFill(17,y,305,34,active?FamilySky:(j%2?FamilyMist:paper));
  if(i==playing)boxFill(17,y,6,34,FamilyMint);
  font(12,bold,active?paper:ink);sprintf(b,"%02d",i+1);label(29,y+21,b);clipped(62,y+21,show[i].unavailable?183:245,leaf(i));
  if(show[i].unavailable){font(10,bold,active?FamilyHoney:FamilyRust);label(255,y+21,"Offline");}
 }
 bevel(339,62,W-354,158,FamilyNight,1);
 int ix=channel?playing:sel;
 font(10,bold,FamilyMint);sprintf(b,"%s    %02d",channel?"LIVE":"ARMED",ix+1);label(356,86,b);
 font(16,bold,paper);clipped(356,111,W-385,leaf(ix));
 if(frames&&channel){
  /* Fold all 300 peak buckets into the available columns. */
  unsigned width=columns();
  int startX=waveLeft();
  for(unsigned x=0;x<width;x++){
   unsigned peak=0;
   for(unsigned k=x*300/width;k<(x+1)*300/width;k++)
    if(peaks[k]>peak)peak=peaks[k];
   int h=peak*28/32768;
   boxFill(startX+x,150-h,1,1+2*h,x*frames<progress*width?FamilyMint:FamilySky);
  }
  sprintf(b,"%u.%02u s   /   %u.%02u s",progress/rate,(progress%rate)*100/rate,frames/rate,(frames%rate)*100/rate);
  font(10,bold,paper);label(W-157,86,b);
 }else if(show[sel].unavailable){
  font(10,bold,FamilyHoney);label(356,141,"CHECK WAV LINK");
  font(10,0,paper);label(356,159,"Command-R    Find folder...");
  label(356,174,"Command-L    Relink this cue...");
 }else{
  font(10,bold,0x9dbbd1);label(356,145,"FOLLOWING");font(12,0,paper);
  if(sel+1<count)clipped(356,164,W-385,leaf(sel+1));else label(356,164,"End of show");
 }
 font(10,0,0xbad1e6);clipped(356,201,W-385,show[ix].path);
 font(10,bold,fg);sprintf(b,"CUE %02d    /    STAGE NOTES",sel+1);label(341,246,b);
 font(10,0,fg);label(W-106,246,"Command-E");
 LabFieldFrame(341,257,W-358,73,editing);style();TEUpdate(&view,text);
 familyFooter(W,H,status,channel?FamilySage:dirty?FamilyHoney:FamilySky);
 /* TextEdit requires white paper. Restore the window brush before
    the Control Manager draws the checkbox beside the footer. */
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
  stop();msg("Finished. Return plays the armed cue.");
 }else{
  unsigned n=ticks*rate/60;if(n>frames)n=frames;
  if(n!=progress){waveChange(progress,n);progress=n;LabInvalidate(W-158,70,139,21);}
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
 static const LabItem menu[]={{"Open...",'O',Load},{"Save a Copy...",'S',Save},{"Add WAV...",'N',Add},{"Relink...",'L',Link},{"Check WAV Links",'K',CheckLinks},{"Find Missing WAVs...",'R',RepairLinks},{"Remove Cue",'D',Remove},{"Move Up",'U',Up},{"Move Down",'J',Down},{"Edit Note",'E',EditNote},{"Next Cue",'T',Next},{"Previous Cue",'B',Prev},{"Go",'G',Go},{"Stop",'.',Halt},{"Hold Cue",'H',Stay},{"Open Recent 1",'1',Recent1},{"Open Recent 2",'2',Recent2},{"Open Recent 3",'3',Recent3},{"Quit",'Q',LabQuit},{NULL,0,0}};
 if(!LabBeginSized("CueSheet",&W,&H,624,414,menu))return 1;
 style();SetRect(&view,347,261,W-22,326);text=TENew(&view,&view);if(!text)return 1;
 TEAutoView(true,text);
 int step=(W-164)/5,half=(W-362)/2;
 if(!LabButton(Load,"Open...",146,12,step-6)||!LabButton(Save,"Save Copy...",146+step,12,step+6)||
    !LabButton(Add,"Add WAV...",158+2*step,12,step-3)||!LabButton(Link,"Relink...",161+3*step,12,step-12)||
    !LabButton(Remove,"Remove",155+4*step,12,step-9)||!LabButton(Up,"Move Up",15,344,94)||
    !LabButton(Down,"Move Down",116,344,112)||!LabButton(Next,"Next",235,344,88)||
    !LabButton(Go,"Go",339,344,half)||!LabButton(Halt,"Stop",347+half,344,half))return 1;
 readPreferences();labelRecent();
 if(!LabCheck(Stay,"Hold cue",W-149,H-26,134))return 1;
 LabSet(Stay,prefs.stay);enableCueDrops();
 appFolder(&base);
 const char *initial[]={"::Cues:Bell.wav\tHouse lights to half. Stand by for the opening scene.","::Cues:Crossfade.wav\tBlue wash on the backdrop. Bring up stage left.","::Cues:Curtain.wav\tCurtain call. Fade to black after the final chord."};
 for(int i=0;i<3;i++)cue_parse(initial[i],show[i].path,show[i].note);
 documentName(NULL);selectCue(0);transport();
 AEEventHandlerUPP ae=NewAEEventHandlerUPP(automate);
 if(ae){
  AEInstallEventHandler('CuSh','read',ae,0,false);
  AEInstallEventHandler('CuSh','next',ae,Next,false);
  AEInstallEventHandler('CuSh','stop',ae,Halt,false);
 }
 LabRun((LabActions){draw,action,click,key,idle});
 return 0;
}

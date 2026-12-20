#pragma once

enum { MonitorWidth=258, MonitorHeight=200 };
static LabPalette monitor;

/* Project the existing transport clock. Do not query Sound Manager or
   read a linked file while handling an expose event. Round up so zero
   never appears while a fraction of a second remains. */
static unsigned secondsLeft(unsigned total,unsigned position,unsigned hz){
 if(!hz||position>=total)return 0;
 return 1+(total-position-1)/hz;
}

static void stageText(const char *note){
 if(!*note){label(13,127,"No stage note.");return;}
 for(int line=0;line<4&&*note;line++){
  int n=strlen(note);
  if(line==3){clipped(13,127+line*18,232,(char *)note);return;}
  while(n>1&&TextWidth((Ptr)note,0,n)>232)n--;
  if(note[n]){
   int split=n;
   while(split&&note[split-1]!=' ')split--;
   if(split)n=split;
  }
  MoveTo(13,127+line*18);DrawText((Ptr)note,0,n);
  note+=n;
  while(*note==' ')note++;
 }
}

static void paintMonitor(void){
 char b[64];
 int live=playing>=0,i=live?playing:sel;
 unsigned long fg=LabText();
 boxFill(0,0,MonitorWidth,MonitorHeight,LabSurface());
 bevel(5,5,248,81,FamilyNight,1);
 font(10,bold,live?FamilyMint:FamilyHoney);
 snprintf(b,sizeof b,"%s  %02d",live?"LIVE":"ARMED",i+1);label(13,23,b);
 font(12,bold,paper);clipped(13,43,229,leaf(i));
 if(live){
  unsigned left=secondsLeft(frames,progress,rate);
  snprintf(b,sizeof b,"%u:%02u",left/60,left%60);
  font(24,bold,FamilyMint);label(12,73,b);
  font(10,0,paper);label(109,70,"estimated remaining");
 }else{
  font(14,bold,show[i].unavailable?FamilyHoney:FamilyBlue);
  label(13,70,show[i].unavailable?"WAV offline":"Standing by");
 }
 font(10,bold,fg);label(13,104,live?"Live stage note":"Armed stage note");
 font(12,0,fg);stageText(show[i].note);
}

static void openMonitor(void){
 Rect screen=qd.screenBits.bounds;
 int fits=screen.right>=W+MonitorWidth+32;
 int x=fits?(screen.right-W-MonitorWidth-16)/2:8;
 int y=(screen.bottom-H+36)/2;
 MoveWindow(LabWindow(),x,y,false);
 /* On a compact desktop overlap the right end of the list. Keep Go,
    Stop and the note editor clear of the floating window. */
 LabPaletteOpen(&monitor,"Stage Monitor",'M',"CueSheet Monitor Prefs",'CuSh',
                fits?x+W+16:screen.right-MonitorWidth-9,fits?y:y+132,
                MonitorWidth,MonitorHeight,fits,paintMonitor);
}

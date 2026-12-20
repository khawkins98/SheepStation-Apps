#include "Selection.h"
#pragma once
enum { SideWidth=216, ListHeight=206, MeterHeight=98 };
static void drawList(void){
 char b[96];
 boxFill(0,0,SideWidth,ListHeight,paper);
 bevel(0,0,SideWidth,22,0xd5d9de,0);
 font(10,bold,ink);label(9,15,"Track");label(173,15,"Time");
 for(int i=0;i<TrackLimit;i++){
  int y=22+i*20;
  boxFill(0,y,SideWidth,20,i==current?labSelection(0):i==selectedTrack?FamilyHoney:i%2?FamilyMist:paper);
  if(i>=total)continue;
  unsigned long fg=i==current?labSelection(1):ink;
  font(10,0,fg);number(19,y+14,i+1);
  if(i){
   unsigned char *name=tracks[i].file.name;
   memcpy(b,name+1,name[0]);b[name[0]]=0;
  }else strcpy(b,"Counterpoint");
  font(10,i==current?bold:0,fg);clipped(27,y+14,137,b);
  unsigned cs=tracks[i].frames*100/tracks[i].rate;
  if(i==selectedTrack&&i!=current)strcpy(b,"Failed");
  else sprintf(b,"%u.%02u",cs/100,cs%100);
  font(10,0,fg);label(207-TextWidth(b,0,strlen(b)),y+14,b);
 }
 familyRule(0,182,SideWidth);
 font(10,0,ink);label(9,198,selectedTrack!=current?"Command-D removes the failed row.":total==1?"Add a WAV to play another track.":"Click a title or use the arrow keys.");
}
static void drawLevels(void){
 char b[32];
 boxFill(0,0,SideWidth,MeterHeight,FamilyNight);
 font(10,bold,FamilyMist);
 label(9,16,state==Playing?"Playback peaks":state==Paused?"Paused peaks":"Selection peaks");
 for(unsigned c=0;c<channels;c++){
  unsigned value=state==Idle?peak[c]:live[c];
  int y=channels==1?37:25+c*24;
  font(10,bold,FamilyMist);label(9,y+12,channels==1?"M":c?"R":"L");
  for(int i=0;i<24;i++){
   unsigned long fg=i<17?FamilyMint:i<22?FamilyHoney:0xe98e6a;
   boxFill(24+i*6,y,5,14,value*24>i*32768u?fg:0x435969);
  }
  sprintf(b,"%u%%",(value*100+16384)/32768);
  color(FamilyMist);label(209-TextWidth(b,0,strlen(b)),y+12,b);
 }
 font(10,0,FamilyMist);label(9,86,"Source PCM    /    100% is full scale");
}
static void prepareViews(void){
 Rect screen=qd.screenBits.bounds;
 int x=(screen.right-width-SideWidth-16)/2;
 int y=(screen.bottom-ListHeight-MeterHeight-24+36)/2;
 MoveWindow(LabWindow(),x,y,false);
 int side=x+width+16;
 playlist.click=pickTrack;
 LabPaletteOpen(&playlist,"Playlist",'J',"WaveDeck Playlist Prefs",'WvDk',
                side,y,SideWidth,ListHeight,1,drawList);
 LabPaletteOpen(&levels,"Stereo Levels",'M',"WaveDeck Levels Prefs",'WvDk',
                side,y+ListHeight+24,SideWidth,MeterHeight,0,drawLevels);
}
static void draw(void){
 char b[96];
 unsigned long fg=LabText();
 boxFill(0,0,width,height,LabSurface());
 Rect mark;SetRect(&mark,9,5,41,37);PlotIconID(&mark,0,0,128);
 font(12,bold,fg);clipped(47,17,238,title);
 sprintf(b,"%d of %d    /    %u Hz    /    %u bit    /    %s",current+1,total,rate,bits,channels==1?"Mono":"Stereo");
 font(10,0,fg);clipped(47,33,240,b);
 bevel(10,42,370,108,FamilyNight,1);
 counter();
 for(int i=0;i<3;i++){
  int x=131+i*82;
  boxFill(x-10,49,1,26,FamilyGrid);
  font(10,0,FamilyBlue);label(x,59,i==0?"In":i==1?"Out":"Length");
  clockText(b,i==0?first:i==1?last:last-first);
  font(10,bold,FamilyMist);label(x,73,b);
 }
 int in=column(first),out=column(last);
 if(out<columns&&boundary(out)!=last)out++;
 boxFill(leftEdge+in,80,out-in,64,0x354e60);
 for(int i=0;i<=8;i++)boxFill(leftEdge+40*i,80,1,64,0x486076);
 for(unsigned c=0;c<channels;c++){
  /* Mono samples are duplicated for playback. Draw the source once
     and use the full height so low peaks survive pixel rounding. */
  int y=channels==1?112:96+c*32;
  int radius=channels==1?30:14;
  unsigned long rgb=c?FamilyHoney:FamilyMint;
  font(10,bold,rgb);label(20,y+4,channels==1?"M":c?"R":"L");
  boxFill(leftEdge,y,columns,1,0x627784);
  for(int x=0;x<columns;x++){
   Span s=wave[c][x];
   if(!s.high&&!s.low)continue;
   int t=y-s.high*radius/32768,bottom=y-s.low*radius/32768;
   boxFill(leftEdge+x,t,1,bottom-t+1,x>=in&&x<out?rgb:0x78838c);
  }
 }
 boxFill(leftEdge+in,80,1,64,FamilyHoney);boxFill(leftEdge+out,80,1,64,FamilyHoney);
 int head=leftEdge+column(progress);
 boxFill(head,80,1,64,paper);
 for(int i=0;i<4;i++)boxFill(head-3+i,79+i,7-2*i,1,paper);
 font(10,0,fg);label(170,199,"Click to cue or drag to select.");
 familyRule(0,211,width);
 bevel(12,221,10,10,state==Playing?FamilySage:state==Paused?FamilyHoney:FamilyBlue,1);
 font(10,0,fg);clipped(29,230,width-39,status);
}

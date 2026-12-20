#pragma once
#include "PaletteButtons.h"
enum { ViewWidth=254, GuideHeight=219, RecentHeight=180, RecentRows=6 };
static int section;
static void paintCommands(void){
 boxFill(0,0,ViewWidth,GuideHeight,LabSurface());
 for(int i=0;i<SectionCount;i++){
  int x=5+61*i;
  bevel(x,5,61,23,i==section?FamilySky:platinum,i==section);
  font(10,bold,i==section?paper:ink);label(x+9,20,sections[i]);
 }
 for(int j=0;j<5&&examples[section][j].cmd;j++){
  const ExampleRow *row=&examples[section][j];
  int y=33+j*32;
  boxFill(5,y,244,32,j%2?FamilyMist:paper);
  font(10,0,ink);TextFont(4);TextSize(12);label(12,y+13,row->cmd);
  font(10,0,muted);clipped(12,y+27,229,(char*)row->detail);
 }
 font(10,0,LabText());label(8,210,"Click to edit. Return runs the command.");
}
static void clickCommand(Point p){
 if(p.h<5||p.h>=249)return;
 if(p.v>=5&&p.v<28){
  section=(p.h-5)/61;LabPaletteRefresh(&commands);return;
 }
 if(p.v<33||p.v>=193)return;
 const char *cmd=examples[section][(p.v-33)/32].cmd;
 if(cmd)stageLine(cmd);
}
static int recentIndex(int row){
 return hcount-1-historyPage*RecentRows-row;
}
static ControlHandle older,newer;
static void syncHistory(void){
 if(!recent.window)return;
 SetPort(recent.window);
 if(older)HiliteControl(older,recentIndex(RecentRows)>=0?0:255);
 if(newer)HiliteControl(newer,historyPage?0:255);
 SetPort(LabWindow());
 LabPaletteRefresh(&recent);
}
static void paintHistory(void){
 boxFill(0,0,ViewWidth,RecentHeight,LabSurface());
 font(10,bold,LabText());label(8,16,"This session");
 char summary[32];
 sprintf(summary,"%d of %d retained",hcount,History);label(134,16,summary);
 for(int j=0;j<RecentRows;j++){
  int i=recentIndex(j),y=23+j*20;
  boxFill(5,y,244,20,j%2?FamilyMist:paper);
  if(i<0)continue;
  font(10,bold,FamilySky);number(27,y+14,i+1);
  font(10,0,ink);TextFont(4);TextSize(12);clipped(35,y+14,207,history[i]);
 }
 if(!hcount){font(10,0,muted);label(12,38,"Run a command to add it here.");}
 if(older)Draw1Control(older);
 if(newer)Draw1Control(newer);
}
static void clickRecent(Point p){
 if(p.h<5||p.h>=249)return;
 if(p.v>=23&&p.v<143){
  int i=recentIndex((p.v-23)/20);
  if(i>=0)stageLine(history[i]);
  return;
 }
 if(recentIndex(RecentRows)>=0&&LabPaletteHit(recent.window,older,p))historyPage++;
 else if(historyPage&&LabPaletteHit(recent.window,newer,p))historyPage--;
 else return;
 syncHistory();
}
static void prepareViews(void){
 Rect screen=qd.screenBits.bounds;
 int fits=screen.right>=W+ViewWidth+32;
 int x=fits?(screen.right-W-ViewWidth-16)/2:8;
 int y=(screen.bottom-H+36)/2;
 int left=fits?x+W+16:screen.right-ViewWidth-9;
 MoveWindow(LabWindow(),x,y,false);
 commands.click=clickCommand;recent.click=clickRecent;
 if(!LabPaletteOpen(&commands,"Commands",'/',"SheepShell Commands Prefs",'ShL1',
     left,fits?y:y+91,ViewWidth,GuideHeight,1,paintCommands))LabEnable(OpenCommands,0);
 if(!LabPaletteOpen(&recent,"History",'H',"SheepShell History Prefs",'ShL1',
     fits?left:left-ViewWidth-14,fits?y+GuideHeight+24:y+91,
     ViewWidth,RecentHeight,0,paintHistory))LabEnable(OpenHistory,0);
 else{
  SetPort(recent.window);
  older=LabPaletteButton(recent.window,6,149,119,"Older");
  newer=LabPaletteButton(recent.window,129,149,119,"Newer");
  SetPort(LabWindow());syncHistory();
 }
}

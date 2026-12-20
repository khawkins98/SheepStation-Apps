#pragma once
#include "History.h"
#include "Family.h"

static LabPalette memoryView,activityView;
static History history;
static MonitorID selected;
static int tracked,missing;
enum { ViewWidth=224, MemoryHeight=155, ActivityHeight=128 };

static MonitorID identity(const Row *r){
 return (MonitorID){r->psn.highLongOfPSN,r->psn.lowLongOfPSN};
}
static int selectedIndex(void){
 if(tracked)for(int i=0;i<count;i++)if(sameID(identity(rows+i),selected))return i;
 return -1;
}
static void refreshViews(void){
 LabPaletteRefresh(&memoryView);LabPaletteRefresh(&activityView);
}
static void followSample(void){
 int i=selectedIndex();
 if(i<0){
  if(tracked){
   missing=1;
   if(!error&&!skipped&&!capped)tracked=0;
  }
  history.valid=0;
 }else{
  missing=0;observe(&history,selected,rows[i].active,stamp);
 }
 refreshViews();
}
static void revealSelection(int i){
 if(i<0)return;
 if(i<top)top=i;
 else if(i>=top+Page)top=i-Page+1;
 LabRange(Scroll,top,count>Page?count-Page:0);
}
static void chooseRow(int i){
 if(i<0||i>=count)return;
 selected=identity(rows+i);tracked=1;
 revealSelection(i);followSample();LabRefresh();
}
static void clickRow(Point p){
 if(p.h>=15&&p.h<W-39&&p.v>=96&&p.v<96+Page*23)
  chooseRow(top+(p.v-96)/23);
}

static Row *heading(int height){
 int i=selectedIndex();
 boxFill(0,0,ViewWidth,height,paper);
 boxFill(0,0,ViewWidth,24,FamilyNight);
 font(10,bold,paper);clipped(9,16,ViewWidth-18,i>=0?rows[i].name:"No selection");
 if(i>=0)return rows+i;
 font(10,0,ink);
 label(9,48,missing?(tracked?"Missing from partial sample.":"Process no longer listed."):"Choose an application.");
 label(9,67,"Click a row or use the arrow keys.");
 return NULL;
}
static void paintMemory(void){
 Row *r=heading(MemoryHeight);if(!r)return;
 char b[80];
 unsigned long largest=largestPartition(rows,count);
 font(10,bold,ink);label(9,43,"Partition bytes");number(214,43,r->size);
 boxFill(9,51,206,10,FamilyMist);
 if(largest&&r->size)boxFill(9,51,1+(int)(205.0*r->size/largest),10,FamilySky);
 font(10,0,ink);label(9,77,"Largest listed");number(214,77,largest);
 familyRule(8,86,208);
 font(10,bold,ink);label(9,104,"Reported free");number(214,104,r->free);
 font(10,0,r->free>r->size?FamilyRust:ink);
 label(9,121,r->free>r->size?"Free exceeds the partition.":"Separate Process Manager values.");
 sprintf(b,"%s    /    Sample %lu",paused?"Paused":"Live",samples);
 font(10,0,FamilySky);clipped(9,144,206,b);
}
static void paintActivity(void){
 if(!heading(ActivityHeight))return;
 char b[96];unsigned long peak=1;
 Reading *points=history.readings,last=points[HistorySlots-1];
 for(int i=0;i<HistorySlots;i++)if(points[i].ticks>peak)peak=points[i].ticks;
 font(10,bold,ink);
 if(last.elapsed)sprintf(b,"%lu active ticks in %lu ticks",(unsigned long)last.ticks,(unsigned long)last.elapsed);
 else strcpy(b,"Waiting for a second reading");
 clipped(9,42,206,b);
 bevel(9,50,206,49,FamilyMist,1);
 for(int j=1;j<=3;j++)boxFill(11,96-11*j,202,1,0xc3cfd5);
 for(int i=0;i<HistorySlots;i++)if(points[i].elapsed){
  int h=1+(int)(41.0*points[i].ticks/peak);
  boxFill(13+i*6,96-h,5,h,points[i].ticks?FamilySage:FamilySky);
 }
 sprintf(b,"%s    /    Scale %lu ticks",paused?"Paused":"Live",peak);
 font(10,0,FamilySky);clipped(9,117,206,b);
}
static void prepareViews(void){
 Rect screen=qd.screenBits.bounds;
 int side=screen.right>=W+ViewWidth+32;
 int x=side?(screen.right-W-ViewWidth-16)/2:8;
 int y=(screen.bottom-H+36)/2;
 int left=side?x+W+16:screen.right-ViewWidth-8;
 int first=side?y:y+90;
 MoveWindow(LabWindow(),x,y,false);
 LabPaletteOpen(&memoryView,"Memory",'J',"SheepMonitor Memory Prefs",'MnL1',
                left,first,ViewWidth,MemoryHeight,1,paintMemory);
 LabPaletteOpen(&activityView,"Activity History",'H',"SheepMonitor Activity Prefs",'MnL1',
                left,first+MemoryHeight+24,ViewWidth,ActivityHeight,0,paintActivity);
}

#pragma once
enum { ViewWidth=248, InspectorHeight=254, MeterHeight=110 };

static void fingerprint(int y,char *s,char *expected){
 TextFont(4);TextFace(0);TextSize(10);
 for(int i=0;i<8;i++){
  int x=10+57*(i%4),base=y+15*(i/4);
  int differs=memcmp(s+8*i,expected+8*i,8)!=0;
  if(differs)boxFill(x,base+2,TextWidth(s+8*i,0,8),1,FamilyRust);
  color(differs?0x882410:ink);MoveTo(x,base);DrawText(s+8*i,0,8);
 }
}

static void paintTransfer(void){
 char b[128];
 boxFill(0,0,ViewWidth,InspectorHeight,paper);
 boxFill(0,0,ViewWidth,24,0x354e6b);
 font(10,bold,paper);clipped(9,16,230,count?items[sel].name:"Transfer information");
 if(!count){
  font(10,0,ink);label(10,48,"Open a list or a Sheep Depot disc.");return;
 }
 TransferRow *r=rows+sel;
 FetchItem *p=items+sel;
 font(10,bold,signals[groupFor(r->outcome)]);label(10,42,resultName(r->outcome,r->local));
 font(10,0,muted);label(115,42,r->local?"Local verification":depot?"Sheep Depot":"URL Access");
 sprintf(b,"%lu of %lu bytes",r->bytes,(unsigned long)p->size);
 font(10,0,ink);clipped(10,60,228,b);
 boxFill(0,70,ViewWidth,19,FamilyMist);
 font(10,bold,ink);label(10,84,"Expected SHA-256");
 fingerprint(104,p->hash,p->hash);
 boxFill(0,128,ViewWidth,19,FamilyMist);
 font(10,bold,ink);label(10,142,r->local?"Local SHA-256":"Received SHA-256");
 if(r->actual[0])fingerprint(162,r->actual,p->hash);
 else{font(10,0,muted);label(10,165,"No complete digest");}
 familyRule(0,187,ViewWidth);
 font(10,bold,ink);
 if(!r->attempts)label(10,205,"No attempts yet");
 else{
  sprintf(b,"Attempt %lu",r->attempts);label(10,205,b);
  if(r->attempts>1){
   sprintf(b,"Previous %s",resultName(r->previous,r->previousLocal));
   font(10,0,muted);clipped(113,205,127,b);
  }
 }
 font(10,0,ink);clipped(10,223,228,depot?"Sheep Depot:Fetch List":p->url);
 font(10,0,muted);clipped(10,242,228,folderName);
}

static void paintRate(void){
 char b[64];
 int height=rateView.bounds.bottom,base=height-28;
 int active=running&&!checking;
 unsigned long peak=1,current=rate.samples[RateSlots-1];
 for(int i=0;i<RateSlots;i++)if(peak<rate.samples[i])peak=rate.samples[i];
 boxFill(0,0,ViewWidth,height,paper);
 font(10,bold,ink);label(9,16,!active?"Idle":waitingForData(&rate,TickCount())?"Waiting for data":depot?"Importing":"Downloading");
 sprintf(b,"%lu KiB/s",active?current:0UL);
 label(ViewWidth-10-TextWidth(b,0,strlen(b)),16,b);
 bevel(8,24,232,base-21,0xe9eff3,1);
 for(int j=1;j<4;j++)boxFill(10,base-j*(base-26)/4,228,1,0xcdd9df);
 for(int i=0;i<RateSlots;i++){
  unsigned long n=rate.samples[i];
  int x=11+i*225/RateSlots,h=n?1+(base-29.0)*n/peak:0;
  if(h){boxFill(x,base-h,4,h,0x457699);boxFill(x,base-h,4,1,0x213f5b);}
 }
 font(10,0,muted);label(9,height-9,"Recent input");
 sprintf(b,"Scale  %lu KiB/s",peak);label(ViewWidth-10-TextWidth(b,0,strlen(b)),height-9,b);
}

static void prepareViews(void){
 Rect s=qd.screenBits.bounds;
 int side=s.right>=W+ViewWidth+32,x=side?(s.right-W-ViewWidth-16)/2:8;
 int y=(s.bottom-InspectorHeight-MeterHeight-24+36)/2;
 int left=side?x+W+16:s.right-ViewWidth-9;
 /* Leave both command rows clear when the list and inspector overlap.
    On a short desktop the graph fits below the queue on the left. */
 int docY=side?y:48;
 int meterH=s.bottom<520?84:MeterHeight;
 MoveWindow(LabWindow(),x,docY,false);
 LabPaletteOpen(&transfer,"Transfer Info",'J',"SheepFetch Transfer Prefs",'ShF1',
                left,side?y:docY+86,ViewWidth,InspectorHeight,side,paintTransfer);
 LabPaletteOpen(&rateView,"Rate Meter",'M',"SheepFetch Rate Prefs",'ShF1',
                side?left:x+6,side?y+InspectorHeight+24:docY+H+18,ViewWidth,meterH,0,paintRate);
}

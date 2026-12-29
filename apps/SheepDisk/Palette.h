#pragma once
enum { PaletteHeight=344 };
static LabPalette inspector;
static void percentText(Bytes part,Bytes total,char *s){
 if(!total){strcpy(s,"0%");return;}
 unsigned pct=(unsigned)(100.0*part/total+.5);
 if(!part)strcpy(s,"0%");
 else if(!pct)strcpy(s,"<1%");
 else if(pct==100&&part<total)strcpy(s,">99%");
 else sprintf(s,"%u%%",pct);
}
static void drawRing(int x,int y,int diameter,Node *v,Bytes total){
 Rect r;SetRect(&r,x,y,x+diameter,y+diameter);
 color(0xd0d9e3);PaintOval(&r);
 Bytes sum=v->d+v->r;
 if(total&&sum){
  int arc=(int)(360.0*sum/total+.5);
  int split=(int)(360.0*v->d/total+.5);
  color(DataInk);
  if(split==360)PaintOval(&r);
  else if(split)PaintArc(&r,0,split);
  color(ResourceInk);
  if(arc-split==360)PaintOval(&r);
  else if(arc>split)PaintArc(&r,split,arc-split);
 }
 color(ink);FrameOval(&r);
 int inset=diameter/6;
 InsetRect(&r,inset,inset);color(paper);PaintOval(&r);
 char text[16];
 if(!total)strcpy(text,"-");
 else percentText(sum,total,text);
 font(14,bold,ink);
 label(x+(diameter-TextWidth(text,0,strlen(text)))/2,y+diameter/2+5,text);
}

static void measureFork(int y,char *name,unsigned long rgb,Bytes amount,Bytes base){
 int right=inspector.bounds.right-10;
 char value[40],pct[16];
 format(amount,value);
 if(base)percentText(amount,base,pct);else strcpy(pct,"-");
 boxFill(10,y-9,10,10,rgb);
 font(10,bold,ink);label(25,y,name);alignRight(right,y,pct);
 bevel(10,y+6,right-10,11,0xe2e7ed,1);
 if(base&&amount){
  int w=(int)((right-12)*(double)amount/base+.5);
  boxFill(11,y+7,w?w:1,9,rgb);
 }
 font(10,0,ink);
 if(TextWidth(value,0,strlen(value))>right-10)snprintf(value,sizeof value,"%llu",(unsigned long long)(amount));
 alignRight(right,y+31,value);
}

static void paintPalette(void){
 int width=inspector.bounds.right;
 boxFill(0,0,width,PaletteHeight,paper);
 boxFill(0,0,width,29,FamilyNight);
 if(running){
  font(12,bold,paper);label(10,19,"Scanning...");
  font(10,0,ink);label(10,56,"Reading catalog...");
  return;
 }
 /* The preview never changes the target of Return or Reveal. On a
    removed change use the original item and its original parent. */
 int preview=!showing&&selected==scope&&n;
 int i=selected;
 if(preview){
  i=order[0];
  for(int j=1;j<n;j++)if(weight(order[j])>weight(i))i=order[j];
 }
 Node *v=nodes+i,*parent=nodes+scope;
 int removed=showing&&changes.count&&changes.rows[changeRow].after<0;
 if(removed){
  v=baseline.items+changes.rows[changeRow].before;
  parent=baseline.items+v->parent;
 }else if(showing&&i)parent=nodes+v->parent;
 Bytes sum=v->d+v->r,total=parent->d+parent->r;
 itemMark(8,7,v->dir);font(12,bold,paper);
 clipped(30,19,width-37,v->name);
 font(10,bold,ink);
 clipped(10,46,width-20,removed?"Removed item":preview?"Largest in view":
         i==scope?"Current folder":v->dir?"Selected folder":"Selected file");
 drawRing((width-96)/2,56,96,v,total);
 font(10,0,muted);
 char *caption="of folder bytes";
 label((width-TextWidth(caption,0,strlen(caption)))/2,168,caption);
 char value[40];format(sum,value);
 font(12,bold,ink);
 if(TextWidth(value,0,strlen(value))>width-20){font(10,0,ink);snprintf(value,sizeof value,"%llu",(unsigned long long)(sum));}
 label((width-TextWidth(value,0,strlen(value)))/2,187,value);
 boxFill(0,197,width,20,FamilyMist);
 font(10,bold,ink);label(10,211,"Share of each fork");
 measureFork(234,"Data",DataInk,v->d,parent->d);
 measureFork(282,"Resource",ResourceInk,v->r,parent->r);
 font(10,0,muted);
 clipped(10,334,width-20,parent->unknown||!completeUsage(&scan)?"Known bytes only":"Logical bytes");
}


static void refreshPalette(void){LabPaletteRefresh(&inspector);}

static void preparePalette(void){
 Rect screen=qd.screenBits.bounds;
 int wide=screen.right-screen.left;
 int side=wide>=800,width=wide>=980?222:144;
 int x=(wide-W-width-16)/2,y=(screen.bottom-H+36)/2;
 if(side)MoveWindow(LabWindow(),x,y,false);
 LabPaletteOpen(&inspector,"Inspector",'J',"SheepDisk Inspector Prefs",'AtL1',
                side?x+W+16:screen.right-width-9,side?y:110,width,PaletteHeight,1,paintPalette);
}

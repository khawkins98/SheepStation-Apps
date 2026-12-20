#pragma once

/* Keep the map a paired light surface under dark schemes. Blue folders and
   cream documents also have different silhouettes at low color depths. */
enum { DataInk=0x33569c, ResourceInk=0xad4821 };

static void itemMark(int x,int y,int folder){
 if(folder){
  boxFill(x+1,y+1,7,3,ink);
  boxFill(x,y+3,16,11,ink);
  boxFill(x+2,y+2,5,2,0x699ecb);
  boxFill(x+1,y+4,14,9,0x699ecb);
  boxFill(x+1,y+6,14,1,ink);
  boxFill(x+1,y+7,14,1,paper);
  boxFill(x+1,y+8,13,4,0xbceaff);
 }else{
  boxFill(x+2,y,9,15,ink);
  boxFill(x+10,y+3,4,12,ink);
  boxFill(x+3,y+1,7,13,paper);
  boxFill(x+9,y+4,4,10,paper);
  boxFill(x+11,y+1,1,2,ink);
  boxFill(x+12,y+2,1,1,ink);
  boxFill(x+5,y+7,6,1,shade);
  boxFill(x+5,y+10,5,1,shade);
 }
}

/* A nonempty fork keeps at least one pixel. In a single-fork view only
   the inspector retains the split, independent of the map's area scale. */
static void forksBar(Node *v,int x,int y,int w,int h){
 double sum=(double)v->d+v->r;
 int d=sum?(int)(w*v->d/sum+.5):0;
 if(v->d&&!d)d=1;
 if(v->r&&d==w)d--;
 boxFill(x-1,y-1,w+2,h+2,ink);
 boxFill(x,y,w,h,FamilyMist);
 if(d)boxFill(x,y,d,h,DataInk);
 if(v->r)boxFill(x+d,y,w-d,h,ResourceInk);
}

static void mapShare(int i,char *s){
 if(!weight(scope)){strcpy(s,"0%");return;}
 unsigned pct=(unsigned)(100.0*weight(i)/weight(scope)+.5);
 if(!weight(i))strcpy(s,"0%");
 else if(!pct)strcpy(s,"<1%");
 else if(pct==100&&weight(i)<weight(scope))strcpy(s,">99%");
 else sprintf(s,"%u%%",pct);
}

static void drawTile(int i){
 Node *v=nodes+i;
 int x=v->x,y=v->y,w=v->w,h=v->h,chosen=i==selected;
 if(!w||!h)return;
 if(w<4||h<4){
  boxFill(x,y,w,h,chosen?FamilyHoney:v->dir?FamilyBlue:FamilyMist);
  return;
 }
 --w;--h; /* Leave the shared right and bottom rules inside the hit box. */
 unsigned long body=v->dir?0xbad8ed:0xfff3d9;
 unsigned long fg=chosen?paper:ink;
 if(chosen){
  boxFill(x,y,w,h,FamilyHoney);
  if(w<=6||h<=6)return;
  boxFill(x+2,y+2,w-4,h-4,0x223e69);
 }else{
  boxFill(x,y,w,h,body);
  if(w>10&&h>10){
   boxFill(x,y,w,1,paper);
   boxFill(x,y,1,h,paper);
  }
 }
 if(h<22||w<24)return;
 int pad=w>=100&&h>=50?8:4;
 int left=x+pad,right=x+w-pad,top=y+pad;
 int wide=right-left;
 int mark=v->dir||wide>=50||wide<32;
 if(mark){
  itemMark(left,top,v->dir);
  left+=20;
 }
 /* On a tall, narrow tile, spend vertical space before shortening a name.
    Keep the second line clear of both the value and the percentage. */
 int extra=0;
 font(wide>=88&&h>=40?12:10,bold,fg);
 if(mark&&wide>=42&&h-2*pad>=68&&TextWidth(v->name,0,strlen(v->name))>right-left){
  int split=0;
  for(int j=1;v->name[j];j++)
   if(v->name[j]==' '&&TextWidth(v->name,0,j)<=right-left)split=j;
  if(split){
   char first[256];memcpy(first,v->name,split);first[split]=0;
   label(left,top+12,first);
   clipped(x+pad,top+28,wide,v->name+split+1);
  }else clipped(x+pad,top+28,wide,v->name);
  extra=16;
 }else if(right-left>=24)clipped(left,top+12,right-left,v->name);

 char share[16],count[48];
 mapShare(i,share);
 int bottom=y+h-pad;
 if(!mode&&wide>=52&&bottom-top>=54){
  forksBar(v,x+pad+1,bottom-5,wide-2,4);
  bottom-=10;
 }
 if(bottom-top<30)return;
 int large=bottom-top>=54&&wide>=70;
 font(large?18:10,bold,fg);
 int sw=TextWidth(share,0,strlen(share));
 if(sw<=wide)label(x+pad,bottom-3,share);
 if(bottom-top>=48+extra){
  char value[40];format(weight(i),value);
  sprintf(count,"%s bytes",value);
  font(10,0,fg);
  if(TextWidth(count,0,strlen(count))<=wide)label(x+pad,top+27+extra,count);
  else if(TextWidth(value,0,strlen(value))<=wide)label(x+pad,top+27+extra,value);
 }
}

static void forkReadout(int x,int y,int width,unsigned long rgb,char *name,Bytes bytes){
 char value[40];format(bytes,value);
 boxFill(x,y-9,10,10,rgb);
 font(10,0,ink);
 int start=x+width-TextWidth(value,0,strlen(value));
 label(start,y,value);
 font(10,bold,ink);
 clipped(x+15,y,start-x-21,name);
}

static void drawInspector(void){
 Node *v=nodes+selected;
 int y=H-130;
 bevel(14,y-17,W-28,57,paper,1);
 itemMark(23,y-10,v->dir);
 font(10,0,ink);
 const char *hint=v->unknown?"Unknown lengths. Known bytes only.":
   running?"Reading folder totals...":
   showing?(selected==scope?"Current folder totals":"Return locates this item"):
   selected==scope?"Folder totals   /   Click, type a name or use arrows":
   !weight(selected)?"No bytes in this view. Try another fork.":
   v->dir?"Folder   /   Return opens this folder":
   offline?"File in saved snapshot":"File   /   Command-E reveals in Finder";
 /* A tile measures the current map. The two counts below always describe
    the entire item, even if only one fork contributes to the map. */
 char detail[128];
 if(!running&&!showing&&!v->unknown&&selected!=scope&&weight(selected)&&weight(scope)){
  char pct[16];mapShare(selected,pct);
  const char *basis=mode==1?"data bytes":mode==2?"resource bytes":"folder bytes";
  const char *action=v->dir?"Return opens folder":offline?"Saved file":"Command-E reveals file";
  sprintf(detail,"%s of %s   /   %s",pct,basis,action);
  hint=detail;
 }
 int start=W-24-TextWidth((Ptr)hint,0,strlen(hint));
 label(start,y+1,hint);
 font(12,bold,ink);clipped(45,y+2,start-57,v->name);
 boxFill(23,y+9,W-46,1,0xc0c7d0);
 /* Reserve the exact number first if the label and number compete. */
 forkReadout(23,y+28,211,DataInk,"Data bytes",v->d);
 forkReadout(W-258,y+28,235,ResourceInk,"Resource bytes",v->r);
 forksBar(v,248,y+18,W-520,11);
}

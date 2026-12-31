#pragma once
#include "Selection.h"

/* The body fits eight rows at 640x480 and twelve at the larger size.
   The same geometry drives drawing, scrolling and hit testing. */
enum { RowTop=95, Pitch=20 };
static int pageRows(void){return (H-153-RowTop)/Pitch;}
static int barEnd(void){return W-32;}
static int nameEnd(void){return W==624?200:247;}
static int graphEnd(void){return barEnd()-226;}

static void outlineRange(void){
 int last=n-pageRows();
 LabVisible(Scroll,!showing&&!tiles&&!running);
 LabRange(Scroll,0,last>0?last:0);
 LabEnable(Scroll,last>0);
}

/* Follow keyboard, search and script selections, while a thumb drag can
   scroll the selected item out of sight until the next selection. */
static void selectNode(int i){
 selected=i;
 if(!tiles&&!showing&&!running){
  int row=0,top=LabValue(Scroll);
  while(row<n&&order[row]!=i)row++;
  if(row==n)top=0;
  else if(row<top)top=row;
  else if(row>=top+pageRows())top=row-pageRows()+1;
  LabSet(Scroll,top);
 }
 LabEnable(OpenSelection,!running&&!showing&&i!=scope&&nodes[i].dir);
 LabEnable(ShowItem,!offline&&!running&&i!=scope);
 LabRefresh();
}

static void ascend(int target){
 int child=scope;
 while(child&&nodes[child].parent!=target)child=nodes[child].parent;
 scope=target;showing=0;list();
 if(child&&child!=target)selectNode(child);
}

static void triangle(int x,int y,int down,unsigned long rgb){
 for(int i=0;i<5;i++){
  if(down)boxFill(x+i,y+i,9-2*i,1,rgb);
  else boxFill(x+i,y+i,1,9-2*i,rgb);
 }
}

static void heading(int x,int right,char *title,int active,int key){
 bevel(x,77,right-x,18,active?0xb7cfe8:0xe1e1e1,active);
 if(key)boxFill(x+6,82,9,9,key);
 font(10,bold,ink);
 label(x+(key?20:7),90,title);
 if(active)triangle(right-16,84,!alphabetic,ink);
}

static void alignRight(int right,int y,char *text){
 label(right-TextWidth(text,0,strlen(text)),y,text);
}

/* Reserve each numeric column independently. Exact values remain visible
   in the inspector when even an ungrouped count would cross a rule. */
static void rowBytes(int right,int y,Bytes bytes){
 char value[40];
 format(bytes,value);
 if(TextWidth(value,0,strlen(value))>73)snprintf(value,sizeof value,"%llu",(unsigned long long)(bytes));
 if(TextWidth(value,0,strlen(value))>73){
  snprintf(value,sizeof value,"%llu",(unsigned long long)(bytes/(1024*1024)));
  strcat(value," MB");
 }
 alignRight(right,y,value);
}

static void forkSegment(int x,int y,int width,int resource){
 if(!width)return;
 boxFill(x,y,width,10,resource?ResourceInk:DataInk);
 boxFill(x,y,width,8,resource?0xd97128:0x487cc5);
 boxFill(x,y,width,2,resource?0xffbc62:0x92c8ff);
}

/* Bar length is relative to the largest sibling, even in name order.
   Percentages always refer to the current folder. A positive fork gets
   one pixel before rounding can make it disappear in a long tail. */
static void siblingBar(int i,int x,int y,int width,Bytes peak){
 Node *v=nodes+i;
 Bytes total=weight(i);
 bevel(x-1,y-1,width+2,12,0xe3e9ee,1);
 if(!total||!peak)return;
 int w=(int)((double)width*total/peak+.5);
 int data=mode!=2&&v->d,resource=mode!=1&&v->r;
 if(w<data+resource)w=data+resource;
 int d=data?(int)((double)w*v->d/total+.5):0;
 if(d<data)d=data;
 if(d>w-resource)d=w-resource;
 forkSegment(x,y,d,0);
 forkSegment(x+d,y,w-d,1);
}

static void drawOutline(void){
 int a=nameEnd(),b=graphEnd(),end=barEnd();
 int top=LabValue(Scroll);
 heading(16,a,"Name",alphabetic,0);
 /* The right-hand summary can sit behind the inspector. Name the
    denominator beside the bars even on a compact desktop. */
 heading(a,b,mode==1?"Data fork":mode==2?"Resource fork":"Both forks",!alphabetic,0);
 heading(b,b+52,"Share",0,0);
 heading(b+52,b+135,"Data",0,DataInk);
 heading(b+135,end,"Resource",0,ResourceInk);
 Bytes peak=0;
 for(int j=0;j<n;j++)if(weight(order[j])>peak)peak=weight(order[j]);
 for(int k=0;k<pageRows();k++){
  int row=top+k,y=RowTop+k*Pitch;
  int chosen=row<n&&order[row]==selected;
  unsigned long fg=chosen?labSelection(1):ink;
  boxFill(16,y,end-16,Pitch,chosen?labSelection(0):row%2?0xeff4fa:paper);
  if(row>=n)continue;
  int i=order[row];Node *v=nodes+i;
  if(v->dir)triangle(22,y+5,0,chosen?fg:muted);
  itemMark(33,y+2,v->dir);
  font(12,0,fg);clipped(54,y+14,a-60,v->name);
  siblingBar(i,a+7,y+5,b-a-14,peak);
  char value[40];
  mapShare(i,value);font(10,0,fg);alignRight(b+45,y+14,value);
  font(10,0,chosen?fg:mode==2?muted:DataInk);
  rowBytes(b+128,y+14,v->d);
  font(10,0,chosen?fg:mode==1?muted:ResourceInk);
  rowBytes(end-7,y+14,v->r);
 }
 if(!n){font(12,0,ink);label(34,RowTop+34,"No items in this folder.");}
}

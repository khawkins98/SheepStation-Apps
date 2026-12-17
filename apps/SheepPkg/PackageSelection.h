#pragma once

enum { Page=5, RowsY=95, RowHeight=20, PagerY=RowsY+Page*RowHeight };
typedef struct { int row,top; char digest[65]; } PackageSelection;

/* Re-entering Advanced rescans the folder. Even the same row number may
   now identify a different file, so discard the old readout on every reset. */
static void selectPackage(PackageSelection *s,int row){
 s->row=row;
 s->top=row/Page*Page;
 s->digest[0]=0;
}
static int packageHit(int x,int y,int width,int top,int count){
 if(x<15||x>=width-15||y<RowsY)return -1;
 if(y<PagerY){
  int row=top+(y-RowsY)/RowHeight;
  return row<count?row:-1;
 }
 if(y<PagerY+21&&count>Page){
  if(x>=16&&x<92&&top)return top-Page;
  if(x>=width-92&&x<width-16&&top+Page<count)return top+Page;
 }
 return -1;
}

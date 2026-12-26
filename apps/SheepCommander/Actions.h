#pragma once

/* A plain click resets the group. The anchor stays fixed across shift-clicks.
   The cursor always belongs to the group, or stands alone when count is zero. */
enum { Limit=512 };
typedef struct {
 unsigned char mark[Limit];
 int count,anchor;
} Group;
static void single(Group *g,int row){
 memset(g,0,sizeof *g);g->anchor=row;
}
static int selectFile(Group *g,const Entry *rows,int cursor,int row,int extend,int toggle){
 if(rows[row].dir||rows[cursor].dir||(!extend&&!toggle)){
  single(g,row);return row;
 }
 if(extend){
  single(g,g->anchor);
  int lo=row<g->anchor?row:g->anchor,hi=row>g->anchor?row:g->anchor;
  for(int i=lo;i<=hi;i++)if(!rows[i].dir){g->mark[i]=1;g->count++;}
 }else{
  if(!g->count){g->mark[cursor]=1;g->count=1;}
  if(g->mark[row]){
   g->mark[row]=0;g->count--;
   if(row==cursor&&g->count){cursor=0;while(!g->mark[cursor])cursor++;}
   row=cursor;
  }else{g->mark[row]=1;g->count++;}
  g->anchor=row;
 }
 if(g->count<2)single(g,row);
 return row;
}
static int legalName(const char *text){
 size_t n=strlen(text);
 if(!n||n>31||text[0]==' '||text[n-1]==' ')return 0;
 for(;*text;text++)if(*text==':'||(unsigned char)*text<32||*text==127)return 0;
 return 1;
}

static Entry *scoutResult(Entry *rows,int count,const char *name,long id){
 Entry *item=findEntry(rows,count,name);
 return item&&!item->dir&&id&&item->file==id?item:NULL;
}

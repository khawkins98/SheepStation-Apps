#ifndef LAB_LOG_SEARCH_H
#define LAB_LOG_SEARCH_H
/* Literal byte search folds ASCII only. MacRoman bytes >= 128 stay exact;
   locale-sensitive folding would claim equivalences this interface cannot show. */
static unsigned char logFold(unsigned char c){return c>='A'&&c<='Z'?c+('a'-'A'):c;}
static int logContains(const char *text,const char *query){
 if(!*query)return 0;
 for(;*text;text++){
  const char *a=text,*b=query;
  while(*a&&*b&&logFold((unsigned char)*a)==logFold((unsigned char)*b)){a++;b++;}
  if(!*b)return 1;
 }
 return 0;
}
/* Logical row access keeps rollover policy in the owner. Examine each retained
   row once, including the origin only after wrapping; never search freed rows. */
static int logFind(int count,int origin,int direction,const char *query,
                   const char *(*row)(int)){
 if(count<=0||!*query)return -1;
 if(origin<0||origin>=count)origin=direction>0?count-1:0;
 for(int n=0;n<count;n++){
  origin=(origin+(direction>0?1:count-1))%count;
  if(logContains(row(origin),query))return origin;
 }
 return -1;
}
#endif

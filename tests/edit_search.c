#include <assert.h>
#include "../apps/SheepEdit/Search.h"

enum {Next,Previous};
static void check(const char *text,const char *q,int a,int b,int direction,
                  int offset,int wrap){
 int wrapped=-1;
 assert(searchOffset(text,strlen(text),q,a,b,direction,&wrapped)==offset);
 assert(wrapped==wrap);
}

int main(void){
 char script[]="log 1\r\nLog 2\nlog 3\rlog 4";
 int n=normalizeText(script,strlen(script)),a,b;
 assert(n==23&&returnsIn(script,n)==3);
 assert(lineBounds(script,n,"3",&a,&b)&&a==12&&b==17);
 check(script,"log",a,b,Previous,0,0);
 check(script,"log",a,b,Next,18,0);
 check(script,"log",18,21,Previous,12,0);
 check(script,"log",12,15,Previous,0,0);
 check(script,"log",0,3,Previous,18,1);
 check(script,"log",18,21,Next,0,1);
 check(script,"log",0,3,Next,12,0);
 assert(!strcmp(script,"log 1\rLog 2\rlog 3\rlog 4"));

 /* Adjacent hits, insertion points and a single occurrence. */
 check("abab","ab",2,4,Previous,0,0);
 check("abab","ab",4,4,Previous,2,0);
 check("abab","ab",0,0,Previous,2,1);
 check("abab","ab",0,2,Next,2,0);
 check("abc","abc",0,3,Previous,0,1);
 check("abc","abc",0,3,Next,0,1);
 check("aaaa","aa",2,4,Previous,0,0);
 check("\x8e\r\x8e","\x8e",2,3,Previous,0,0);

 static char full[DocCap+1];
 memset(full,'x',DocCap);
 memcpy(full+DocCap-3,"end",3);
 check(full,"end",DocCap,DocCap,Previous,DocCap-3,0);
 check(full,"end",1,1,Previous,DocCap-3,1);
 check(full,"end",DocCap,DocCap,Next,DocCap-3,1);

 for(int d=Next;d<=Previous;d++){
  check("","a",0,0,d,-1,0);
  check("abc","",1,1,d,-1,0);
  check("abc","abcd",1,1,d,-1,0);
  check("abc","A",1,1,d,-1,0);
  check("abc","ca",1,1,d,-1,0);
 }
 return 0;
}

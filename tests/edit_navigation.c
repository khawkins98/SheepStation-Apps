#include <assert.h>
#include "../apps/SheepEdit/Navigate.h"
int main(void){
 CoveredBand bands[2]={{64,230},{0,0}};
 /* A centered right-hand match would be hidden under Find at 640x480. */
 int y=selectionY(75,355,16,30,60,bands);
 assert(y>=230&&y+16<=355);
 bands[0]=(CoveredBand){195,355};
 assert(selectionY(75,355,16,30,60,bands)+16<=195);
 bands[1]=(CoveredBand){60,150};
 y=selectionY(75,355,16,30,60,bands);
 assert(y>=150&&y+16<=195);
 bands[0]=bands[1]=(CoveredBand){0,0};
 assert(selectionY(75,355,16,0,60,bands)==75);
 assert(selectionY(75,355,16,59,60,bands)==331);
 const char *s="-- on ignored\r  On run\rreading reading\rTO nextOne(x)\ron -- bad\ronly\rreading";
 int n=strlen(s),a=strstr(s,"On run")-s,b=strstr(s,"TO next")-s;
 assert(handlerOffset(s,n,0,1)==a);
 assert(handlerOffset(s,n,a,1)==b&&handlerOffset(s,n,b,1)==a);
 assert(handlerOffset(s,n,b,-1)==a&&handlerOffset(s,n,a,-1)==b);
 assert(handlerOffset("on ",3,0,1)==-1);
 assert(insertionPoint("abc\rdef",7,1,1)==3);
 assert(insertionPoint("abc\rdef",7,1,4)==3);
 assert(insertionPoint("abc\rdef",7,4,4)==7);
 assert(insertionPoint("",0,0,0)==0);
 Match hits[RowCap];
 assert(matchingLines(s,n,"reading",hits)==2&&hits[0].line==3&&hits[1].line==7);
 assert(matchingLines(s,n,"",hits)==0);
 assert(matchingLines(s,n,"Reading",hits)==0);
 char max[RowCap*2];
 for(int i=0;i<RowCap;i++){max[2*i]='x';max[2*i+1]=13;}
 assert(matchingLines(max,sizeof max,"x",hits)==RowCap&&hits[RowCap-1].line==RowCap);
}

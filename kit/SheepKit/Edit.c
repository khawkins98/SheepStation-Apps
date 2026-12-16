#include "Edit.h"
#include <string.h>
static TEHandle field;
static Rect view;
static int limit;
static int focused=1,windowActive;
static char text[256];
static void setup(void){
 TextFont(4);TextFace(0);TextSize(12);ForeColor(blackColor);BackColor(whiteColor);
}
int EditBegin(int x,int y,int w,int maxBytes){
 if(field||maxBytes<1||maxBytes>255)return 0;
 limit=maxBytes;setup();
 SetRect(&view,x,y,x+w,y+18);
 field=TENew(&view,&view);
 if(!field)return 0;
 TEAutoView(true,field);
 return 1;
}
static void activate(void){
 if(!field)return;
 setup();if(windowActive&&focused)TEActivate(field);else TEDeactivate(field);
}
void EditActivate(int active){windowActive=!!active;activate();}
void EditFocus(int active){focused=!!active;activate();}
void EditEnd(void){
 if(field){TEDeactivate(field);TEDispose(field);field=NULL;}
}
void EditIdle(void){if(field&&windowActive&&focused){setup();TEIdle(field);}}
void EditDraw(void){
 if(!field)return;
 setup();EraseRect(&view);TEUpdate(&view,field);
}
void EditSet(const char *s){
 int n=strlen(s);if(n>limit)n=limit;
 setup();TESetText((Ptr)s,n,field);TESetSelect(n,n,field);
 InvalRect(&view);
}
const char *EditRead(void){
 int n=(**field).teLength;
 if(n<0||n>limit)n=0;
 if(n)memcpy(text,*(**field).hText,n);
 text[n]=0;return text;
}
void EditClick(Point p){
 if(PtInRect(p,&view)){setup();TEClick(p,false,field);}
}
static int room(void){
 return limit-(**field).teLength+(**field).selEnd-(**field).selStart;
}
void EditType(int c){
 if(c==8||c==28||c==29||(c>=32&&c!=127&&room()>0)){
  setup();TEKey(c,field);
 }
}
void EditMenu(int item){
 if(!field)return;
 setup();
 int a=(**field).selStart,b=(**field).selEnd;
 if(item==1||item==2){
  if(a>=b)return;
  /* Copy into stable storage before Scrap Manager can move the text handle. */
  const char *s=EditRead();
  if(ZeroScrap()==0&&PutScrap(b-a,'TEXT',(Ptr)(s+a))==0&&item==1)TEDelete(field);
 }else if(item==3){
  LONGINT off=0,n=GetScrap(NULL,'TEXT',&off);
  if(n<=0||n>32767)return;
  Handle h=NewHandle(0);if(!h)return;
  n=GetScrap(h,'TEXT',&off);
  if(n>0&&n<=room()){
   char paste[256];memcpy(paste,*h,n);
   /* Never execute a pasted newline or accept control characters. */
   for(int i=0;i<n;i++)if((unsigned char)paste[i]<32||paste[i]==127)paste[i]=' ';
   if(a!=b)TEDelete(field);
   TEInsert(paste,n,field);TESetSelect(a+n,a+n,field);
  }
  DisposeHandle(h);
 }else if(item==4)TESetSelect(0,(**field).teLength,field);
}

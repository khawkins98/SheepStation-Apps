#include "Selection.h"
#pragma once
enum { PaletteWidth=240, FindHeight=142, BrowserHeight=152, ResultRows=4 };
static ControlHandle backButton,goButton,insertButton;
static Match matches[RowCap];
static int firstMatch,commandIndex;
static const struct {const char *name,*example;} commands[]={
 {"Display a dialog","display dialog \"Hello\""},
 {"Ask for a file","set f to choose file"},
 {"Ask for a folder","set d to choose folder"},
 {"Read the date","set today to current date"},
 {"Repeat a block","repeat 3 times\r    beep\rend repeat"},
 {"Speak text","say \"Hello\""}
};
enum { CommandCount=sizeof commands/sizeof commands[0] };

#include "PaletteButtons.h"
/* SetControlTitle may schedule another update. Mutating a control during
   every paint can keep the front palette ahead of the document forever. */
static void syncButtons(void){
 if(!fieldReady)return;
 int ready=*term()!=0;
 SetPort(finder.window);
 if(backButton)HiliteControl(backButton,fieldMode==FindMode&&ready?0:255);
 if(goButton){
  Str255 name;LabPString(name,fieldMode==FindMode?"Next":"Go");
  SetControlTitle(goButton,name);HiliteControl(goButton,ready?0:255);
 }
 SetPort(LabWindow());
}
static void drawFind(void){
 unsigned long fg=LabText();
 boxFill(0,0,PaletteWidth,FindHeight,LabSurface());
 font(10,bold,fg);label(9,20,fieldMode==FindMode?"Find":"Line");
 if(!fieldReady){label(9,45,"Search field unavailable.");return;}
 LabFieldFrame(45,7,186,20,query!=0);
 EditDraw();
 const char *q=term();
 if(backButton)Draw1Control(backButton);
 if(goButton)Draw1Control(goButton);
 boxFill(6,61,228,75,paper);
 font(10,0,ink);
 if(fieldMode==LineMode){
  label(13,79,"Enter a source line number.");
  label(13,97,"Wrapped rows count as one line.");
  label(13,120,"Command-F returns to Find.");return;
 }
 if(!*q){label(13,79,"Type an exact match.");
  label(13,97,"Return selects the next match.");
  label(13,115,"Escape returns to the source.");return;}
 int n=snapshot(),hits=matchingLines(text,n,q,matches);
 if(!hits){label(13,79,"No exact match.");return;}
 int line=returnsIn(text,(**doc).selStart)+1;
 firstMatch=0;
 while(firstMatch+ResultRows<hits&&matches[firstMatch+ResultRows-1].line<line)firstMatch++;
 for(int i=0;i<ResultRows&&i+firstMatch<hits;i++){
  Match m=matches[firstMatch+i];
  int y=62+18*i,a=m.offset,b=a;
  while(a>0&&text[a-1]!=13&&a>m.offset-9)a--;
  while(b<n&&text[b]!=13&&b<a+60)b++;
  char snippet[64];memcpy(snippet,text+a,b-a);snippet[b-a]=0;
  boxFill(7,y,226,18,m.line==line?labSelection(0):i%2?FamilyMist:paper);
  font(10,bold,m.line==line?labSelection(1):FamilySky);number(37,y+13,m.line);
  font(10,0,m.line==line?labSelection(1):ink);clipped(44,y+13,183,snippet);
 }
}
static void clickFind(Point p){
 if(!fieldReady)return;
 if(p.v<=30){
  focus(fieldMode);FIELD(EditClick(p));syncSearch();return;
 }
 if(LabPaletteHit(finder.window,goButton,p)){action(Go);return;}
 if(fieldMode!=FindMode)return;
 if(LabPaletteHit(finder.window,backButton,p)){action(PreviousHit);return;}
 if(p.h<7||p.h>=233||p.v<62||p.v>=62+ResultRows*18)return;
 int i=firstMatch+(p.v-62)/18;
 const char *q=term();
 if(i>=matchingLines(text,snapshot(),q,matches))return;
 int a=matches[i].offset;
 strcpy(lastFind,q);focus(0);style();TESetSelect(a,a+strlen(lastFind),doc);
 centerSelection(a);note("First match on this line selected.");
}
static void drawBrowser(void){
 boxFill(0,0,PaletteWidth,BrowserHeight,LabSurface());
 for(int i=0;i<CommandCount;i++){
  int x=6+114*(i%2),y=5+20*(i/2);
  boxFill(x,y,114,20,i==commandIndex?labSelection(0):i%2?FamilyMist:paper);
  font(10,0,i==commandIndex?labSelection(1):ink);clipped(x+5,y+14,105,(char*)commands[i].name);
 }
 boxFill(6,68,228,49,FamilyNight);
 font(10,0,FamilyMint);
 const char *s=commands[commandIndex].example;
 for(int y=81;*s;y+=14){
  int len=strcspn(s,"\r");MoveTo(13,y);DrawText((Ptr)s,0,len);
  s+=len;if(*s)s++;
 }
 font(10,0,LabText());label(8,138,"Below this line");
 if(insertButton)Draw1Control(insertButton);
}
static void clickBrowser(Point p){
 if(p.h>=6&&p.h<234&&p.v>=5&&p.v<65){
  commandIndex=(p.v-5)/20*2+(p.h-6)/114;
  focus(0);LabPaletteRefresh(&browser);return;
 }
 if(!LabPaletteHit(browser.window,insertButton,p))return;
 const char *s=commands[commandIndex].example;
 int n=snapshot(),at=insertionPoint(text,n,(**doc).selStart,(**doc).selEnd);
 char statement[96];
 int prefix=n!=0;
 snprintf(statement,sizeof statement,"%s%s",prefix?"\r":"",s);
 s=statement;
 int len=strlen(s);
 if(n+len>DocCap||returnsIn(text,n)+returnsIn(s,len)>=RowCap){
  note("Example would exceed the document limit.");return;
 }
 /* Insert after a selection without overwriting it or using the Scrap. */
 focus(0);style();remember();TESetSelect(at,at,doc);TEInsert((Ptr)s,len,doc);
 TESetSelect(at+prefix,at+len,doc);updateText();note("Inserted AppleScript text. Command-Z undoes the insertion.");
}
static void prepareViews(void){
 Rect screen=qd.screenBits.bounds;
 int side=screen.right>=W+PaletteWidth+32;
 int x=side?(screen.right-W-PaletteWidth-16)/2:8;
 int y=(screen.bottom-H+36)/2;
 int left=side?x+W+16:screen.right-PaletteWidth-9;
 int top=side?y:y+84;
 MoveWindow(LabWindow(),x,y,false);
 finder.click=clickFind;browser.click=clickBrowser;
 if(LabPaletteOpen(&finder,"Find & Line",'I',"SheepEdit Find Prefs",'ShE1',
                   left,top,PaletteWidth,FindHeight,1,drawFind)){
  SetPort(finder.window);
  fieldReady=EditBegin(48,8,180,44);
  EditFocus(0);
  backButton=LabPaletteButton(finder.window,8,33,108,"Previous");
  goButton=LabPaletteButton(finder.window,123,33,108,"Next");
  SetPort(LabWindow());syncButtons();
 }
 if(LabPaletteOpen(&browser,"AppleScript",'Y',"SheepEdit Script Prefs",'ShE1',
                   left,top+FindHeight+23,PaletteWidth,BrowserHeight,0,drawBrowser)){
  SetPort(browser.window);
  insertButton=LabPaletteButton(browser.window,118,123,113,"Insert");
  SetPort(LabWindow());
 }else LabEnable(Browse,0);
}

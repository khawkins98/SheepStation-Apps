#pragma once
#include "Selection.h"
#include "Terms.h"
#include "PaletteButtons.h"

enum { panelWidth=312, panelHeight=271 };
static unsigned perPage;
static LabPalette palette;
static ControlHandle readButton,moreButton,copyButton;
static Dictionary terms;
static unsigned current;
static char sourceName[64];
static void choose(int dictionary);

static void syncDictionary(void){
  if (!palette.window) return;
  SetPort(palette.window);
  if (copyButton) HiliteControl(copyButton,terms.count?0:255);
  if (moreButton) HiliteControl(moreButton,terms.count>perPage?0:255);
  SetPort(LabWindow());
  LabPaletteRefresh(&palette);
}
static void loadDictionary(FSSpec *file){
  /* Read only this application's terminology. A global resource lookup
     could quietly substitute another file's commands. */
  short old=CurResFile(),ref=FSpOpenResFile(file,fsRdPerm);
  current=terms.count=0;
  nameOf(file,sourceName);
  if (ref!=-1){
    UseResFile(ref);
    Handle h=Get1Resource('aete',0);
    if (h){
      Size n=GetHandleSize(h);
      if (n>0 && n<=32768){
        HLock(h);
        readTerms(&terms,(const unsigned char *)*h,n);
        HUnlock(h);
      }
      ReleaseResource(h);
    }
    CloseResFile(ref);
    UseResFile(old);
  }
  LabPaletteShow(&palette);
  syncDictionary();
  strcpy(status,terms.count?"Dictionary read. Run still uses the selected script.":
                            "No supported dictionary. Script and results unchanged.");
}
static void drawDictionary(void){
  int offset=18*(6-perPage);
  unsigned long fg=LabText();
  boxFill(0,0,panelWidth,panelHeight-offset,LabSurface());
  boxFill(6,5,300,23,FamilyNight);
  font(10,bold,paper);
  clipped(13,21,234,*sourceName?sourceName:"Application commands");
  boxFill(6,31,300,terms.count?18*perPage:108,paper);
  if (!terms.count){
    font(10,bold,ink);
    label(14,53,*sourceName?"No supported commands found.":"Choose a trusted application.");
    font(10,0,ink);
    label(14,75,"Read its command names and event codes.");
    label(14,93,"Try SheepDisk, SheepShell or SheepCommander.");
    label(14,117,"Reading a dictionary does not run a script.");
    font(10,0,fg);label(10,165,"Supports one English suite with direct arguments.");
    label(10,185,"Command-D opens another dictionary.");
  } else {
    char text[96];
    snprintf(text,sizeof text,"%u / %u",current+1,terms.count);label(251,21,text);
    unsigned start=current/perPage*perPage;
    for (unsigned i=start;i<terms.count && i<start+perPage;i++){
      Term *t=terms.terms+i;
      int y=31+18*(i-start);
      boxFill(6,y,300,18,i==current?labSelection(0):i%2?FamilyMist:paper);
      font(10,0,i==current?labSelection(1):ink);clipped(13,y+13,192,t->name);
      TextFont(4);snprintf(text,sizeof text,"%.4s / %.4s",t->event,t->event+4);
      label(214,y+13,text);
    }
    Term *t=terms.terms+current;
    font(10,bold,fg);clipped(10,155-offset,292,terms.title);
    font(10,0,fg);
    const char *desc=t->description;
    int n=strlen(desc),wrap=n;
    while(wrap>1 && TextWidth((Ptr)desc,0,wrap)>287)wrap--;
    if(wrap<n){
      int word=wrap;
      while(word && desc[word-1]!=' ')word--;
      if(word)wrap=word;
    }
    MoveTo(10,172-offset);DrawText((Ptr)desc,0,wrap);
    clipped(10,186-offset,288,(char *)desc+wrap);
    snprintf(text,sizeof text,"%s   %s",t->flags&0x8000?"Optional input":"Input",
             *t->argument?t->argument:
             !strcmp(t->direct,"null")?"None":t->direct);
    clipped(10,206-offset,290,text);
    snprintf(text,sizeof text,"Returns   %.4s",t->reply);label(10,222-offset,text);
  }
  if(readButton)Draw1Control(readButton);
  if(moreButton)Draw1Control(moreButton);
  if(copyButton)Draw1Control(copyButton);
}
static void clickDictionary(Point p){
  if (p.h>=6 && p.h<306 && p.v>=31 && p.v<31+18*(int)perPage){
    unsigned index=current/perPage*perPage+(p.v-31)/18;
    if(index<terms.count){current=index;LabPaletteRefresh(&palette);}
    return;
  }
  if(LabPaletteHit(palette.window,readButton,p)){choose(1);return;}
  if(terms.count>perPage && LabPaletteHit(palette.window,moreButton,p)){
    current=(current/perPage+1)*perPage;
    if(current>=terms.count)current=0;
    LabPaletteRefresh(&palette);
  } else if(terms.count && LabPaletteHit(palette.window,copyButton,p)){
    char *name=terms.terms[current].name;
    strcpy(status,ZeroScrap()||PutScrap(strlen(name),'TEXT',name)?
           "Could not copy the command name.":"Copied the command name. Script and result unchanged.");
    LabRefresh();
  }
}
static unsigned preparePalette(void){
  static int prepared;
  if(prepared)return 30;
  prepared=1;
  Rect screen=qd.screenBits.bounds;
  int fits=screen.right>=W+panelWidth+32;
  /* On small screens leave the Run target above and Copy Result below
     the same floating view. Paging never changes the selected script. */
  perPage=fits?6:4;
  int height=panelHeight-18*(6-perPage);
  int left=fits?(screen.right-W-panelWidth-16)/2:8;
  int top=(screen.bottom-H+36)/2;
  MoveWindow(LabWindow(),left,top,false);
  palette.click=clickDictionary;
  if(LabPaletteOpen(&palette,"Dictionary",'J',"ScriptDeck Dictionary Prefs",'ScD1',
       fits?left+W+16:screen.right-panelWidth-9,fits?top:top+87,
       panelWidth,height,fits,drawDictionary)){
    SetPort(palette.window);
    readButton=LabPaletteButton(palette.window,7,height-33,94,"Read...");
    moreButton=LabPaletteButton(palette.window,106,height-33,90,"More");
    copyButton=LabPaletteButton(palette.window,201,height-33,103,"Copy Name");
    SetPort(LabWindow());syncDictionary();
  }else strcpy(status,"Dictionary unavailable. Script execution is independent.");
  return 30;
}

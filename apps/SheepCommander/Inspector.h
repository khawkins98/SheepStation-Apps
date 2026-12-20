#pragma once
enum { InfoWidth=232, InfoHeight=202 };

/* Keep the physical sides fixed when the user reverses direction.
   A missing peer has no length, even when the source fork is empty. */
static void drawFork(int y,int resource,Entry **items,Comparison c){
 unsigned long n[2]={0,0};
 for(int s=0;s<2;s++)
  if(items[s]&&!items[s]->dir)n[s]=resource?items[s]->r:items[s]->d;
 unsigned long peak=n[0]>n[1]?n[0]:n[1];
 int pair=items[0]&&items[1]&&!items[0]->dir&&!items[1]->dir;
 font(10,bold,ink);label(9,y,resource?"Resource fork":"Data fork");
 if(pair&&!sameFolder()){
  const char *status=forkStatus(c,resource,n[0]==n[1]);
  font(10,0,ink);rightText(222,y,status);
 }
 for(int s=0;s<2;s++){
  int x=9+111*s;
  Entry *v=items[s];
  char value[32];
  if(!v)strcpy(value,c==OffList?"Unknown":c==NameTaken?"Name in use":"No match");
  else if(v->dir)strcpy(value,"Folder");
  else sprintf(value,"%lu bytes",n[s]);
  font(10,0,ink);rightText(x+101,y+14,value);
  boxFill(x,y+18,101,6,FamilyMist);
  if(n[s]){
   int width=(int)((double)n[s]*101/peak+0.5);
   boxFill(x,y+18,width?width:1,6,resource?FamilySage:FamilySky);
  }
 }
}
static void paintInspector(void){
 Pane *p=panes+side;
 Entry *a=p->count?p->rows+p->sel:NULL;
 Entry *b=a?otherEntry(side,a->name):NULL;
 Entry *items[2];items[side]=a;items[1-side]=b;
 Comparison c=a?comparison(a,b,panes[1-side].err):Unchecked;
 boxFill(0,0,InfoWidth,InfoHeight,paper);
 boxFill(0,0,InfoWidth,24,FamilyNight);
 font(11,bold,paper);clipped(9,16,214,a?a->name:"No selection");
 for(int s=0;s<2;s++){
  int x=9+111*s;
  font(10,bold,s==side?FamilySky:ink);
  label(x,39,s==side?"From":"To");
  font(10,0,ink);clipped(x,53,102,panes[s].title);
 }
 familyRule(7,59,218);
 if(!a){font(10,0,ink);label(9,83,"Select a source file.");return;}
 drawFork(74,0,items,c);drawFork(116,1,items,c);
 font(10,bold,ink);label(9,158,"Finder details");
 font(10,0,ink);
 rightText(222,158,!b||a->dir||b->dir||sameFolder()?"-":
           sameDetails(a,b)?"Match":"Differ");
 boxFill(0,170,InfoWidth,32,FamilyMist);
 font(10,bold,ink);label(9,190,task.active?(copying?"Copying":"Verifying"):
    sameFolder()?"Same folder":a->dir?"Folder":comparisonLabel(c));
 font(10,0,ink);rightText(222,190,side?"Right to left":"Left to right");
}
static void prepareInspector(void){
 Rect screen=qd.screenBits.bounds;
 int fits=screen.right>=W+InfoWidth+32;
 int x=fits?(screen.right-W-InfoWidth-16)/2:8;
 int y=(screen.bottom-H+36)/2;
 MoveWindow(LabWindow(),x,y,false);
 LabPaletteOpen(&inspector,"Comparison",'J',"Commander Comparison Prefs",'CmD1',
                fits?x+W+16:screen.right-InfoWidth-9,
                fits?y:y+H-PanelH-InfoHeight-8,InfoWidth,InfoHeight,1,paintInspector);
}

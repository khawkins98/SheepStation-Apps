#include "LabKit.h"
#include "Edit.h"
#include "LabSave.h"
#include "Family.h"
#include "Selection.h"
#include "Engine.h"
#include "Reveal.h"
#include "LogSearch.h"
#include "FolderEvents.h"
#include "FileDrop.h"
#include "UsageFolder.h"
#include <stdio.h>
#include <stdlib.h>
enum { RunLine=1,ClearLog,SaveLog,ShowHelp,ListForks,Usage,Where,Scroll,CopyLog,SaveSelection,RecallLine,FindText,FindNext,FindPrevious,StopScan,Biggest,MapDisk,ShowHistory,SelectOutput,DarkPaper,OpenCommands,OpenHistory,
       ReferenceRows=40,FirstRow=72,RowHeight=16,
       Capacity=384,History=24,MaxInput=78 };
static short W=728,H=486;
static int Page;
enum { Result,Command,Heading,Example,Past };
static int clicked=-1;
static unsigned long clickTick;
typedef struct { char text[94]; short prompt,commandBytes; } LogLine;
static LogLine lines[Capacity],reference[ReferenceRows];
/* Guide and history are temporary views. The transcript keeps its own
   count and scroll origin even when the visible rows belong to a guide. */
static int view,logCount,logTop;
static int recalled,historyPage;
static LabPalette commands,recent;
static void syncHistory(void);
static int startLine,used,top,hcount,hpos;
static int anchor=-1,extent=-1,outputFocus;
static int selected(int i){
 return anchor>=0&&i>=(anchor<extent?anchor:extent)&&i<=(anchor>extent?anchor:extent);
}
static char history[History][MaxInput+1],draft[MaxInput+1],status[100];
static const char *names[]={"pwd","cd","ls","df","du","find","file","cat","grep","volumes","station","reveal","map","help","clear","history",NULL};
static char search[MaxInput+1];
static int lastTop(void){return used>Page?used-Page:0;}
static void inputFocus(void){
 clicked=-1;
 if(outputFocus)strcpy(status,"Command input");
 outputFocus=0;anchor=extent=-1;EditFocus(1);
}
static LogLine *logRow(int i){return &lines[(startLine+i)%Capacity];}
static LogLine *at(int i){return view?&reference[i]:logRow(i);}
static void output(void){
 if(!view)return;
 inputFocus();
 view=0;used=logCount;top=logTop;
 LabEnable(ClearLog,1);
 LabRange(Scroll,top,lastTop());LabRefresh();
}
static const char *searchRow(int i){return at(i)->text;}
static void append(const char *s,int prompt){
 /* Indices refer to the current ring. New output invalidates the selection
    before rollover can make it refer to unrelated retained lines. */
 if(outputFocus)inputFocus();
 if(view&&used>=ReferenceRows)return;
 if(used==Capacity){startLine=(startLine+1)%Capacity;used--;}
 LogLine *l=at(used++);
 snprintf(l->text,sizeof(l->text),"%.93s",s);
 for(char *p=l->text;*p;p++)if((unsigned char)*p<32)*p=' ';
 l->prompt=prompt;
}
static void emit(const char *s){append(s,Result);}
/* The left column is the exact editable text. Keep the description in
   the visible row for searching, copying and saving with the example. */
static void example(const char *command,const char *detail){
 char row[94];
 snprintf(row,sizeof row,"%-28s%s",command,detail);
 if(view&&used>=ReferenceRows)return;
 append(row,Example);
 at(used-1)->commandBytes=strlen(command);
}
/* The browser and searchable guide share the exact command strings,
   including the trailing space for commands that need an argument. */
typedef struct {const char *cmd,*detail;} ExampleRow;
static const ExampleRow examples[][5]={
 {{"pwd","Show the current folder"},{"cd ..","Go up one level"},
  {"ls --forks","List data and resource fork sizes"},
  {"ls --forks | grep -i TEXT","Filter the listing for TEXT"},
  {"find *.txt","Look for names ending in .txt"}},
 {{"df -h","Check space on mounted volumes"},{"du -h","Measure both forks in this folder"},
  {"map","Open a completed scan in SheepDisk"},{"volumes","List mounted volumes"},
  {"station","Inspect disk information"}},
 {{"cd ","Enter a folder name or path"},{"file ","Inspect a file and its forks"},
  {"cat ","Read text from a data fork"},{"grep -i ","Add search text and a file name"},
  {"reveal ","Add a path to show in Finder"}},
 {{"history","Print recent commands"},{"clear","Erase the displayed rows"},{"help","Show this guide"}}
};
static const char *sections[]={"Folder","Disk","Files","Shell"};
enum { SectionCount=sizeof examples/sizeof examples[0] };
static void help(void){
 for(int i=0;i<SectionCount;i++){
  append(sections[i],Heading);
  for(int j=0;j<5&&examples[i][j].cmd;j++)
   example(examples[i][j].cmd,examples[i][j].detail);
 }
 emit("Use colons in paths and quote names with spaces. Tab completes names.");
 emit("Drop a folder to scan it. Esc stops. Command-D reveals the largest file.");
 emit("Shift-click extends selection. Command-C copies. Command-E saves rows.");
 emit("Command-A selects all output. Command-S saves the entire log.");
 emit("Type text, then Command-F to find it. Command-G next, Command-B back.");
 emit("Up and Down browse history. Double-click a command to edit it.");
 emit("Command-T selects a row. Option-arrows move. Shift-arrows extend.");
}
static void showHistory(void){
 append("Recent commands",Heading);
 for(int j=0;j<hcount;j++)append(history[j],Past);
}
static void referenceView(int id){
 if(ShellScanning())return;
 int closing=view==id;
 output();
 inputFocus();
 if(closing){strcpy(status,"Command input");return;}
 logCount=used;logTop=top;
 view=id;used=top=0;
 /* Clear Display must never erase the transcript behind a reference sheet. */
 LabEnable(ClearLog,0);
 if(id==ShowHelp)help();
 else{showHistory();top=lastTop();}
 strcpy(status,"Double-click to edit. Esc returns.");
 LabRange(Scroll,top,lastTop());LabRefresh();
}
static int recallable(void){
 if(anchor<0||anchor!=extent)return 0;
 int kind=at(anchor)->prompt;
 return kind==Command||kind==Past||kind==Example;
}
static void bottom(void){
 top=lastTop();LabRange(Scroll,top,top);LabRefresh();
}
static void execute(const char *input){
 if(ShellScanning()){strcpy(status,"Esc stops scan");LabRefresh();return;}
 char cmd[MaxInput+1];snprintf(cmd,sizeof cmd,"%.78s",input);
 size_t end=strlen(cmd);
 while(end&&cmd[end-1]==' ')cmd[--end]=0;
 char *first=cmd;while(*first==' ')first++;
 if(first!=cmd)memmove(cmd,first,strlen(first)+1);
 if(!cmd[0])return;
 output();
 if(!hcount||strcmp(history[hcount-1],cmd)){
  if(hcount==History){memmove(history,history+1,sizeof(history[0])*(History-1));--hcount;}
  strcpy(history[hcount++],cmd);
 }
 historyPage=0;syncHistory();
 recalled=0;hpos=hcount;draft[0]=0;
 inputFocus();EditSet("");append(cmd,Command);
 unsigned long t=TickCount();
 if(!strcmp(cmd,"map")){
  int err=ShellMap();
  if(err==-32001)emit("Run du on a folder and wait for a complete scan first.");
  else if(err){char message[96];snprintf(message,sizeof message,"Map failed (%d). Check SheepDisk beside SheepShell. Local report retained.",err);emit(message);}
  else emit("Opened measured tree in SheepDisk.");
 }
 else if(!strcmp(cmd,"help")){bottom();referenceView(ShowHelp);return;}
 else if(!strcmp(cmd,"history"))showHistory();
 else if(!strcmp(cmd,"clear"))used=startLine=0;
 else ShellCommand(cmd,emit);
 sprintf(status,"%lu ticks",TickCount()-t);
 bottom();
}
/* Toolbar commands leave both the live draft and any pending recall intact. */
static void shortcut(const char *cmd){
 char pending[MaxInput+1],saved[MaxInput+1];
 int restoring=recalled||hpos<hcount;
 strcpy(pending,EditRead());strcpy(saved,draft);
 execute(cmd);
 EditSet(pending);
 if(restoring){strcpy(draft,saved);recalled=1;}
}
static void selectRow(int row,int extend){
 if(!extend||anchor<0)anchor=row;
 extent=row;outputFocus=1;EditFocus(0);
 if(row<top)top=row;
 if(row>=top+Page)top=row-Page+1;
 LabRange(Scroll,top,lastTop());
 int count=abs(extent-anchor)+1;
 sprintf(status,"%d row%s selected",count,count==1?"":"s");
 LabRefresh();
}
static int visibleEnd(void){return top+Page<used?top+Page:used;}
static int editCommand(int item);
static int available(int id){
 if(!outputFocus||id==FieldPaste)return EditAvailable(id);
 return (id==FieldCopy&&anchor>=0)||(id==FieldSelect&&used);
}
static void stageLine(const char *line){
 if(!recalled&&hpos==hcount)strcpy(draft,EditRead());
 hpos=hcount;recalled=1;
 output();inputFocus();EditSet(line);
 strcpy(status,"Return runs. Down restores input.");
 LabRefresh();
}
#include "Views.h"
static void action(int id){
 if(id==OpenCommands){LabPaletteShow(&commands);return;}
 if(id==OpenHistory){LabPaletteShow(&recent);return;}
 if(id>=FieldCut&&id<=FieldClear){
  if(available(id)&&!editCommand(id-FieldCut+1))EditCommand(id);
  return;
 }
 if(id==StopScan){
  if(ShellScanning()){ShellPollUsage(1);strcpy(status,"Cancelled");bottom();}
  return;
 }
 if(id==Biggest){
  strcpy(status,ShellRevealLargest()?"Rescan first":"Finder verified");LabRefresh();return;
 }
 static char transcript[Capacity*98+1];
 if(id==FindText||id==FindNext||id==FindPrevious){
  int origin=extent;
  if(id==FindText){
   const char *q=EditRead();
   if(!*q){strcpy(status,"Type search text in input first");LabRefresh();return;}
   if(strcmp(q,search))origin=-1;
   snprintf(search,sizeof search,"%s",q);
  }
  if(!*search){strcpy(status,"Type text, then Command-F");LabRefresh();return;}
  int row=logFind(used,origin,id==FindPrevious?-1:1,search,searchRow);
  if(row<0){strcpy(status,"No matching retained row");LabRefresh();return;}
  selectRow(row,0);
  sprintf(status,"Match row %d of %d",row+1,used);LabRefresh();return;
 }
 if(id==Scroll){clicked=-1;top=LabValue(id);LabRefresh();return;}
 if(id==RunLine)execute(EditRead());
 if(id==ClearLog&&!view){inputFocus();used=startLine=0;strcpy(status,"Cleared");bottom();}
 if(id==ShowHistory||id==ShowHelp){referenceView(id);return;}
 if(id==SelectOutput&&used)selectRow(visibleEnd()-1,0);
 if(id==DarkPaper){LabRefresh();return;}
 if(id==ListForks)shortcut("ls --forks");
 if(id==MapDisk)shortcut("map");
 if(id==Usage)shortcut("du -h");
 if(id==Where)shortcut("df -h");
 if(id==RecallLine){
  if(recallable()){
   LogLine *row=at(anchor);
   char line[MaxInput+1];snprintf(line,sizeof line,"%.78s",row->text);
   if(row->prompt==Example)line[row->commandBytes]=0;
   stageLine(line);
  }else strcpy(status,"Select one command row first");
  LabRefresh();return;
 }
 if(id==SaveSelection&&anchor<0){strcpy(status,"Select output rows first");LabRefresh();return;}
 if(id==SaveLog||id==CopyLog||id==SaveSelection){
  char *dst=transcript;
  int selection=id==SaveSelection;
  int count=view&&!selection?logCount:used;
  for(int j=0;j<count;j++){
   if(selection&&!selected(j))continue;
   LogLine *l=selection?at(j):logRow(j);
   if(l->prompt==Command){*dst++='>';*dst++=' ';}
   size_t n=strlen(l->text);memcpy(dst,l->text,n);dst+=n;*dst++='\r';
  }
  *dst=0;
  if(id==CopyLog){
   if(!count)strcpy(status,"Nothing to copy");
   else strcpy(status,ZeroScrap()||PutScrap(dst-transcript,'TEXT',transcript)?"Copy failed":"Transcript copied");
  }else{
   OSErr e=LabSaveText(id==SaveSelection?"Shell Selection":"Shell Log",transcript);
   if(e&&e!=userCanceledErr)sprintf(status,"Save error %d",e);
   else strcpy(status,e?"Save canceled":"Saved");
  }
  LabRefresh();
 }
}
/* Transcript selection is whole rows and read-only. Input retains its native
   TextEdit editing contract whenever it has focus. No cut mutates the ring. */
static int editCommand(int item){
 if(!outputFocus)return 0;
 if(item==3){inputFocus();LabRefresh();return 0;}
 if(item==4){if(used){anchor=0;extent=used-1;}strcpy(status,"All retained rows selected");}
 if(item==2){
  static char copy[Capacity*98+1];char *dst=copy;int n=0;
  for(int j=0;j<used;j++)if(selected(j)){
   LogLine *l=at(j);
   if(l->prompt==Command){*dst++='>';*dst++=' ';}
   size_t len=strlen(l->text);memcpy(dst,l->text,len);dst+=len;*dst++='\r';n++;
  }
  if(!n)strcpy(status,"Select output rows first");
  else if(ZeroScrap()||PutScrap(dst-copy,'TEXT',copy))strcpy(status,"Copy failed");
  else sprintf(status,"Copied %d row%s",n,n==1?"":"s");
 }
 LabRefresh();return 1;
}
static void key(int c){
 if(c==27&&ShellScanning()){action(StopScan);return;}
 if(c==27&&view){output();strcpy(status,"Command input");return;}
 /* Scroll independently of the TextEdit caret and selection anchor. */
 if(c==1||c==4||c==11||c==12){
  int next=c==1?0:c==4?lastTop():top+(c==11?1-Page:Page-1);
  top=next<0?0:next>lastTop()?lastTop():next;
  LabRange(Scroll,top,lastTop());LabRefresh();return;
 }
 if((c==30||c==31)&&(LabModifiers()&(shiftKey|optionKey))&&used){
  int row=outputFocus?extent+(c==30?-1:1):visibleEnd()-1;
  if(row>=0&&row<used)selectRow(row,LabModifiers()&shiftKey);
  return;
 }
 if(outputFocus){inputFocus();LabRefresh();if(c==27)return;}
 if(c==13||c==3){action(RunLine);return;}
 if(c==27){EditSet("");recalled=0;hpos=hcount;return;}
 if(c==30||c==31){
  if(hpos==hcount&&!recalled)strcpy(draft,EditRead());
  recalled=0;
  if(c==30&&hpos)hpos--;
  if(c==31&&hpos<hcount)hpos++;
  EditSet(hpos==hcount?draft:history[hpos]);
  if(hpos==hcount)strcpy(status,"Current input");
  else sprintf(status,"History %d of %d",hpos+1,hcount);
  LabRefresh();return;
 }
 if(c==9){
  const char *prefix=EditRead(),*match=NULL;
  if(strchr(prefix,' ')){
   char result[MaxInput+1];
   int n=ShellCompletePath(prefix,result,sizeof result);
   if(n>0)EditSet(result);
   if(n>1)sprintf(status,"%d matches",n);
   else strcpy(status,n==1?"Completed":n==0?"No match":n==-1?"Name too long":"Check path");
   LabRefresh();return;
  }
  for(int i=0;names[i];i++)if(!strncmp(names[i],prefix,strlen(prefix))){
   if(match){strcpy(status,"Ambiguous command");LabRefresh();return;}
   match=names[i];
  }
  if(match){char s[32];sprintf(s,"%s ",match);EditSet(s);}
  return;
 }
 EditType(c);
}
static void click(Point p){
 if(p.v>=H-67&&p.v<H-39&&p.h>=12&&p.h<W-184){inputFocus();EditClick(p);LabRefresh();return;}
 if(p.h<13||p.h>=W-29||p.v<FirstRow||p.v>=FirstRow+Page*RowHeight)return;
 int i=top+(p.v-FirstRow)/RowHeight;
 if(i>=used)return;
 unsigned long now=TickCount();
 int extend=LabModifiers()&shiftKey;
 if(!extend&&clicked==i&&anchor==i&&recallable()&&now-clickTick<=(unsigned long)GetDblTime()){
  action(RecallLine);return;
 }
 clicked=extend?-1:i;clickTick=now;
 selectRow(i,extend);
 if(recallable())strcpy(status,"Recall edits the selected command");

 LabRefresh();
}
static void drawPage(void){
 unsigned long fg=LabText(),bg=LabSurface();
 unsigned long sel=labSelection(0),text=labSelection(1);
 int dark=LabValue(DarkPaper);
 unsigned long pageInk=dark?FamilyMist:ink,subtle=dark?FamilyBlue:muted;
 boxFill(0,0,W,H,bg);
 familyBar(W,120,"SheepShell",ShellScanning()?"Scanning":view==ShowHelp?"Commands":view?"History":outputFocus?"Selection":"Worksheet");
 font(10,bold,fg);label(13,61,"Folder");
 font(10,0,fg);clipped(59,61,W-290,(char*)ShellPath());
 char b[80];sprintf(b,"Rows %d-%d of %d",used?top+1:0,top+Page<used?top+Page:used,used);
 label(W-124,61,b);
 bevel(10,68,W-20,H-142,dark?0x101c23:paper,1);
 boxFill(11,69,34,H-144,dark?0x263e48:0xeeeeee);
 boxFill(45,69,1,H-144,0xb6bac0);
 for(int j=0;j<Page&&j+top<used;j++){
  LogLine *l=at(j+top);int y=FirstRow+12+j*RowHeight;
  int kind=l->prompt,chosen=selected(j+top);
  /* A black system highlight can almost disappear on the dark page.
     Mark the row number independently while retaining the user's colors. */
  if(chosen)boxFill(12,y-12,32,RowHeight,dark?FamilyHoney:FamilySky);
  font(10,0,chosen?(dark?ink:paper):subtle);number(39,y,j+top+1);
  if(chosen||kind==Command||kind==Heading)
   boxFill(46,y-12,W-74,RowHeight,chosen?sel:dark?(kind==Heading?FamilyGrid:0x263e48):kind==Heading?0xdbe3eb:0xe5f2ee);
  if(kind==Heading){
   font(10,bold,chosen?text:pageInk);label(53,y,l->text);
   font(10,0,chosen?text:subtle);label(W-236,y,"Double-click a command to edit");
   continue;
  }
  TextFont(4);TextFace(0);TextSize(12);
  color(chosen?text:kind==Result?pageInk:dark?(kind==Command?FamilyMint:FamilyHoney):kind==Command?0x005139:0x173f89);
  if(kind!=Result)label(53,y,kind==Command?">":":");
  if(kind==Example){
   MoveTo(69,y);DrawText((Ptr)l->text,0,l->commandBytes);
   font(10,0,chosen?text:subtle);clipped(273,y,W-307,l->text+28);
  }else clipped(69,y,W-104,l->text);
 }
 LabFieldFrame(14,H-65,W-200,24,!outputFocus);font(12,bold,0x265876);label(21,H-48,">");
 familyRule(0,H-31,W);
 font(10,0,fg);
 clipped(13,H-11,W/2-18,outputFocus?"Shift-click extends. Command-C copies rows.":"Tab completes names. Up and Down recall commands.");
 font(10,bold,fg);clipped(W/2,H-11,W/2-12,status);
}
/* Reports accept folder references. No arbitrary command
   or caller-supplied path is accepted over Apple Events. */
static char report[1024];
static int reportBusy;
static void captureLine(const char *s){
 size_t n=strlen(report);
 if(n+strlen(s)+2<sizeof report){strcat(report,s);strcat(report,"\r");}
}
static pascal OSErr summary(const AppleEvent *event,AppleEvent *reply,long ref){
 (void)event;(void)ref;
 if(reportBusy)return errAEEventNotHandled;
 reportBusy=1;report[0]=0;
 short volume;int32_t folder;char text[192];
 OSErr err=ShellFolder(&volume,&folder);
 if(err){reportBusy=0;return err;}
 ShellTreeReport(volume,folder,text,sizeof text);
 captureLine(ShellPath());captureLine(text);
 reportBusy=0;
 return AEPutParamPtr(reply,'----','TEXT',report,strlen(report));
}
static unsigned idle(void){
 static int prepared;
 if(!prepared){prepared=1;prepareViews();}
 int scanning=ShellScanning();
 LabEnable(StopScan,scanning);
 LabEnable(RunLine,!scanning&&*EditRead());
 LabEnable(ListForks,!scanning);LabEnable(Usage,!scanning);LabEnable(Where,!scanning);

 LabEnable(RecallLine,recallable());
 LabEnable(SaveSelection,anchor>=0);
 LabEnable(MapDisk,!scanning);
 if(!scanning)return 12;
 int count=ShellPollUsage(0);
 if(count){sprintf(status,"%d  Esc stops",count-1);LabInvalidate(W/2,H-29,W/2,29);return 1;}
 strcpy(status,"Scan finished");bottom();return 12;
}
static void warnDrop(const char *text){output();emit(text);bottom();}
static OSErr folderDrop(FSSpec *file){
 if(ShellScanning()){warnDrop("Stop the current scan first.");return userCanceledErr;}
 long folder;
 OSErr e=usageFolder(file,&folder);
 if(!e)e=ShellEnter(file->vRefNum,folder);
 if(e){warnDrop("Drop a readable folder.");return e;}
 output();ShellCommand("pwd",emit);shortcut("du -h");return noErr;
}
static pascal OSErr treeReport(const AppleEvent *event,AppleEvent *reply,long ref){
 (void)ref;
 FSSpec folder;DescType type;Size bytes;char text[192];
 OSErr e=AEGetParamPtr((AppleEvent*)event,'----',typeFSS,&type,(Ptr)&folder,sizeof folder,&bytes);
 if(e)return e;
 if(type!=typeFSS||bytes!=sizeof folder||folder.name[0]>63)return paramErr;
 long id;
 e=usageFolder(&folder,&id);
 if(e)return e;
 ShellTreeReport(folder.vRefNum,id,text,sizeof text);
 return AEPutParamPtr(reply,'----',typeChar,text,strlen(text));
}
int main(void){
 static const LabItem menu[]={{"Run",'R',RunLine},{"Map in SheepDisk",'I',MapDisk},{"Stop scan",'.',StopScan},{"Reveal largest",'D',Biggest},{"Save Log...",'S',SaveLog},
  {"Copy Transcript",'Y',CopyLog},{"Save Selection...",'E',SaveSelection},
  {"Recall Selected Command",'L',RecallLine},
  {"Find Input in Output",'F',FindText},{"Find Next",'G',FindNext},
  {"Find Previous",'B',FindPrevious},{"Clear Display",'K',ClearLog},{"Command Guide",0,ShowHelp},{"History Sheet",0,ShowHistory},
  {"Select Output",'T',SelectOutput},{"Dark Paper",'J',DarkPaper},
  {"Quit",'Q',LabQuit},{NULL,0,0}};
 if(!LabBeginSized("SheepShell",&W,&H,624,406,menu))return 1;
 Page=(H-150)/RowHeight;
 if(!EditCommands(available))return 1;
 int x=W-504;
 if(!LabCheck(DarkPaper,"Dark",W-205,46,74)||!EditBegin(42,H-61,W-234,MaxInput)||!LabScroll(Scroll,W-27,69,H-144,Page)||
    !LabButton(RunLine,"Run",W-88,H-65,76)||
    !LabButton(RecallLine,"Recall",W-174,H-65,78)||
    !LabButton(OpenCommands,"Commands",x,12,100)||!LabButton(OpenHistory,"History",x+106,12,76)||
    !LabButton(ListForks,"List Forks",x+192,12,87)||!LabButton(Where,"Volumes",x+285,12,80)||
    !LabButton(Usage,"Usage",x+371,12,62)||!LabButton(StopScan,"Stop",x+439,12,55))return 1;
 ShellInit();ShellSetReveal(LabReveal);strcpy(status,"Drop a folder here to measure it.");
 append("pwd",Command);ShellCommand("pwd",emit);bottom();
 AEEventHandlerUPP summaryUPP=NewAEEventHandlerUPP(summary);
 if(summaryUPP&&AEInstallEventHandler('ShL1','rprt',summaryUPP,0,false))strcpy(status,"Report unavailable");
 AEEventHandlerUPP folderUPP=NewAEEventHandlerUPP(folderReport);
 if(!folderUPP||AEInstallEventHandler('ShL1','fold',folderUPP,0,false))strcpy(status,"Typed report unavailable");
 ShellInteractive(emit);
 enableDrops(folderDrop,warnDrop);
 AEEventHandlerUPP treeUPP=NewAEEventHandlerUPP(treeReport);
 if(!treeUPP||AEInstallEventHandler('ShL1','tree',treeUPP,0,false))warnDrop("Tree report unavailable.");
 LabRun((LabActions){drawPage,action,click,key,idle});
 disableDrops();
 if(treeUPP){AERemoveEventHandler('ShL1','tree',treeUPP,false);DisposeAEEventHandlerUPP(treeUPP);}
 if(folderUPP){AERemoveEventHandler('ShL1','fold',folderUPP,false);DisposeAEEventHandlerUPP(folderUPP);}
 if(summaryUPP){AERemoveEventHandler('ShL1','rprt',summaryUPP,false);DisposeAEEventHandlerUPP(summaryUPP);}
 return 0;
}

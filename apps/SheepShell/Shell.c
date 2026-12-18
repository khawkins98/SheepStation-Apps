#include "LabKit.h"
#include "Edit.h"
#include "LabSave.h"
#include "Family.h"
#include "Engine.h"
#include "Reveal.h"
#include "LogSearch.h"
#include "FolderEvents.h"
#include "FileDrop.h"
#include "UsageFolder.h"
#include <stdio.h>
#include <stdlib.h>
enum { RunLine=1,ClearLog,SaveLog,ShowHelp,ListForks,Usage,Where,Scroll,CopyLog,SaveSelection,RecallLine,FindText,FindNext,FindPrevious,StopScan,Biggest,MapDisk,
       Capacity=384,History=24,MaxInput=78 };
static short W=728,H=486;
static int Page;
typedef struct { char text[94]; int prompt; } LogLine;
static LogLine lines[Capacity];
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
 if(outputFocus)strcpy(status,"Command input");
 outputFocus=0;anchor=extent=-1;EditFocus(1);
}
static LogLine *at(int i){return &lines[(startLine+i)%Capacity];}
static const char *searchRow(int i){return at(i)->text;}
static void append(const char *s,int prompt){
 /* Indices refer to the current ring. New output invalidates the selection
    before rollover can make it refer to unrelated retained lines. */
 if(outputFocus)inputFocus();
 if(used==Capacity){startLine=(startLine+1)%Capacity;used--;}
 LogLine *l=at(used++);
 snprintf(l->text,sizeof(l->text),"%.93s",s);
 for(char *p=l->text;*p;p++)if((unsigned char)*p<32)*p=' ';
 l->prompt=prompt;
}
static void emit(const char *s){append(s,0);}
static void help(void){
 append("SheepShell  /  Local commands",2);
 emit("Drop a folder to scan both forks. Esc stops. Command-D reveals the largest file.");
 emit("  map   Open the last complete folder scan in SheepDisk (Command-I).");
 emit("  pwd   cd [folder]   cd ..   volumes   df -h   station (disk info)");
 emit("  ls --forks [folder]   du -h [path]   file path   find [folder] pattern");
 emit("  cat path   reveal path   grep -i text path   history   clear   help");
 emit("Tab completes commands and paths. Use colons and quote names with spaces.");
 emit("  ls --forks | grep -i studio     Filter a command with one literal search.");
 emit("Click output to select rows; Shift-click extends. Copy uses Command-C.");
 emit("Command-A selects retained output. Command-L recalls a selected command.");
 emit("Type a search in input: Command-F finds; Command-G next, Command-B previous.");
 emit("Search is literal, ASCII case-insensitive; MacRoman accented bytes match exactly.");
 emit("Up/Down recall history. Command-E saves selection; Command-S saves all.");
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
 if(!hcount||strcmp(history[hcount-1],cmd)){
  if(hcount==History){memmove(history,history+1,sizeof(history[0])*(History-1));--hcount;}
  strcpy(history[hcount++],cmd);
 }
 hpos=hcount;draft[0]=0;
 inputFocus();EditSet("");append(cmd,1);
 unsigned long t=TickCount();
 if(!strcmp(cmd,"map")){
  int err=ShellMap();
  if(err==-32001)emit("Run du on a folder and wait for a complete scan first.");
  else if(err){char message[96];snprintf(message,sizeof message,"Map failed (%d). Check SheepDisk beside SheepShell. Local report retained.",err);emit(message);}
  else emit("Opened measured tree in SheepDisk.");
 }
 else if(!strcmp(cmd,"help"))help();
 else if(!strcmp(cmd,"history")){for(int j=0;j<hcount;j++)emit(history[j]);}
 else if(!strcmp(cmd,"clear"))used=startLine=0;
 else ShellCommand(cmd,emit);
 sprintf(status,"%lu ticks",TickCount()-t);
 bottom();
}
static int editCommand(int item);
static int available(int id){
 if(!outputFocus||id==FieldPaste)return EditAvailable(id);
 return (id==FieldCopy&&anchor>=0)||(id==FieldSelect&&used);
}
static void action(int id){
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
  anchor=extent=row;outputFocus=1;EditFocus(0);
  if(row<top)top=row;
  if(row>=top+Page)top=row-Page+1;
  LabRange(Scroll,top,lastTop());
  sprintf(status,"Match row %d of %d",row+1,used);LabRefresh();return;
 }
 if(id==Scroll){top=LabValue(id);LabRefresh();return;}
 if(id==RunLine)execute(EditRead());
 if(id==ClearLog){inputFocus();used=startLine=0;strcpy(status,"Cleared");bottom();}
 if(id==ShowHelp)execute("help");
 if(id==ListForks)execute("ls --forks");
 if(id==MapDisk)execute("map");
 if(id==Usage)execute("du -h");
 if(id==Where)execute("df -h");
 if(id==RecallLine){
  if(anchor>=0&&anchor==extent&&at(anchor)->prompt==1){
   char line[MaxInput+1];snprintf(line,sizeof line,"%.78s",at(anchor)->text);
   inputFocus();EditSet(line);strcpy(status,"Command recalled");
  }else strcpy(status,"Select one command row first");
  LabRefresh();return;
 }
 if(id==SaveSelection&&anchor<0){strcpy(status,"Select output rows first");LabRefresh();return;}
 if(id==SaveLog||id==CopyLog||id==SaveSelection){
  char *dst=transcript;
  for(int j=0;j<used;j++){
   if(id==SaveSelection&&!selected(j))continue;
   LogLine *l=at(j);
   if(l->prompt==1){*dst++='>';*dst++=' ';}
   size_t n=strlen(l->text);memcpy(dst,l->text,n);dst+=n;*dst++='\r';
  }
  *dst=0;
  if(id==CopyLog){
   if(!used)strcpy(status,"Nothing to copy");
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
   if(l->prompt==1){*dst++='>';*dst++=' ';}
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
 if(outputFocus){inputFocus();LabRefresh();}
 if(c==13||c==3){action(RunLine);return;}
 if(c==27){EditSet("");hpos=hcount;return;}
 if(c==30||c==31){
  if(hpos==hcount)strcpy(draft,EditRead());
  if(c==30&&hpos)hpos--;
  if(c==31&&hpos<hcount)hpos++;
  EditSet(hpos==hcount?draft:history[hpos]);return;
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
 if(p.v>=H-67&&p.v<H-39&&p.h>=12&&p.h<W-108){inputFocus();EditClick(p);LabRefresh();return;}
 if(p.h<20||p.h>W-39||p.v<60||p.v>=60+Page*16)return;
 int i=top+(p.v-60)/16;
 if(i<used){
  if(!(LabModifiers()&shiftKey)||anchor<0)anchor=i;
  extent=i;outputFocus=1;EditFocus(0);
  sprintf(status,"%d row%s selected",abs(extent-anchor)+1,extent==anchor?"":"s");
  LabRefresh();
 }
}
static void drawPage(void){
 unsigned long fg=LabText(),bg=LabSurface();
 boxFill(0,0,W,H,bg);
 familyBar(W,W==624?123:199,"SheepShell",ShellScanning()?"Scanning":outputFocus?"Selection":"Local console");
 bevel(12,48,W-24,H-124,FamilyNight,1);
 for(int j=0;j<Page&&j+top<used;j++){
  LogLine *l=at(j+top);int y=73+j*16;
  if(selected(j+top))boxFill(14,y-13,W-47,16,FamilySky);
  else if(l->prompt==1)boxFill(14,y-13,W-47,16,FamilyGrid);
  TextFont(4);TextFace(0);TextSize(12);
  color(l->prompt==1?FamilyMint:l->prompt==2?FamilyHoney:FamilyMist);
  if(l->prompt==1){
   boxFill(14,y-13,3,16,FamilyMint);
   color(FamilyMint);label(24,y,">");
  }
  clipped(l->prompt==1?41:24,y,W-82,l->text);
 }
 LabFieldFrame(14,H-65,W-124,24,!outputFocus);font(12,bold,0x265876);label(21,H-48,">");
 familyRule(0,H-31,W);
 familyKey(14,H-11,FamilySky,"Path");
 font(10,0,fg);clipped(67,H-11,W-342,(char*)ShellPath());
 char b[80];sprintf(b,"%d lines",used);
 label(W-250,H-11,b);
 bevel(W-172,H-20,10,10,ShellScanning()?FamilyRust:FamilySage,1);
 font(10,0,fg);clipped(W-156,H-11,144,status);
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
 if(!ShellScanning())return 12;
 int count=ShellPollUsage(0);
 if(count){sprintf(status,"%d  Esc stops",count-1);LabInvalidate(W-176,H-29,176,29);return 1;}
 strcpy(status,"Scan finished");bottom();return 12;
}
static void warnDrop(const char *text){emit(text);bottom();}
static OSErr folderDrop(FSSpec *file){
 if(ShellScanning()){warnDrop("Stop the current scan first.");return userCanceledErr;}
 long folder;
 OSErr e=usageFolder(file,&folder);
 if(!e)e=ShellEnter(file->vRefNum,folder);
 if(e){warnDrop("Drop a readable folder.");return e;}
 ShellCommand("pwd",emit);execute("du -h");return noErr;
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
  {"Find Previous",'B',FindPrevious},{"Clear Display",'K',ClearLog},{"Commands",'/',ShowHelp},
  {"Quit",'Q',LabQuit},{NULL,0,0}};
 if(!LabBeginSized("SheepShell",&W,&H,624,406,menu))return 1;
 Page=(H-150)/16;
 if(!EditCommands(available))return 1;
 if(!EditBegin(42,H-61,W-158,MaxInput)||!LabScroll(Scroll,W-30,50,H-128,Page)||
    !LabButton(RunLine,"Run",W-98,H-65,85))return 1;
 if(W==624){
  if(!LabButton(ListForks,"List Forks",123,13,95)||!LabButton(Usage,"Usage",227,13,76)||
     !LabButton(Where,"Volumes",312,13,88)||!LabButton(ShowHelp,"Help",409,13,74)||
     !LabButton(SaveLog,"Save Log...",492,13,118))return 1;
 }else if(
    !LabButton(ListForks,"List Forks",W-529,13,103)||!LabButton(Usage,"Usage",W-417,13,86)||
    !LabButton(Where,"Volumes",W-322,13,92)||!LabButton(ShowHelp,"Help",W-221,13,83)||
    !LabButton(SaveLog,"Save Log...",W-129,13,115))return 1;
 ShellInit();ShellSetReveal(LabReveal);strcpy(status,"Ready");
 append("Getting started",2);
 emit("  ls --forks    List files with both Mac forks.");
 emit("  du -h         Measure this folder. Press Esc to stop.");
 emit("  map           Open the completed scan in SheepDisk.");
 emit("");
 append("Working with the console",2);
 emit("  Drop a folder to scan it. Press Tab to complete a name.");
 emit("  Use the arrow keys to recall commands. Type help for the full list.");
 emit("");
 append("pwd",1);ShellCommand("pwd",emit);bottom();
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

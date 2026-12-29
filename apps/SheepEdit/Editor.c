#include <stddef.h>
#include "LabKit.h"
#include "Edit.h"
#include "Forks.h"
#include "Family.h"
#include "Search.h"
#include "Navigate.h"
#include "CopyName.h"
#include "Replace.h"
#include <stdio.h>
enum {Load=1,SaveCopy,FindMode,NextHit,LineMode,Go,UndoEdit,Discard,NewFile,ScrollDoc,Share,PreviousHit,CutText,CopyText,PasteText,AllText,ClearText,UseSelection,ShowSelection,PrevHandler,NextHandler,Browse,SaveCurrent,SaveAs,Recent1,Recent2,Recent3,ReplaceAll,RunScript};
static int edit(int item);
static void syncUndo(void);
static short W=742,H=500;
static TEHandle doc;
static Rect view;
static int query,foreground,dirty,undoReady,undoStart,undoEnd;
static int inDialog;
static void endDrops(void);
static int fieldMode=FindMode;
static LabPalette finder,browser;
static int fieldReady;
static void prepareViews(void);
static void syncSearch(void);
static void syncButtons(void);
/* TextEdit draws immediately during typing and selection changes. Restore
   the source port before any document or menu callback can run. */
#define FIELD(call) do {if(fieldReady){SetPort(finder.window);call;SetPort(LabWindow());}} while(0)
static const char *term(void){return fieldReady?EditRead():"";}
static char lastFind[45];
static char text[DocCap+1],before[DocCap+1],saved[DocCap+1],scratch[DocCap+1];
static char title[68]="Untitled",status[152]="Click a line number to select its text. Command-E uses a selection for Find.";
static void style(void){TextFont(4);TextFace(0);TextSize(12);ForeColor(blackColor);BackColor(whiteColor);}
static int snapshot(void){
 int n=(**doc).teLength;
 if(n)memcpy(text,*(**doc).hText,n);
 text[n]=0;return n;
}
static void note(const char *s){snprintf(status,sizeof status,"%s",s);LabRefresh();}
#ifdef SHEEP_OVERVIEW
#include "ShareTitle.h"
#else
#define stopSharing() ((void)0)
#endif
static void activateDoc(void){
 style();if(foreground&&!query)TEActivate(doc);else TEDeactivate(doc);
}
void LabDocumentActivate(int active){
 foreground=!!active;activateDoc();
 FIELD(EditActivate(active&&query));
 LabPaletteRefresh(&finder);
}
void LabDocumentDispose(void){
 endDrops();FIELD(EditEnd());fieldReady=0;
#ifdef SHEEP_OVERVIEW
 overviewRevoke(&grant);overviewEnd();
#endif
 TEDeactivate(doc);TEDispose(doc);doc=NULL;
}
static void focus(int mode){
 query=mode;syncUndo();
 FIELD(EditFocus(mode!=0);EditActivate(foreground&&mode!=0));
 activateDoc();LabRefresh();LabPaletteRefresh(&finder);
}
#include "Save.h"
#include "RunScript.h"
static void saveText(int mode);
static void windowTitle(void){
 Str255 name;
 LabPString(name,title);SetWTitle(LabWindow(),name);
}
static int confirmDiscard(void){
 NavDialogOptions opt={0};GrafPtr port;NavAskDiscardChangesResult reply=0;
 if(NavGetDefaultDialogOptions(&opt))return 0;
 LabPString(opt.savedFileName,title);
 GetPort(&port);OSErr e=NavAskDiscardChanges(&opt,&reply,NULL,NULL);SetPort(port);
 return !e&&reply==kNavAskDiscardChanges;
}
static int height(void){return (**doc).lineHeight>0?(**doc).lineHeight:16;}
static void range(void){
 int top=(view.top-(**doc).destRect.top)/height();
 int max=(**doc).nLines-(view.bottom-view.top)/height();
 if((**doc).teLength&&text[(**doc).teLength-1]==13)max++;
 if(max<0)max=0;
 LabRange(ScrollDoc,top,max);
}
/* Undo belongs to the source document, never to the query field. */
static void syncUndo(void){LabEnable(UndoEdit,undoReady&&!query);}
static void updateText(void){
 syncUndo();
 snapshot();dirty=strcmp(text,saved)!=0;
 style();TESelView(doc);range();LabRefresh();LabPaletteRefresh(&finder);
}
static void remember(void){
 snapshot();strcpy(before,text);undoReady=1;
 undoStart=(**doc).selStart;undoEnd=(**doc).selEnd;
}
static void replaceDoc(const char *s,const char *name){
 stopSharing();
 style();TESetText((Ptr)s,strlen(s),doc);TESetSelect(0,0,doc);
 if(s!=saved)strcpy(saved,s);
 if(name!=title)snprintf(title,sizeof title,"%.63s",name);
 windowTitle();undoReady=0;focus(0);updateText();
}
static OSErr openText(FSSpec *file){
 static char raw[DocCap+1];
 CInfoPBRec pb;LONGINT len=0;
 OSErr e=fileInfo(file,&pb);
 if(!e)e=readSource(file,raw,&len);
 if(!e){
  memcpy(scratch,raw,len);
  int n=normalizeText(scratch,len);
  if(n<0||returnsIn(scratch,n)>=RowCap)e=paramErr;
 }
 if(e){snprintf(status,sizeof status,"Cannot read source (%d). Use plain text within 24 KiB and 900 lines.",e);LabRefresh();return e;}
 char leaf[64];memcpy(leaf,file->name+1,file->name[0]);leaf[file->name[0]]=0;
 trackFile(file,pb.hFileInfo.ioDirID,raw,len);
 replaceDoc(scratch,leaf);note("Opened as MacRoman text. Save a Copy leaves the original intact.");return 0;
}
#include "Drop.h"
int LabMayClose(int interactive){
 if(inDialog||receivingDrop)return 0;
 if(!dirty)return 1;
 if(!interactive)return 0;
 inDialog=1;
 int choice=LabAskSave(title);
 if(choice==LabSaveFirst)saveText(SaveCurrent);
 inDialog=0;
 /* Don't Save consents only to this request. Open can still fail. */
 return choice==LabDontSave||!dirty;
}

static pascal OSErr receiveFile(const AppleEvent *event,AppleEvent *reply,long ref){
 (void)reply;(void)ref;
 if(inDialog||!doc||receivingDrop)return errAEEventNotHandled;
 AEDesc list={typeNull,NULL};int32_t count=0,size=0;AEKeyword key;DescType type;FSSpec file;
 OSErr e=AEGetParamDesc((AppleEvent*)event,keyDirectObject,typeAEList,&list);
 if(!e)e=AECountItems(&list,&count);
 if(!e&&count!=1)e=paramErr;
 if(!e)e=AEGetNthPtr(&list,1,typeFSS,&key,&type,&file,sizeof file,&size);
 if(!e&&(type!=typeFSS||size!=sizeof file||file.name[0]>63))e=paramErr;
 AEDisposeDesc(&list);
 if(dirty)return userCanceledErr;
 return e?e:openText(&file);
}
static void chooseText(void){
 NavDialogOptions opt={0};LabReply rep={0};FSSpec f;GrafPtr port;
 OSErr e=NavGetDefaultDialogOptions(&opt);
 if(!e){
  opt.dialogOptionFlags&=~kNavAllowMultipleFiles;LabPString(opt.windowTitle,"Open script or source text");
  GetPort(&port);e=NavGetFile(NULL,&rep.api,&opt,NULL,NULL,NULL,NULL,NULL);SetPort(port);
  if(!e){e=rep.api.validRecord?LabSelection(&rep,&f):userCanceledErr;NavDisposeReply(&rep.api);}
 }
 if(!e)openText(&f);else note("Open canceled or unavailable. Current source retained.");
}
static void saveText(int mode){
 NavDialogOptions opt={0};LabReply rep={0};GrafPtr port;
 int direct=mode==SaveCurrent&&current.id;
 int dialog=0,replacing=direct;
 FSSpec f=current.file;
 int length=snapshot();
 OSErr e=0;
 if(!direct){
  e=NavGetDefaultDialogOptions(&opt);
  if(e){note("Save dialog unavailable.");return;}
  char suggestion[32];suggestCopyName(suggestion,title);
  LabPString(opt.windowTitle,mode==SaveCopy?"Save a Copy (new name only)":"Save As");
  LabPString(opt.savedFileName,mode==SaveCopy?suggestion:title);
  GetPort(&port);e=NavPutFile(NULL,&rep.api,&opt,NULL,'TEXT','ttxt',NULL);SetPort(port);
  if(!e){
   dialog=1;replacing=rep.api.replacing;
   e=!rep.api.validRecord?userCanceledErr:replacing&&mode==SaveCopy?dupFNErr:LabSelection(&rep,&f);
  }
 }
 if(!e)e=publishText(&f,replacing,direct,length);
 if(!e){
  CInfoPBRec pb;
  OSErr finish=dialog?NavCompleteSave(&rep.api,0):0;
  if(fileInfo(&f,&pb)){
   current.id=0;note("File written. Check the destination before saving again.");
  }else{
   trackFile(&f,pb.hFileInfo.ioDirID,text,length);
   stopSharing();memcpy(title,f.name+1,f.name[0]);title[f.name[0]]=0;
   strcpy(saved,text);dirty=0;windowTitle();
   note(finish?"File written. Check the destination in Finder.":replacing?"Saved changes.":"Saved a new Mac text file.");
  }
 }else if(e==dupFNErr)note("Name in use. Try a new name or replace with Save As.");
 else if(e==CheckExchange){
  current.id=0;
  snprintf(status,sizeof status,"Check %s beside the saved file. Save a Copy before continuing.",backupLeaf);LabRefresh();
 }
 else if(e==StaleSource)note("File changed on disk. Save a Copy under a new name before reopening.");
 else if(e==NotPlain)note("Cannot replace this file or its resources. Save a Copy with a new name.");
 else if(e==userCanceledErr)note("Save canceled. Changes retained.");
 else{snprintf(status,sizeof status,"Save error %d. Check the destination or save a copy elsewhere.",e);LabRefresh();}
 if(dialog)NavDisposeReply(&rep.api);
}
static CoveredBand coveredBy(LabPalette *p){
 if(!p->visible)return (CoveredBand){0,0};
 Point origin={0,0};
 SetPort(p->window);LocalToGlobal(&origin);
 SetPort(LabWindow());GlobalToLocal(&origin);
 /* Allow for the floating window title and frame outside its content. */
 if(origin.h-4>=view.right||origin.h+p->bounds.right+4<=view.left)
  return (CoveredBand){0,0};
 return (CoveredBand){origin.v-20,origin.v+p->bounds.bottom+4};
}
static void centerSelection(int a){
 /* TESelView can leave the first row of a selection below the last
    fully visible baseline. Center its start, including soft wraps. */
 /* Use the bounded row table for palette-aware centering, independent
    of the limited range of screen-coordinate Points. */
 int row=0,rows=(**doc).nLines;
 LONGINT storage=GetHandleSize((Handle)doc);
 if(storage>0&&rows>0&&offsetof(TERec,lineStarts)+sizeof(short)*(size_t)rows<=(size_t)storage){
  const char *table=(const char*)*doc+offsetof(TERec,lineStarts);
  for(int j=1;j<rows;j++){
   short start;memcpy(&start,table+j*sizeof start,sizeof start);
   if(start>a)break;
   row=j;
  }
  int y=(**doc).destRect.top+row*height();
  CoveredBand bands[]={coveredBy(&finder),coveredBy(&browser)};
  TEPinScroll(0,selectionY(view.top,view.bottom,height(),row,rows,bands)-y,doc);
 }
 range();
}

/* The right button always performs Return. Keep the Edit shortcuts
   independent so Command-G can recall Find from Go to Line. */
static void setMode(int mode){
 fieldMode=mode;
}
static void syncSearch(void){
 syncButtons();
 LabPaletteRefresh(&finder);
 if(query)snprintf(status,sizeof status,"%s",query==LineMode?
  "Enter a line number and press Return. Escape returns to the source.":
  "Exact case. Return finds next. Command-B finds previous. Escape returns to the source.");
 LabRefresh();
}
static void jump(int mode){
 int n=snapshot(),a=0,b=0,wrapped=0;
 int previous=mode==PreviousHit;
 if(mode!=LineMode&&fieldMode==LineMode){
  if(query)query=FindMode;
  setMode(FindMode);FIELD(EditSet(lastFind));syncSearch();
 }
 const char *q=term();
 if(mode==LineMode){
  if(!lineBounds(text,n,q,&a,&b)){note("No such line. Enter a line number starting at 1.");return;}
 }else{
  if(!*q){note("Enter text to find.");return;}
  strcpy(lastFind,q);
  a=searchOffset(text,n,q,(**doc).selStart,(**doc).selEnd,previous,&wrapped);
  if(a<0){note("No exact match. Search is case sensitive.");return;}
  b=a+strlen(q);
 }
 focus(0);style();TESetSelect(a,b,doc);TESelView(doc);
 centerSelection(a);
 if(mode==LineMode)note("Line selected. Type to replace it.");
 else if(previous)note(wrapped?"Previous match. Wrapped to the end.":"Previous match selected.");
 else note(wrapped?"Next match. Wrapped to the beginning.":"Next match selected.");
}
static int available(int id){
 if(id==ReplaceAll)return fieldMode==FindMode&&*term();
 if(id==NextHit||id==PreviousHit)return fieldMode==FindMode?*term()!=0:*lastFind!=0;
 if(id==UseSelection){
  if(!fieldReady)return 0;
  int a=(**doc).selStart,n=(**doc).selEnd-a;
  return !query&&n>0&&(size_t)n<sizeof lastFind&&!memchr(text+a,13,n)&&!memchr(text+a,9,n);
 }
 if(id==UndoEdit)return !query&&undoReady;
 if(id==CutText||id==CopyText||id==ClearText)
  return query?EditSelection():(**doc).selStart<(**doc).selEnd;
 if(id==AllText)return query?EditAvailable(FieldSelect):(**doc).teLength>0;
 if(id==PasteText){
  if(query)return EditAvailable(FieldPaste);
  LONGINT offset=0;
  return GetScrap(NULL,'TEXT',&offset)>0;
 }
 return 1;
}
static void action(int id){
 if(id==RunScript){
  if(!current.id||dirty){note("Save the script before review.");return;}
  CInfoPBRec pb;
  if(checkTarget(&current.file,1,&pb)){note("Source unavailable or changed. Reopen or save a copy first.");return;}
  runScript(&current.file);return;
 }
 if(id==ReplaceAll){
  if(!available(id))return;
  LONGINT offset=0,n=GetScrap(NULL,'TEXT',&offset);
  if(n<=0||n>DocCap){note("Copy replacement text to the Clipboard first.");return;}
  Handle h=NewHandle(0);if(!h){note("Not enough memory to replace text.");return;}
  n=GetScrap(h,'TEXT',&offset);
  static char replacement[DocCap+1];
  if(n>0&&n<=DocCap)memcpy(replacement,*h,n);
  DisposeHandle(h);
  if(n<=0||n>DocCap||normalizeText(replacement,n)<0){note("Copy plain text to the Clipboard first.");return;}
  snapshot();int count=replaceMatches(scratch,text,term(),replacement);
  if(count<0){note("Replacement exceeds 24 KiB or 900 lines. No changes made.");return;}
  if(!count){note("No exact match. Search is case sensitive.");return;}
  focus(0);style();remember();TESetText(scratch,strlen(scratch),doc);TESetSelect(0,0,doc);
  updateText();snprintf(status,sizeof status,"Replaced %d occurrence%s. Command-Z undoes all replacements.",count,count==1?"":"s");return;
 }
 if(id>=Recent1&&id<=Recent3){
  Location target=recent[id-Recent1];CInfoPBRec pb;
  if(!target.id||!LabMayClose(1))return;
  if(fileInfo(&target.file,&pb)||pb.hFileInfo.ioDirID!=target.id){
   note("Recent file moved or replaced. Use Open to locate it.");return;
  }
  openText(&target.file);return;
 }
 if(id==Browse){focus(0);LabPaletteShow(&browser);return;}
 if(id==PrevHandler||id==NextHandler){
  int n=snapshot(),a=handlerOffset(text,n,(**doc).selStart,id==NextHandler?1:-1);
  if(a<0){note("No lines beginning with on or to.");return;}
  int b=a;while(b<n&&text[b]!=13)b++;
  focus(0);style();TESetSelect(a,b,doc);centerSelection(a);
  note("Handler declaration selected.");return;
 }
 if(id==ShowSelection){
  focus(0);style();TESelView(doc);centerSelection((**doc).selStart);
  note("Showing the start of the selection.");return;
 }
 if(id==UseSelection){
  if(!available(id))return;
  int a=(**doc).selStart,n=(**doc).selEnd-a;
  memcpy(lastFind,text+a,n);lastFind[n]=0;
  LabPaletteShow(&finder);setMode(FindMode);FIELD(EditSet(lastFind));syncSearch();
  note("Selection copied to Find. Command-G finds next. Command-B finds previous.");return;
 }
 if(id==ClearText){
  if(query){FIELD(EditClear());syncSearch();}
  else if(available(id)){style();remember();TEDelete(doc);updateText();}
  return;
 }
 if(id>=CutText&&id<=AllText){
  int item=id-CutText+1;
  if(!edit(item)){FIELD(EditMenu(item));syncSearch();}
  return;
 }
#ifdef SHEEP_OVERVIEW
 if(id==Share)toggleSharing();
#endif
 if((id==Load||id==NewFile)&&!LabMayClose(1))return;
 if(id==Load){inDialog=1;chooseText();inDialog=0;}
 if(id==NewFile){current.id=0;replaceDoc("","Untitled");note("New source.");}
 if(id==SaveCopy||id==SaveCurrent||id==SaveAs){inDialog=1;saveText(id);inDialog=0;}
 if(id==FindMode||id==LineMode){
  if(!fieldReady){note("Find is unavailable.");return;}
  LabPaletteShow(&finder);
  if(fieldMode==FindMode&&*term())strcpy(lastFind,term());
  setMode(id);focus(id);FIELD(EditSet(""));syncSearch();
 }
 if(id==Go&&*term())jump(fieldMode);
 if(id==NextHit&&available(id))jump(FindMode);
 if(id==PreviousHit&&available(id))jump(PreviousHit);
 if(id==Discard){
  if(!dirty){note("No unsaved changes.");return;}
  inDialog=1;int ok=confirmDiscard();inDialog=0;
  if(!ok)return;
  replaceDoc(saved,title);note("Changes discarded.");
 }
 if(id==ScrollDoc){
  style();TEPinScroll(0,view.top-(**doc).destRect.top-height()*LabValue(id),doc);range();LabRefresh();
 }
 if(id==UndoEdit){
  if(!undoReady){note("No edit to undo.");return;}
  focus(0);style();TESetText(before,strlen(before),doc);TESetSelect(undoStart,undoEnd,doc);
  undoReady=0;updateText();note("Undid the last edit.");
 }
}
static int fits(const char *s,int n){
 int a=(**doc).selStart,b=(**doc).selEnd,len=snapshot();
 return len-b+a+n<=DocCap&&returnsIn(text,len)-returnsIn(text+a,b-a)+returnsIn(s,n)<RowCap;
}
static int edit(int item){
 if(query)return 0;
 style();int a=(**doc).selStart,b=(**doc).selEnd;
 if(item==1||item==2){
  if(a<b){
   snapshot();if(ZeroScrap()||PutScrap(b-a,'TEXT',(Ptr)(text+a))){note("Clipboard unavailable.");return 1;}
   if(item==1){remember();TEDelete(doc);updateText();}
  }
 }else if(item==3){
  LONGINT off=0,n=GetScrap(NULL,'TEXT',&off);
  if(n<=0||n>DocCap){note("Paste requires at most 24 KiB of plain text.");return 1;}
  Handle h=NewHandle(0);if(!h)return 1;
  n=GetScrap(h,'TEXT',&off);if(n>0&&n<=DocCap)memcpy(scratch,*h,n);DisposeHandle(h);
  if(n<=0||n>DocCap||(n=normalizeText(scratch,n))<0||!fits(scratch,n)){note("Paste rejected. Check document size and text encoding.");return 1;}
  remember();if(a!=b)TEDelete(doc);TEInsert(scratch,n,doc);TESetSelect(a+n,a+n,doc);updateText();
 }else if(item==4){TESetSelect(0,(**doc).teLength,doc);LabRefresh();}
 return 1;
}
static void key(int c){
 if(c==27){focus(0);note("Editing source.");return;}
 if(query){if(c==13||c==3)jump(query);else{FIELD(EditType(c));syncSearch();}return;}
 if(c==127)return;
 if(c!=8&&c!=9&&c!=13&&c<28)return;
 style();
 if(c<28||c>=32){
  char ch=c;
  if(c!=8&&!fits(&ch,1)){note("Document limit reached. Save a copy before continuing.");return;}
  remember();status[0]=0;
 }
 TEKey(c,doc);updateText();
}
/* Read a fresh handle for each visual row. QuickDraw may move it.
   TextEdit omits the insertion row after a final CR from nLines. */
static int rowStart(int row,int length,LONGINT bytes){
 int rows=(**doc).nLines;
 if(row==rows&&(!length||text[length-1]==13))return length;
 if(row<0||row>=rows)return -1;
 size_t pos=offsetof(TERec,lineStarts)+row*sizeof(short);
 if(bytes<=0||pos+sizeof(short)>(size_t)bytes)return -1;
 short start;memcpy(&start,(char*)*doc+pos,sizeof start);
 return start>=0&&start<=length?start:-1;
}

static void click(Point p){
 if(PtInRect(p,&view)){focus(0);style();TEClick(p,(LabModifiers()&shiftKey)!=0,doc);range();LabRefresh();}
 else if(p.h>=5&&p.h<46&&p.v>=view.top&&p.v<view.bottom){
  int n=snapshot(),y=p.v-(**doc).destRect.top;
  if(y<0)return;
  int a=rowStart(y/height(),n,GetHandleSize((Handle)doc));
  if(a<0)return;
  /* Any continuation selects the same source range as Command-L. */
  while(a&&text[a-1]!=13)a--;
  int b=a;while(b<n&&text[b]!=13)b++;
  focus(0);style();TESetSelect(a,b,doc);
  note("Line selected. Type to replace it.");
 }
}

/* Count matching source lines, not occurrences. This stays meaningful
   for overlapping matches and has one mark per numbered row. */
static int gutter(int n,int caret){
 int h=height(),base=(**doc).destRect.top,rows=(**doc).nLines;
 int current=1+returnsIn(text,caret),line=0,hits=0;
 const char *q=fieldMode==FindMode?term():"";
 LONGINT bytes=GetHandleSize((Handle)doc);
 int len=strlen(q);
 boxFill(5,71,41,H-120,FamilyMist);
 boxFill(46,71,1,H-120,shade);
 for(int j=0;j<=rows;j++){
  int start=rowStart(j,n,bytes);
  if(start<0)break;
  int first=!j||(start&&text[start-1]==13),match=0;
  if(first){
   line++;
   if(len)for(int k=start;k+len<=n&&text[k]!=13;k++){
    if(!memcmp(text+k,q,len)){match=1;hits++;break;}
   }
  }
  int y=base+j*h;
  if(y<view.top||y+h>view.bottom)continue;
  if(line==current)boxFill(5,y,41,h,FamilySky);
  if(first){
   if(match)boxFill(9,y+(h-6)/2,6,6,line==current?FamilyHoney:FamilyRust);
   font(10,0,line==current?paper:muted);number(41,y+h-3,line);
  }else boxFill(38,y+h/2,4,1,line==current?paper:shade);
 }
 return hits;
}

static void drawPage(void){
 int n=snapshot(),a=(**doc).selStart,b=(**doc).selEnd;
 char summary[112];unsigned long fg=LabText();
 boxFill(0,0,W,H,LabSurface());
 Rect mark;SetRect(&mark,9,9,25,25);PlotIconID(&mark,0,0,128);
 font(12,bold,fg);label(31,22,"SheepEdit");
 familyRule(0,33,W);
 font(10,bold,fg);label(10,56,"Handlers");
 font(10,0,fg);clipped(283,56,W-440,query?"Typing in Find & Line":"Click a line number.");
 bevel(4,70,W-8,H-118,paper,1);
 int hits=gutter(n,a);
 style();EraseRect(&view);TEUpdate(&view,doc);

 int start=a;while(start&&text[start-1]!=13)start--;
 font(10,bold,fg);
 sprintf(summary,"Line %d of %d    Col %d",1+returnsIn(text,a),1+returnsIn(text,n),a-start+1);
 clipped(10,H-33,162,summary);
 font(10,0,fg);
 sprintf(summary,"%d selected    %d bytes    MacRoman",b-a,n);
 clipped(182,H-33,W-307,summary);
 familyKey(W-112,H-33,dirty?FamilyRust:FamilySage,dirty?"Modified":"No changes");
 familyRule(0,H-25,W);
 int searching=fieldMode==FindMode&&*term();
 font(10,0,fg);clipped(10,H-8,W-(searching?144:20),status);
 if(searching){
  sprintf(summary,"%d matching line%s",hits,hits==1?"":"s");
  familyKey(W-129,H-8,FamilyRust,summary);
 }
}
#include "Views.h"
static unsigned idle(void){
 static int prepared;
 if(!prepared){prepared=1;prepareViews();}
 if(query&&!finder.visible){focus(0);note("Editing source.");}
 if(query){FIELD(EditIdle());}
 else if(foreground){style();TEIdle(doc);}
 return 10;
}
int main(void){
 static const LabItem menu[]={{"New",'N',NewFile},{"Open...",'O',Load},{"Save",'S',SaveCurrent},{"Save As...",0,SaveAs},{"Save a Copy...",'D',SaveCopy},
 {"Recent 1",'1',Recent1},{"Recent 2",'2',Recent2},{"Recent 3",'3',Recent3},{"Review in ScriptDeck",'T',RunScript},{"Discard Changes...",0,Discard},{"Close",'W',LabQuit},
#ifdef SHEEP_OVERVIEW
 {"Share Title Locally",'K',Share},
#endif
 {"Quit",'Q',LabQuit},{NULL,0,0}};
 if(!LabBeginSized("SheepEdit",&W,&H,624,408,menu))return 1;
 static const LabItem editing[]={
  {"Undo",'Z',UndoEdit},{"-",0,0},{"Cut",'X',CutText},{"Copy",'C',CopyText},
  {"Paste",'V',PasteText},{"Clear",0,ClearText},{"Select All",'A',AllText},{"-",0,0},
  {"Find...",'F',FindMode},{"Find Next",'G',NextHit},{"Find Previous",'B',PreviousHit},
  {"Replace All with Clipboard",'R',ReplaceAll},{"Use Selection for Find",'E',UseSelection},{"Go to Line...",'L',LineMode},
  {"Show Selection",'J',ShowSelection},{"-",0,0},{"Previous Handler",'[',PrevHandler},{"Next Handler",']',NextHandler},{NULL,0,0}};
 if(!LabEditCommands(editing,available))return 1;
 style();SetRect(&view,52,75,W-26,H-53);doc=TENew(&view,&view);if(!doc)return 1;
 TEAutoView(true,doc);
 if(!LabScroll(ScrollDoc,W-21,71,H-120,(H-128)/height())||
    !LabButton(NewFile,"New",W-488,5,60)||!LabButton(Load,"Open...",W-422,5,78)||
    !LabButton(SaveCopy,"Save a Copy...",W-338,5,124)||!LabButton(UndoEdit,"Undo",W-208,5,63)||
    !LabButton(FindMode,"Find...",W-136,5,62)||!LabButton(LineMode,"Line...",W-68,5,62)||
    !LabButton(PrevHandler,"Previous",81,40,95)||!LabButton(NextHandler,"Next",183,40,85)||
    !LabButton(Browse,"AppleScript...",W-140,40,134))return 1;
 recentMenu();windowTitle();range();syncUndo();
 AEEventHandlerUPP lineHandler=NewAEEventHandlerUPP(scriptLine);
 if(lineHandler&&AEInstallEventHandler('ShE1','line',lineHandler,0,false)){
  DisposeAEEventHandlerUPP(lineHandler);lineHandler=NULL;
 }
 AEEventHandlerUPP odoc=NewAEEventHandlerUPP(receiveFile);
 if(odoc&&AEInstallEventHandler(kCoreEventClass,kAEOpenDocuments,odoc,0,false)){
  DisposeAEEventHandlerUPP(odoc);odoc=NULL;note("Use Open to choose a file.");
 }
#ifdef SHEEP_OVERVIEW
 startProvider();
#endif
 if(!beginDrops())note("Window drops unavailable. Use Open to choose a file.");
 LabRun((LabActions){drawPage,action,click,key,idle});
 if(lineHandler&&!AERemoveEventHandler('ShE1','line',lineHandler,false))DisposeAEEventHandlerUPP(lineHandler);
 if(odoc&&!AERemoveEventHandler(kCoreEventClass,kAEOpenDocuments,odoc,false))DisposeAEEventHandlerUPP(odoc);
 return 0;
}

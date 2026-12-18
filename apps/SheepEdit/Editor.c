#include <stddef.h>
#include "LabKit.h"
#include "Edit.h"
#include "Forks.h"
#include "Family.h"
#include "Search.h"
#include <stdio.h>
enum {Load=1,SaveCopy,FindMode,NextHit,LineMode,Go,UndoEdit,Discard,NewFile,ScrollDoc,Share,PreviousHit,CutText,CopyText,PasteText,AllText,ClearText};
static int edit(int item);
static void syncUndo(void);
static short W=742,H=500;
static TEHandle doc;
static Rect view;
static int query,foreground,dirty,undoReady,undoStart,undoEnd;
static int inDialog;
static void endDrops(void);
static int fieldMode=FindMode;
static char lastFind[45];
static char text[DocCap+1],before[DocCap+1],saved[DocCap+1],scratch[DocCap+1];
static char title[68]="Untitled",status[152]="Command-F searches. Command-L goes to a source line.";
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
void LabDocumentActivate(int active){foreground=!!active;activateDoc();}
void LabDocumentDispose(void){
 endDrops();
#ifdef SHEEP_OVERVIEW
 overviewRevoke(&grant);overviewEnd();
#endif
 TEDeactivate(doc);TEDispose(doc);doc=NULL;
}
static void focus(int mode){
 if(mode)fieldMode=mode;
 query=mode;syncUndo();EditFocus(mode!=0);activateDoc();LabRefresh();
}
static void saveText(void);
static void windowTitle(void){
 Str255 name;
 LabPString(name,title);SetWTitle(LabWindow(),name);
}
static int confirmDiscard(void){
 LabOptions opt={0};GrafPtr port;UInt32 reply=0;
 if(NavGetDefaultDialogOptions(&opt.api))return 0;
 LabPString(opt.api.savedFileName,title);
 GetPort(&port);OSErr e=NavAskDiscardChanges(&opt.api,&reply,NULL,NULL);SetPort(port);
 return !e&&reply==1;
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
 style();TESelView(doc);range();LabRefresh();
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
 short ref=0;LONGINT len=0;
 OSErr e=FSpOpenDF(file,fsRdPerm,&ref);
 if(!e)e=GetEOF(ref,&len);
 if(!e&&(len<0||len>DocCap))e=paramErr;
 if(!e&&len)e=readExact(ref,scratch,len);
 e=closeRef(&ref,e);
 if(!e){
  int n=normalizeText(scratch,len);
  if(n<0||returnsIn(scratch,n)>=RowCap)e=paramErr;
 }
 if(e){snprintf(status,sizeof status,"Cannot read source (%d). Use plain text within 24 KiB and 900 lines.",e);LabRefresh();return e;}
 char leaf[64];memcpy(leaf,file->name+1,file->name[0]);leaf[file->name[0]]=0;
 replaceDoc(scratch,leaf);note("Opened as MacRoman text. Save a Copy leaves the original intact.");return 0;
}
#include "Drop.h"
int LabMayClose(int interactive){
 if(inDialog||receivingDrop)return 0;
 if(!dirty)return 1;
 if(!interactive)return 0;
 inDialog=1;
 int choice=LabAskSave(title);
 if(choice==LabSaveFirst)saveText();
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
 LabOptions opt={0};LabReply rep={0};FSSpec f;GrafPtr port;
 OSErr e=NavGetDefaultDialogOptions(&opt.api);
 if(!e){
  opt.api.dialogOptionFlags&=~(1UL<<7);LabPString(opt.api.windowTitle,"Open script or source text");
  GetPort(&port);e=NavGetFile(NULL,&rep.api,&opt.api,NULL,NULL,NULL,NULL,NULL);SetPort(port);
  if(!e){e=rep.api.validRecord?LabSelection(&rep,&f):userCanceledErr;NavDisposeReply(&rep.api);}
 }
 if(!e)openText(&f);else note("Open canceled or unavailable. Current source retained.");
}
static void saveText(void){
 LabOptions opt={0};LabReply rep={0};FSSpec f;GrafPtr port;
 OSErr e=NavGetDefaultDialogOptions(&opt.api);
 if(e){note("Save dialog unavailable.");return;}
 int length=snapshot();
 LabPString(opt.api.windowTitle,"Save a copy of the source");LabPString(opt.api.savedFileName,"Source copy");
 GetPort(&port);e=NavPutFile(NULL,&rep.api,&opt.api,NULL,'TEXT','ttxt',NULL);SetPort(port);
 if(!e){
  e=!rep.api.validRecord?userCanceledErr:rep.api.replacing?dupFNErr:LabSelection(&rep,&f);
  if(!e)e=FSpCreate(&f,'ttxt','TEXT',smSystemScript);
  if(!e){
   short ref=0;
   e=FSpOpenDF(&f,fsWrPerm,&ref);
   if(!e&&length)e=writeExact(ref,text,length);
   e=closeRef(&ref,e);
   if(e)FSpDelete(&f);
   else{
    e=NavCompleteSave(&rep.api,0);
    if(!e){stopSharing();memcpy(title,f.name+1,f.name[0]);title[f.name[0]]=0;strcpy(saved,text);dirty=0;windowTitle();}
   }
  }
  NavDisposeReply(&rep.api);
 }
 if(!e)note("Saved a new Mac text file. Original preserved.");
 else if(e==dupFNErr)note("That name exists. Choose a new name. No file was replaced.");
 else if(e==userCanceledErr)note("Save canceled. Changes retained.");
 else{snprintf(status,sizeof status,"Save error %d. Check the destination. Changes retained.",e);LabRefresh();}
}
static void jump(int mode){
 int n=snapshot(),a=0,b=0,wrapped=0;
 int previous=mode==PreviousHit;
 if(mode!=LineMode&&fieldMode==LineMode){
  if(query)query=FindMode;
  fieldMode=FindMode;EditSet(lastFind);
 }
 const char *q=EditRead();
 if(mode==LineMode){
  if(!lineBounds(text,n,q,&a,&b)){note("No such line. Enter a line number starting at 1.");return;}
 }else{
  strcpy(lastFind,q);
  a=searchOffset(text,n,q,(**doc).selStart,(**doc).selEnd,previous,&wrapped);
  if(a<0){note("No exact match. Search is case sensitive.");return;}
  b=a+strlen(q);
 }
 focus(0);style();TESetSelect(a,b,doc);TESelView(doc);
 /* TESelView can leave the first row of a selection below the last
    fully visible baseline. Center its start, including soft wraps. */
 /* Multiversal declares TEGetPoint as a scalar. Avoid relying on that
    result ABI. The TERec ends with a variable-length row offset table. */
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
  TEPinScroll(0,(view.top+view.bottom-height())/2-y,doc);
 }
 range();
 if(mode==LineMode)note("Line selected. Type to replace it.");
 else if(previous)note(wrapped?"Previous match. Wrapped to the end.":"Previous match selected.");
 else note(wrapped?"Next match. Wrapped to the beginning.":"Next match selected.");
}
static int available(int id){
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
 if(id==ClearText){
  if(query)EditClear();
  else if(available(id)){style();remember();TEDelete(doc);updateText();}
  return;
 }
 if(id>=CutText&&id<=AllText){
  int item=id-CutText+1;
  if(!edit(item))EditMenu(item);
  return;
 }
#ifdef SHEEP_OVERVIEW
 if(id==Share)toggleSharing();
#endif
 if((id==Load||id==NewFile)&&!LabMayClose(1))return;
 if(id==Load||id==SaveCopy)inDialog=1;
 if(id==Load)chooseText();
 if(id==NewFile){replaceDoc("","Untitled");note("New source.");}
 if(id==SaveCopy)saveText();
 if(id==Load||id==SaveCopy)inDialog=0;
 if(id==FindMode||id==LineMode){
  focus(id);EditSet("");note(id==LineMode?"Enter a line number and press Return.":"Enter exact text. Return or Command-G finds next. Command-B finds previous.");
 }
 if(id==Go)jump(fieldMode);
 if(id==NextHit)jump(FindMode);
 if(id==PreviousHit)jump(PreviousHit);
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
 if(query){if(c==13||c==3)jump(query);else EditType(c);return;}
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
static void click(Point p){
 if(PtInRect(p,&view)){focus(0);style();TEClick(p,(LabModifiers()&shiftKey)!=0,doc);range();LabRefresh();}
 else if(p.v>=50&&p.v<=77&&p.h>=60&&p.h<=W-234){focus(fieldMode);EditClick(p);}
}
/* TextEdit reports visual rows, including wraps. Only CR boundaries
   advance the source line number used by Go to Line. Reacquire the handle
   after QuickDraw calls since they may move relocatable blocks. */
static void gutter(int length,int caret){
 int rows=(**doc).nLines,h=height(),base=(**doc).destRect.top;
 int line=1,current=1+returnsIn(text,caret);
 LONGINT bytes=GetHandleSize((Handle)doc);
 if(bytes<=0||rows<0||offsetof(TERec,lineStarts)+sizeof(short)*(size_t)rows>(size_t)bytes)return;
 boxFill(14,85,39,H-148,FamilyMist);
 for(int j=0;j<=rows;j++){
  short start=length;
  if(j<rows)memcpy(&start,(char*)*doc+offsetof(TERec,lineStarts)+j*sizeof start,sizeof start);
  else if(rows&&(!length||text[length-1]!=13))break;
  if(start<0||start>length)break;
  if(j&&(!start||text[start-1]!=13))continue;
  int y=base+j*h;
  if(y>=view.bottom)break;
  if(y>=view.top&&y+h<=view.bottom){
   if(line==current)boxFill(14,y,39,h,FamilySky);
   font(10,0,line==current?paper:muted);number(46,y+h-3,line);
  }
  line++;
 }
}
static void drawPage(void){
 int n=snapshot(),a=(**doc).selStart,b=(**doc).selEnd;
 char summary[112];unsigned long fg=LabText();
 boxFill(0,0,W,H,LabSurface());
 familyBar(W,W-326,"SheepEdit","MacRoman text");
 font(10,bold,fg);label(15,69,fieldMode==LineMode?"Line":"Find");
 /* The editable interior stays black on white. Appearance owns the
    frame and the ring, which must disappear when the window deactivates. */
 LabFieldFrame(61,53,W-297,20,query!=0);
 bevel(13,84,W-26,H-146,paper,1);gutter(n,a);
 style();EraseRect(&view);TEUpdate(&view,doc);
 font(10,bold,fg);sprintf(summary,"Line %d of %d     %d bytes     %d selected",1+returnsIn(text,a),1+returnsIn(text,n),n,b-a);
 label(16,H-42,summary);
 familyKey(W-118,H-42,dirty?FamilyRust:FamilySage,dirty?"Modified":"No changes");
 familyRule(0,H-31,W);font(10,0,fg);clipped(16,H-11,W-32,status);
}
static unsigned idle(void){if(!query&&foreground){style();TEIdle(doc);}return 10;}
int main(void){
 static const LabItem menu[]={{"New",'N',NewFile},{"Open...",'O',Load},{"Save a Copy...",'S',SaveCopy},{"Discard Changes...",0,Discard},{"Close",'W',LabQuit},
#ifdef SHEEP_OVERVIEW
 {"Share Title Locally",'K',Share},
#endif
 {"Quit",'Q',LabQuit},{NULL,0,0}};
 if(!LabBeginSized("SheepEdit",&W,&H,624,408,menu))return 1;
 static const LabItem editing[]={
  {"Undo",'Z',UndoEdit},{"-",0,0},{"Cut",'X',CutText},{"Copy",'C',CopyText},
  {"Paste",'V',PasteText},{"Clear",0,ClearText},{"Select All",'A',AllText},{"-",0,0},
  {"Find...",'F',FindMode},{"Find Next",'G',NextHit},{"Find Previous",'B',PreviousHit},
  {"Go to Line...",'L',LineMode},{NULL,0,0}};
 if(!LabEditCommands(editing,available))return 1;
 style();SetRect(&view,60,91,W-41,H-69);doc=TENew(&view,&view);if(!doc)return 1;
 TEAutoView(true,doc);
 if(!EditBegin(64,54,W-303,44)||!LabScroll(ScrollDoc,W-32,85,H-148,(H-160)/height())||
    !LabButton(Load,"Open...",W-320,11,90)||!LabButton(SaveCopy,"Save a Copy...",W-222,11,131)||
    !LabButton(UndoEdit,"Undo",W-84,11,70)||!LabButton(FindMode,"Find",W-226,51,67)||
    !LabButton(LineMode,"Line",W-151,51,65)||!LabButton(Go,"Go",W-78,51,64))return 1;
 windowTitle();EditFocus(0);range();syncUndo();
 AEEventHandlerUPP odoc=NewAEEventHandlerUPP(receiveFile);
 if(odoc&&AEInstallEventHandler(kCoreEventClass,kAEOpenDocuments,odoc,0,false)){
  DisposeAEEventHandlerUPP(odoc);odoc=NULL;note("Use Open to choose a file.");
 }
#ifdef SHEEP_OVERVIEW
 startProvider();
#endif
 if(!beginDrops())note("Window drops unavailable. Use Open to choose a file.");
 LabRun((LabActions){drawPage,action,click,key,idle});
 if(odoc&&!AERemoveEventHandler(kCoreEventClass,kAEOpenDocuments,odoc,false))DisposeAEEventHandlerUPP(odoc);
 return 0;
}

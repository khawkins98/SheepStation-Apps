/* Guest-only OSA client. Choosing a file never executes it; Run is explicit.
   OSA callbacks bound cooperative execution, not unresponsive remote apps. */
#include "LabKit.h"
#include "Forks.h"
#include "Family.h"
#include <stdio.h>
#include <string.h>
/* Inside Macintosh, Interapplication Communication ch.10. Multiversal omits
   these declarations; AppleScriptLib supplies the classic CFM entry points. */
extern pascal ComponentInstance OpenDefaultComponent(OSType, OSType);
extern pascal long CloseComponent(ComponentInstance);
extern pascal long OSALoad(ComponentInstance, const AEDesc *, long, long *);
extern pascal long OSAExecute(ComponentInstance, long, long, long, long *);
extern pascal long OSADisplay(ComponentInstance, long, DescType, long,
                              AEDesc *);
extern pascal long OSADispose(ComponentInstance, long);
extern pascal long OSACompile(ComponentInstance, const AEDesc *, long, long *);
extern pascal long OSAStore(ComponentInstance, long, DescType, long, AEDesc *);
extern pascal long OSASetActiveProc(ComponentInstance, UniversalProcPtr, long);
extern pascal long OSAScriptError(ComponentInstance, OSType, DescType,
                                  AEDesc *);
static FSSpec chosen;
static int selected, absent, completed, resultAbsent;
static unsigned long runs;
static unsigned long resultBytes;
static int resultTruncated;
static unsigned int resultPage;
static AEEventHandlerUPP openHandler;
static char filename[64] = "No script selected", result[1024] = "",
            status[180] = "Choose a compiled script. Run is a separate action.";
static unsigned long began, calls;
static long error, scriptError;
static unsigned long elapsed;
static int reason;
static short W=690,H=358;
/* MacRoman output uses one byte per cell in Monaco. Prefer a short
   break at a field boundary, then a word. Long tokens still advance. */
static size_t lineEnd(size_t off,size_t n){
  size_t end=off+90;
  if(end>=n)return n;
  for(size_t i=end;i>off+63;i--)
    if(result[i-1]==' '&&result[i-2]==' ')return i;
  for(size_t i=end;i>off+63;i--)
    if(result[i-1]==' ')return i;
  return end;
}
static size_t pageStart(unsigned page){
  size_t n=strlen(result),off=0;
  for(unsigned i=0;i<page*4&&off<n;i++)off=lineEnd(off,n);
  return off;
}
static void refreshDeck(void){
  LabEnable(2,selected);
  LabEnable(3,completed);
  LabEnable(6,resultPage>0);
  LabEnable(7,pageStart(resultPage+1)<strlen(result));
  LabRefresh();
}
static void draw(void) {
  char b[140];
  unsigned long fg=LabText();
  boxFill(0,0,W,H,LabSurface());
  familyBar(W,W-449,"ScriptDeck",absent?"Simulated absence":"AppleScript");
  font(14,bold,fg);clipped(16,71,W-196,filename);
  font(10,bold,fg);
  snprintf(b,sizeof b,"Run %lu    /    %lu ticks",runs,elapsed);
  label(W-167,70,b);
  font(10,0,fg);clipped(16,94,W-32,status);
  boxFill(15,107,W-30,132,FamilyNight);
  font(10,bold,completed&&error?FamilyHoney:FamilyMint);
  label(28,127,completed?(error?"DIAGNOSTIC":"RESULT"):"READY");
  unsigned int pages=0;
  while(pageStart(pages)<strlen(result))pages++;
  if(pages){
    snprintf(b,sizeof b,"Page %u of %u",resultPage+1,pages);
    label(W-114,127,b);
  }
  boxFill(28,136,W-56,1,FamilyGrid);
  font(10,0,paper);TextFont(4);
  if(!result[0])label(28,159,completed?"No text returned.":selected?"Review the script before running it.":"Choose a compiled script or create a rehearsal sample.");
  size_t off=pageStart(resultPage),n=strlen(result);
  for(unsigned i=0;i<4&&off<n;i++){
    size_t end=lineEnd(off,n);
    MoveTo(28,159+20*i);DrawText(result,off,end-off);
    off=end;
  }
  font(10,bold,fg);
  if(resultTruncated)snprintf(b,sizeof b,"%lu source bytes. First 1023 retained.",resultBytes);
  else if(completed)snprintf(b,sizeof b,"%lu callback%s    /    %lu retained byte%s",calls,calls==1?"":"s",(unsigned long)strlen(result),strlen(result)==1?"":"s");
  else strcpy(b,"Run is always a separate action.");
  clipped(17,266,W-240,b);
  font(10,0,fg);label(17,301,"Command-period requests cancellation. The cooperative deadline is 600 guest ticks.");
  familyFooter(W,H,absent?"Component absence test enabled.":"Only run trusted scripts. They use your guest permissions.",absent||error||resultTruncated?FamilyHoney:FamilySage);
}
static pascal OSErr active(long ref) {
  EventRecord ev;
  (void)ref;
  calls++;
  if (WaitNextEvent(keyDownMask | autoKeyMask, &ev, 1, NULL) &&
      (ev.modifiers & cmdKey) && (ev.message & charCodeMask) == '.') {
    reason = 1;
    return userCanceledErr;
  }
  if (TickCount() - began >= 600) {
    reason = 2;
    return userCanceledErr;
  }
  return 0;
}
static void textOf(AEDesc *d, char *out, size_t cap) {
  size_t n = d->dataHandle ? GetHandleSize(d->dataHandle) : 0;
  /* Preserve the source length: a clipped result must not look complete in
     an exported report. This bounds display only, not script allocation. */
  resultBytes = n;
  resultTruncated = n >= cap;
  if (n >= cap)
    n = cap - 1;
  if (n) {
    HLock(d->dataHandle);
    memcpy(out, *d->dataHandle, n);
    HUnlock(d->dataHandle);
  }
  out[n] = 0;
  for (size_t i = 0; i < n; i++)
    if (out[i] == '\r' || out[i] == '\n' || out[i] == '\t')
      out[i] = ' ';
}
/* A new selection invalidates the old run, even when the name is unchanged.
   Never export stale diagnostics under a newly selected file identity. */
static void selectScript(const FSSpec *file) {
  chosen = *file;
  selected = 1;
  completed = 0;
  memcpy(filename, chosen.name + 1, chosen.name[0]);
  filename[chosen.name[0]] = 0;
  result[0] = 0;
  resultBytes = 0;
  resultTruncated = 0;
  resultPage = 0;
  error = scriptError = 0;
  elapsed = calls = 0;
  reason = 0;
  strcpy(status, "Selected, not run. Press Command-R to execute.");
  refreshDeck();
}
static pascal OSErr openDocuments(const AppleEvent *event, AppleEvent *reply,
                                  long ref) {
  AEDesc list = {typeNull, NULL};
  int32_t count = 0, size = 0;
  AEKeyword key;
  DescType type;
  FSSpec file;
  (void)reply;
  (void)ref;
  OSErr e = AEGetParamDesc((AppleEvent *)event, keyDirectObject, typeAEList, &list);
  if (!e) e = AECountItems(&list, &count);
  /* One visible selection is the contract. Reject batches atomically rather
     than silently choosing the first script or executing dropped files. */
  if (!e && count != 1) e = paramErr;
  if (!e) e = AEGetNthPtr(&list, 1, typeFSS, &key, &type, &file,
                           sizeof file, &size);
  if (!e && (type != typeFSS || size != sizeof file)) e = paramErr;
  AEDisposeDesc(&list);
  if (!e) selectScript(&file);
  else {
    snprintf(status, sizeof status, "Open error %d; previous script retained.", e);
    refreshDeck();
  }
  return e;
}
static void choose(void) {
  LabOptions opts;
  LabReply reply;
  GrafPtr port;
  FSSpec file;
  memset(&opts, 0, sizeof opts);
  memset(&reply, 0, sizeof reply);
  OSErr e = NavGetDefaultDialogOptions(&opts.api);
  if (!e) {
    opts.api.dialogOptionFlags &= ~(1UL << 7);
    LabPString(opts.api.windowTitle, "Choose a compiled AppleScript");
    GetPort(&port);
    e = NavChooseFile(NULL, &reply.api, &opts.api, NULL, NULL, NULL, NULL,
                      NULL);
    SetPort(port);
    if (!e) {
      e = reply.api.validRecord ? LabSelection(&reply, &file) : userCanceledErr;
      NavDisposeReply(&reply.api);
    }
  }
  if (!e) {
    selectScript(&file);
  } else
    snprintf(status, sizeof status,
             "Choose error %d; previous script retained.", e);
  refreshDeck();
}
static OSErr loadBytes(AEDesc *data) {
  short f = FSpOpenResFile(&chosen, fsRdPerm);
  Handle h = NULL;
  OSErr e = 0;
  if (f != -1) {
    h = Get1Resource('scpt', 128);
    if (h) {
      Size n = GetHandleSize(h);
      if (n < 1 || n > 1048576)
        e = paramErr;
      else {
        HLock(h);
        e = AECreateDesc('scpt', *h, n, data);
        HUnlock(h);
      }
      ReleaseResource(h);
    }
    CloseResFile(f);
    if (h || e)
      return e;
  }
  short df;
  e = FSpOpenDF(&chosen, fsRdPerm, &df);
  if (e)
    return e;
  LONGINT n = 0;
  e = GetEOF(df, &n);
  if (!e && (n < 1 || n > 1048576))
    e = paramErr;
  h = !e ? NewHandle(n) : NULL;
  if (!e && !h)
    e = memFullErr;
  if (!e) {
    HLock(h);
    LONGINT actual = n;
    e = FSRead(df, &actual, *h);
    if (!e && actual != n)
      e = ioErr;
    if (!e)
      e = AECreateDesc('scpt', *h, n, data);
    HUnlock(h);
  }
  if (h)
    DisposeHandle(h);
  OSErr c = FSClose(df);
  return e ? e : c;
}
static void run(void) {
  if (!selected) {
    strcpy(status, "Choose a compiled script first.");
    refreshDeck();
    return;
  }
  completed = 0;
  runs++;
  resultAbsent = absent;
  ComponentInstance c = absent ? NULL : OpenDefaultComponent('osa ', 'ascr');
  long script = 0, value = 0;
  AEDesc data = {typeNull, NULL}, text = {typeNull, NULL};
  UniversalProcPtr cb = NULL;
  began = TickCount();
  calls = 0;
  reason = 0;
  scriptError = 0;
  result[0] = 0;
  resultBytes = 0;
  resultTruncated = 0;
  resultPage = 0;
  error = c ? 0 : -1;
  if (!c)
    strcpy(result,
           absent
               ? "Simulated absent component. No OSA execution attempted."
               : "AppleScript component unavailable. No execution attempted.");
  if (!error)
    error = loadBytes(&data);
  if (!error)
    error = OSALoad(c, &data, 0, &script);
  if (!error) {
    cb = NewRoutineDescriptor((ProcPtr)active, 0x000000E0,
                              GetCurrentArchitecture());
    if (!cb)
      error = memFullErr;
    else
      error = OSASetActiveProc(c, cb, 0);
  }
  if (!error) {
    strcpy(status,
           "Running. Command-period stops cooperative script execution.");
    refreshDeck();
    error = OSAExecute(c, script, 0, 0, &value);
  }
  if (!error)
    error = OSADisplay(c, value, typeChar, 0, &text);
  if (!error)
    textOf(&text, result, sizeof result);
  else if (c && error == -1753) {
    AEDesc number = {typeNull, NULL};
    if (!OSAScriptError(c, 'errn', typeSInt32, &number) && number.dataHandle &&
        GetHandleSize(number.dataHandle) == 4) {
      HLock(number.dataHandle);
      memcpy(&scriptError, *number.dataHandle, 4);
      HUnlock(number.dataHandle);
    }
    AEDisposeDesc(&number);
    if (!OSAScriptError(c, 'errs', typeChar, &text))
      textOf(&text, result, sizeof result);
  }
  /* Only errOSAScriptError has a valid script diagnostic. Other errors can
     expose a stale component message from an unrelated previous operation. */
  if (c && error && error != -1753)
    snprintf(result, sizeof result,
             "Compiled input or OSA operation refused (error %ld).", error);
  elapsed = TickCount() - began;
  completed = 1;
  if (c) {
    OSASetActiveProc(c, NULL, 0);
    if (value)
      OSADispose(c, value);
    if (script)
      OSADispose(c, script);
    CloseComponent(c);
  }
  if (cb)
    DisposeRoutineDescriptor(cb);
  AEDisposeDesc(&text);
  AEDisposeDesc(&data);
  snprintf(status, sizeof status,
           "OSA %ld / script %ld | %lu ticks | %lu callbacks | stop %d%s",
           error, scriptError, elapsed, calls, reason,
           absent ? " | simulated absence" :
           resultTruncated ? " | result clipped; see export" : "");
  refreshDeck();
}
static void examples(int workflow) {
  const char *names[] = {"Answer.scpt", "Failure.scpt", "Loop.scpt", "FolderReport.scpt", "LongResult.scpt", "FitResult.scpt", "EdgeResult.scpt", "PageResult.scpt", "TreeReport.scpt", "Investigation.scpt", "Rehearsal.scpt", "ViewCheck.scpt"};
  const char *sources[] = {
      "return 6 * 7", "error \"Deliberate ScriptDeck fixture\" number 1234",
      "repeat\rset x to 1 + 1\rend repeat",
      /* Ask at runtime so the report works with a relocated application and disk. */
      "set chosenFolder to choose folder with prompt \"Report folder contents\"\r"
      "tell application \"SheepShell\"\rset rows to folder report chosenFolder\r"
      "set dataTotal to 0\rset resourceTotal to 0\rset unknownTotal to 0\r"
      "repeat with r in rows\rif lengths known of r then\r"
      "set dataTotal to dataTotal + data bytes of r\r"
      "set resourceTotal to resourceTotal + resource bytes of r\r"
      "else\rset unknownTotal to unknownTotal + 1\rend if\rend repeat\rend tell\r"
      "return {count of rows, dataTotal, resourceTotal, unknownTotal}",
      "set answer to \"\"\rrepeat 1500 times\rset answer to answer & \"x\"\rend repeat\rreturn answer",
      "set answer to \"\"\rrepeat 1021 times\rset answer to answer & \"x\"\rend repeat\rreturn answer",
      "set answer to \"\"\rrepeat 1022 times\rset answer to answer & \"x\"\rend repeat\rreturn answer",
      "set answer to \"PAGE ONE \"\rrepeat 380 times\rset answer to answer & \"a\"\rend repeat\rset answer to answer & \" PAGE TWO \"\rrepeat 380 times\rset answer to answer & \"b\"\rend repeat\rreturn answer & \" PAGE THREE END\"",
      "set targetFolder to choose folder with prompt \"Report recursive disk use\"\r"
      "tell application \"SheepShell\"\rreturn tree report targetFolder\rend tell",
      "set targetFolder to choose folder with prompt \"Measure this folder\"\r"
      "set oldFile to choose file with prompt \"Compare with this snapshot\"\r"
      "tell application \"SheepDisk\"\r"
      "set scanText to scan tree targetFolder\r"
      "set changeText to compare baseline oldFile\r"
      "set bigName to reveal biggest\rend tell\r"
      "return {scanText, changeText, bigName}",
      "set schedule to \"Rehearsal / 30 second intervals  \"\r"
      "repeat with cue from 1 to 24\r"
      "set schedule to schedule & \"Cue \" & (cue as text) & \" at \" & (((cue - 1) * 30) as text) & \" seconds  \"\r"
      "end repeat\rreturn schedule",
      "tell application \"SheepMonitor\"\rset sampleText to monitor status\rend tell\r"
      "tell application \"SheepCommander\"\rset paneText to pane status\rend tell\r"
      "return sampleText & return & paneText"};
  ComponentInstance c = OpenDefaultComponent('osa ', 'ascr');
  OSErr e = c ? 0 : -1;
  /* The updater rotates the entire application folder. Resolve Documents
     on each request so a relocated Documents folder is respected. The
     pinned Multiversal headers omit kOnSystemDisk and kDocumentsFolderType. */
  Folder workspace = {0};
  short vol;
  LONGINT dir;
  if (!e) e = FindFolder(-32768, 'docs', true, &vol, &dir);
  if (!e) e = childFolder((Folder){vol, dir}, "ScriptDeck", 1, &workspace);
  if (e && c) {
    CloseComponent(c);
    snprintf(status, sizeof status, "Cannot open Documents:ScriptDeck (error %d).", e);
    refreshDeck();
    return;
  }
  for (int i = 0; !e && i < 12; i++) {
    if ((i==3?1:i==8?2:i==9?3:i==10?4:i==11?5:0)!=workflow) continue;
    AEDesc src = {typeNull, NULL}, data = {typeNull, NULL};
    long id = 0;
    FSSpec file;
    Str255 name;
    LabPString(name, names[i]);
    e = FSMakeFSSpec(workspace.vol, workspace.id, name, &file);
    if (e == fnfErr)
      e = 0;
    else if (!e)
      e = dupFNErr;
    if (!e)
      e = AECreateDesc(typeChar, sources[i], strlen(sources[i]), &src);
    if (!e)
      e = OSACompile(c, &src, 0, &id);
    if (!e)
      e = OSAStore(c, id, 'scpt', 0, &data);
    if (!e)
      e = FSpCreate(&file, 'ScD1', 'scpt', smSystemScript);
    if (!e) {
      short f;
      e = FSpOpenDF(&file, fsWrPerm, &f);
      if (!e) {
        LONGINT n = GetHandleSize(data.dataHandle), want = n;
        HLock(data.dataHandle);
        e = FSWrite(f, &n, *data.dataHandle);
        HUnlock(data.dataHandle);
        if (!e && n != want)
          e = ioErr;
        OSErr ce = FSClose(f);
        if (!e)
          e = ce;
      }
      if (e) FSpDelete(&file);
      else if(workflow==4||workflow==5)selectScript(&file);
    }
    if (id)
      OSADispose(c, id);
    AEDisposeDesc(&src);
    AEDisposeDesc(&data);
  }
  if (c)
    CloseComponent(c);
  const char *what = workflow==5 ? "ViewCheck.scpt" : workflow==4 ? "Rehearsal.scpt" : workflow==3 ? "Investigation.scpt" : workflow==2 ? "TreeReport.scpt" : workflow ? "FolderReport.scpt" : "seven examples";
  if(e==dupFNErr)
    strcpy(status, "Existing script preserved. Choose it in Documents:ScriptDeck.");
  else if(e)
    snprintf(status, sizeof status, "Could not create %s (error %d).", what,e);
  else if(workflow==5)
    strcpy(status,"Created Documents:ScriptDeck:ViewCheck.scpt. Run reads Monitor and Commander.");
  else if(workflow==4)
    strcpy(status,"Created Documents:ScriptDeck:Rehearsal.scpt. Press Run to calculate.");
  else
    snprintf(status, sizeof status, "Created %s in Documents:ScriptDeck.", what);
  refreshDeck();
}
static void command(int id) {
  /* Paging is bounded by the retained text, never the unretained descriptor.
     Browsing cannot execute a script or change the completed export. */
  if (id == 6 || id == 7) {
    size_t n = strlen(result);
    if (id == 6 && resultPage) resultPage--;
    if (id == 7 && pageStart(resultPage+1) < n) resultPage++;
    refreshDeck();
  }
  if (id == 1)
    choose();
  if (id == 2)
    run();
  if (id == 3) {
    if (!completed) {
      strcpy(status, "No result for this selection. Run before saving.");
      refreshDeck();
      return;
    }
    char b[1600];
    snprintf(b, sizeof b,
             "ScriptDeck "
             "v2\rrun=%lu\rfile=%s\rvolume=%d\rparent=%ld\rerror=%ld\rscript_error=%ld\rticks=%lu\rcallbacks=%"
             "lu\rstop=%d\rsimulated_absence=%d\rresult_bytes=%lu\rresult_truncated=%d\rresult=%s\r",
             runs, filename, chosen.vRefNum, (long)chosen.parID, error, scriptError, elapsed, calls, reason, resultAbsent, resultBytes, resultTruncated,
             result);
    OSErr e = LabSaveText("ScriptResult", b);
    if(!e)strcpy(status,"Result saved.");
    else if(e==userCanceledErr)strcpy(status,"Save canceled. Result retained.");
    else snprintf(status,sizeof status,"Could not save result (%d).",e);
    refreshDeck();
  }
  if (id == 12) examples(5);
  if (id == 11) examples(4);
  if (id == 4)
    examples(0);
  if (id == 8) examples(1);
  if (id == 9) examples(2);
  if (id == 10) examples(3);
  if (id == 5) {
    absent = !absent;
    snprintf(status, sizeof status,
             "Simulated component absence %s. Run remains explicit.",
             absent ? "ON" : "OFF");
    refreshDeck();
  }
}
int main(void) {
  const LabItem menu[] = {{"Choose compiled script...", 'O', 1},
                          {"Run selected script", 'R', 2},
                          {"Save Result...", 'S', 3},
                          {"Create Monitor and Commander check", 'V', 12},
                          {"Create rehearsal sample", 'N', 11},
                          {"Create examples", 'E', 4},
                          {"Create investigation", 'I', 10},
                          {"Create tree report", 'T', 9},
                          {"Create folder report", 'F', 8},
                          {"Simulate missing component", 'M', 5},
                          {"Previous result page", '[', 6},
                          {"Next result page", ']', 7},
                          {"Quit", 'Q', LabQuit},
                          {NULL, 0, 0}};
  if (!LabBeginSized("ScriptDeck",&W,&H,624,358,menu))return 1;
  if(!LabButton(1,"Choose...",W-449,12,100)||
     !LabButton(11,"New Sample",W-341,12,111)||
     !LabButton(2,"Run",W-222,12,72)||
     !LabButton(3,"Save Result...",W-142,12,126)||
     !LabButton(6,"Previous",W-218,250,98)||
     !LabButton(7,"Next",W-111,250,95))return 1;
  refreshDeck();
  openHandler = NewAEEventHandlerUPP(openDocuments);
  if (!openHandler || AEInstallEventHandler(kCoreEventClass, kAEOpenDocuments,
                                            openHandler, 0, false))
    strcpy(status, "Document opening unavailable; use Choose.");
  LabRun((LabActions){draw, command, NULL, NULL, NULL});
  if (openHandler) {
    AERemoveEventHandler(kCoreEventClass, kAEOpenDocuments, openHandler, false);
    DisposeAEEventHandlerUPP(openHandler);
  }
  return 0;
}

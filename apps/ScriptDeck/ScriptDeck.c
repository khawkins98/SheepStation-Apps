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
extern pascal OSErr CloseComponent(ComponentInstance);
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
#include "Workspace.h"
static pascal OSErr active(long ref) {
  EventRecord ev;
  (void)ref;
  history.rows[0].calls++;
  if (WaitNextEvent(keyDownMask | autoKeyMask, &ev, 1, NULL) &&
      (ev.modifiers & cmdKey) && (ev.message & charCodeMask) == '.') {
    history.rows[0].reason = 1;
    return userCanceledErr;
  }
  if (TickCount() - began >= 600) {
    history.rows[0].reason = 2;
    return userCanceledErr;
  }
  return 0;
}
static void textOf(AEDesc *d, char *out, size_t cap) {
  size_t n = d->dataHandle ? GetHandleSize(d->dataHandle) : 0;
  /* Preserve the source length: a clipped result must not look complete in
     an exported report. This bounds display only, not script allocation. */
  history.rows[0].bytes = n;
  history.rows[0].truncated = n >= cap;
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
  if (!e && (!file.name[0] || file.name[0] >= sizeof file.name)) e = paramErr;
  if (!e) return selectScript(&file) ? noErr : paramErr;
  else {
    snprintf(status, sizeof status, "Open error %d; previous script retained.", e);
    refreshDeck();
  }
  return e;
}
static pascal OSErr takeSource(const AppleEvent *event, AppleEvent *reply, long ref) {
  (void)reply; (void)ref;
  FSSpec file;
  Review proposed;
  if (siblingFile(event, &file) || !file.name[0] ||
      !readSourceText(&file, &proposed, candidateText)) return paramErr;
  char requested[64], actual[65];
  DescType type;
  Size length;
  sourceRevision(candidateText,actual);
  if (AEGetParamPtr((AppleEvent *)event,'pick',typeChar,&type,(Ptr)requested,64,&length) ||
      length != 64 || memcmp(requested,actual,64)) return paramErr;
  int index = remember(&file);
  strcpy(sent[index].revision,actual);
  strcpy(source,candidateText);
  reviewed = proposed;
  ready = 1;
  showTarget(index);
  return noErr;
}
#include "Dictionary.h"
static void choose(int dictionary) {
  LabOptions opts;
  LabReply reply;
  GrafPtr port;
  FSSpec file;
  memset(&opts, 0, sizeof opts);
  memset(&reply, 0, sizeof reply);
  OSErr e = NavGetDefaultDialogOptions(&opts.api);
  if (!e) {
    opts.api.dialogOptionFlags &= ~(1UL << 7);
    LabPString(opts.api.windowTitle, dictionary ? "Read a trusted application dictionary" : "Choose a compiled AppleScript");
    GetPort(&port);
    e = NavChooseFile(NULL, &reply.api, &opts.api, NULL, NULL, NULL, NULL,
                      NULL);
    SetPort(port);
    if (!e) {
      e = reply.api.validRecord ? LabSelection(&reply, &file) : userCanceledErr;
      NavDisposeReply(&reply.api);
    }
  }
  if (!e && (!file.name[0] || file.name[0]>=sizeof file.name)) e=paramErr;
  if (dictionary) {
    if (!e) loadDictionary(&file);
    else if (e!=userCanceledErr) strcpy(status,"Cannot choose a dictionary. Previous selection retained.");
  } else if (!e) {
    selectScript(&file);
  } else
    snprintf(status, sizeof status,
             "Choose error %d; previous script retained.", e);
  refreshDeck();
}
static OSErr loadBytes(FSSpec chosen, AEDesc *data) {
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
  if (target < 0) {
    strcpy(status, "Choose a compiled script first.");
    refreshDeck();
    return;
  }
  FSSpec chosen = library[target];
  /* Detect ordinary changes since selection. Catalog metadata cannot
     authenticate a script or prevent a concurrent replacement. */
  Review now;
  int fromEditor = sent[target].revision[0];
  if (!ready || (fromEditor ? (!readSourceText(&chosen,&now,candidateText) ||
      strcmp(source,candidateText)) : !reviewFile(&chosen,&now)) || now.node != reviewed.node ||
      now.modified != reviewed.modified || now.data != reviewed.data ||
      now.resource != reviewed.resource) {
    ready = 0;
    strcpy(status,fromEditor ? resend : "File changed or unavailable. Select it again before running.");
    refreshDeck();
    return;
  }
  char filename[64];
  nameOf(&chosen, filename);
  Report *r = beginReport(&history, filename, chosen.vRefNum, chosen.parID, absent);
  ComponentInstance c = absent ? NULL : OpenDefaultComponent('osa ', 'ascr');
  long script = 0, value = 0;
  AEDesc data = {typeNull, NULL}, text = {typeNull, NULL};
  UniversalProcPtr cb = NULL;
  began = TickCount();
  r->error = c ? 0 : -1;
  if (!c)
    strcpy(r->text,
           absent
               ? "Simulated absent component. No OSA execution attempted."
               : "AppleScript component unavailable. No execution attempted.");
  if (!r->error)
    r->error = fromEditor ? AECreateDesc(typeChar,source,strlen(source),&data) :
                            loadBytes(chosen, &data);
  if (!r->error)
    r->error = fromEditor ? OSACompile(c, &data, 0, &script) : OSALoad(c, &data, 0, &script);
  if (!r->error) {
    cb = NewRoutineDescriptor((ProcPtr)active, 0x000000E0,
                              GetCurrentArchitecture());
    if (!cb)
      r->error = memFullErr;
    else
      r->error = OSASetActiveProc(c, cb, 0);
  }
  if (!r->error) {
    strcpy(status,
           "Running. Command-period stops cooperative script execution.");
    refreshDeck();
    r->error = OSAExecute(c, script, 0, 0, &value);
  }
  if (!r->error)
    r->error = OSADisplay(c, value, typeChar, 0, &text);
  if (!r->error)
    textOf(&text, r->text, sizeof r->text);
  else if (c && r->error == -1753) {
    if (fromEditor) {
      r->line = diagnosticLine(c);
      sourceRevision(source,r->revision);
    }
    AEDesc number = {typeNull, NULL};
    if (!OSAScriptError(c, 'errn', typeSInt32, &number) && number.dataHandle &&
        GetHandleSize(number.dataHandle) == 4) {
      HLock(number.dataHandle);
      memcpy(&r->scriptError, *number.dataHandle, 4);
      HUnlock(number.dataHandle);
    }
    AEDisposeDesc(&number);
    if (!OSAScriptError(c, 'errs', typeChar, &text))
      textOf(&text, r->text, sizeof r->text);
  }
  /* Only errOSAScriptError has a valid script diagnostic. Other errors can
     expose a stale component message from an unrelated previous operation. */
  if (c && r->error && r->error != -1753)
    snprintf(r->text, sizeof r->text,
             "Compiled input or OSA operation refused (error %ld).", r->error);
  r->elapsed = TickCount() - began;
  history.view = r;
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
           r->error, r->scriptError, r->elapsed, r->calls, r->reason,
           absent ? " | simulated absence" :
           r->truncated ? " | result truncated" : "");
  if (r->line) snprintf(status,sizeof status,"Error on line %u. Command-L selects it in SheepEdit.",r->line);
  refreshDeck();
}
static void examples(int workflow) {
  int selectionFailed = 0;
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
      else if (workflow == 4 || workflow == 5) {
        /* Creation can succeed even when the catalog review fails. Never
           invite Run on the previous target after creating a sample. */
        selectionFailed = !selectScript(&file) || !ready;
        if (selectionFailed) ready = 0;
      }
      else sent[remember(&file)].revision[0] = 0;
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
  else if(selectionFailed)
    snprintf(status,sizeof status,"Created %s. Run disabled. Choose the script again to review it.",what);
  else if(workflow==5)
    strcpy(status,"Created Documents:ScriptDeck:ViewCheck.scpt. Run reads Monitor and Commander.");
  else if(workflow==4)
    strcpy(status,"Created Documents:ScriptDeck:Rehearsal.scpt. Press Run to calculate.");
  else
    snprintf(status, sizeof status, "Created %s in Documents:ScriptDeck.", what);
  refreshDeck();
}
static void command(int id) {
  Report *r = history.view;
  if (id == 16 && r && r->line) {
    FSSpec file = {0};
    file.vRefNum = r->volume;
    file.parID = r->parent;
    file.name[0] = strlen(r->name);
    memcpy(file.name+1, r->name, file.name[0]);
    char line[80];
    snprintf(line,sizeof line,"%s%u",r->revision,r->line);
    if (sendSiblingPick("SheepEdit",'ShE1','line',&file,line))
      strcpy(status,"Open the matching source in SheepEdit or send the edited file again.");
    refreshDeck();
    return;
  }
  if (canCopy(id)) {
    OSErr e = ZeroScrap();
    if (!e) e = PutScrap(strlen(r->text),'TEXT',r->text);
    if (e) strcpy(status,"Could not copy. Try Save Result.");
    else snprintf(status,sizeof status,r->truncated ?
                  "Copied only the first 1023 bytes of run #%lu." :
                  "Copied text from all pages of run #%lu.",r->serial);
    refreshDeck();
  }
  if (id == shelfScroll) {
    first = LabValue(shelfScroll);
    refreshDeck();
  }
  if (r && (id == 6 || id == 7)) {
    if (id == 6 && r->page) r->page--;
    if (id == 7 && pageStart(r, r->page + 1) < strlen(r->text)) r->page++;
    refreshDeck();
  }
  if (id == 1)
    choose(0);
  if (id == 15) choose(1);
  if (id == 2)
    run();
  if (id == 3) {
    if (!r) {
      strcpy(status, "No result for this selection. Run before saving.");
      refreshDeck();
      return;
    }
    char b[1600];
    snprintf(b, sizeof b,
             "ScriptDeck "
             "v2\rrun=%lu\rfile=%s\rvolume=%d\rparent=%ld\rerror=%ld\rscript_error=%ld\rticks=%lu\rcallbacks=%"
             "lu\rstop=%d\rsimulated_absence=%d\rresult_bytes=%lu\rresult_truncated=%d\rresult=%s\r",
             r->serial, r->name, r->volume, r->parent, r->error, r->scriptError,
             r->elapsed, r->calls, r->reason, r->simulated, r->bytes, r->truncated,
             r->text);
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
                          {"Read Dictionary...", 'D', 15},
                          {"Run selected script", 'R', 2},
                          {"Show Error in SheepEdit", 'L', 16},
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
  const LabItem edit[] = {{"Copy Result",'C',copyResult},{NULL,0,0}};
  if (!LabBeginSized("ScriptDeck",&W,&H,624,390,menu) || !LabEditCommands(edit,canCopy))return 1;
  if(!LabButton(1,"Choose...",W-449,12,100)||
     !LabButton(11,"New Sample",W-341,12,111)||
     !LabButton(2,"Run",W-222,12,72)||
     !LabButton(3,"Save Result...",W-142,12,126)||
     !LabScroll(shelfScroll,192,73,162,visibleScripts)||
     !LabButton(copyResult,"Copy Result",W-321,327,112)||
     !LabButton(6,"Previous",W-201,327,95)||
     !LabButton(7,"Next",W-98,327,82))return 1;
  refreshDeck();
  AEEventHandlerUPP src = NewAEEventHandlerUPP(takeSource);
  if (src && AEInstallEventHandler('ScD1','srcF',src,0,false)) {
    DisposeAEEventHandlerUPP(src);
    src = NULL;
  }
  openHandler = NewAEEventHandlerUPP(openDocuments);
  if (!openHandler || AEInstallEventHandler(kCoreEventClass, kAEOpenDocuments,
                                            openHandler, 0, false))
    strcpy(status, "Document opening unavailable; use Choose.");
  LabRun((LabActions){draw, command, click, key, preparePalette});
  if (src && !AERemoveEventHandler('ScD1','srcF',src,false)) DisposeAEEventHandlerUPP(src);
  if (openHandler) {
    AERemoveEventHandler(kCoreEventClass, kAEOpenDocuments, openHandler, false);
    DisposeAEEventHandlerUPP(openHandler);
  }
  return 0;
}

#pragma once
#include "Session.h"

enum { shelfLimit = 16, visibleScripts = 8, shelfScroll = 13, copyResult = 14 };
static FSSpec library[shelfLimit];
static int libraryCount, first, target = -1;
static History history;
static int absent;
static AEEventHandlerUPP openHandler;
static char status[180] = "Choose a compiled script or create a sample. Only run scripts you trust.";
static unsigned long began;
static short W = 624, H = 390;

static void nameOf(const FSSpec *file, char *name) {
  memcpy(name, file->name + 1, file->name[0]);
  name[file->name[0]] = 0;
}

static int canCopy(int id) {
  return id == copyResult && history.view && history.view->text[0];
}

/* Cache only value fields. A catalog parameter block contains caller pointers. */
typedef struct { long node, modified, data, resource; } Review;
#include "Source.h"
static Review reviewed;
static int ready;
static char folder[256];

static int reviewFile(FSSpec *file, Review *out) {
  CInfoPBRec pb;
  if (fileInfo(file,&pb) || is_directory(&pb)) return 0;
  /* A saved text report can sit beside its source. Exclude plain text
     without a resource fork, while allowing resource-based scripts and
     compiled data files whose Finder type was lost in transit. */
  if (pb.hFileInfo.ioFlFndrInfo.fdType == 'TEXT' && !pb.hFileInfo.ioFlRLgLen)
    return 0;
  *out = (Review){pb.hFileInfo.ioDirID, pb.hFileInfo.ioFlMdDat,
                  pb.hFileInfo.ioFlLgLen, pb.hFileInfo.ioFlRLgLen};
  return 1;
}

static void refreshDeck(void) {
  Report *r = history.view;
  LabEnable(2, ready);
  LabEnable(16, r && r->line);
  LabEnable(copyResult, canCopy(copyResult));
  LabEnable(3, r != NULL);
  LabEnable(6, r && r->page);
  LabEnable(7, r && pageStart(r, r->page + 1) < strlen(r->text));
  LabRange(shelfScroll, first, libraryCount > visibleScripts ?
           libraryCount - visibleScripts : 0);
  LabEnable(shelfScroll, libraryCount > visibleScripts);
  LabRefresh();
}

static void showTarget(int index) {
  target = index;
  if (target < first) first = target;
  if (target >= first + visibleScripts) first = target - visibleScripts + 1;
  history.view = NULL;
  FSSpec *file = &library[index];
  Str255 parent;
  CInfoPBRec pb;
  if (!catalog(file->vRefNum,file->parID,parent,-1,&pb))
    snprintf(folder,sizeof folder,"%.*s",parent[0],(char *)parent+1);
  else snprintf(folder,sizeof folder,"Folder ID %ld",(long)file->parID);
  strcpy(status, ready ? "Check the script before running. It can change files and control other apps."
                       : sent[index].revision[0] ? resend : "File unavailable. Select it again after restoring it.");
  refreshDeck();
}

static void arm(int index) {
  FSSpec *file = &library[index];
  ready = sent[index].revision[0] ? readSourceText(file,&reviewed,source) &&
                                    matchesSource(&sent[index],source) : reviewFile(file,&reviewed);
  showTarget(index);
}

/* Keep a busy session bounded. Adding examples cannot evict the Run script.
   Script references are locations, not cached or trusted executable bytes. */
static int remember(const FSSpec *file) {
  for (int i = 0; i < libraryCount; i++) {
    FSSpec *f = &library[i];
    if (f->vRefNum == file->vRefNum && f->parID == file->parID &&
        !memcmp(f->name, file->name, 1 + file->name[0])) return i;
  }
  if (libraryCount == shelfLimit) {
    int remove = target == 0 ? 1 : 0;
    libraryCount--;
    memmove(library + remove, library + remove + 1,
            (libraryCount - remove) * sizeof(FSSpec));
    memmove(sent + remove, sent + remove + 1, (libraryCount - remove) * sizeof *sent);
    if (target > remove) target--;
  }
  library[libraryCount] = *file;
  sent[libraryCount].revision[0] = 0;
  return libraryCount++;
}
static int selectScript(FSSpec *file) {
  Review candidate;
  if (!reviewFile(file, &candidate)) {
    strcpy(status, "Choose an available compiled script. Selection unchanged.");
    refreshDeck();
    return 0;
  }
  int index = remember(file);
  sent[index].revision[0] = 0;
  arm(index);
  return 1;
}

static void inspect(int index) {
  if (index < 0 || index >= history.count) return;
  history.view = history.rows + index;
  snprintf(status, sizeof status,
           "Copy and Save use run #%lu. Run uses the script selected above.",
           history.view->serial);
  refreshDeck();
}

static void click(Point p) {
  if (p.h < 11 || p.h >= 208) return;
  if (p.v >= 74 && p.v < 234 && p.h < 192) {
    int index = first + (p.v - 74) / 20;
    if (index < libraryCount) arm(index);
  }
  if (p.v >= 264 && p.v < 354) inspect((p.v - 264) / 18);
}
static void key(int c) {
  int index = history.view ? (int)(history.view - history.rows) : -1;
  if (c == 30 && target > 0) arm(target - 1);
  if (c == 31 && target + 1 < libraryCount) arm(target + 1);
  if (c == 28) inspect(index + 1);
  if (c == 29) inspect(index - 1);
}

static const char *outcome(const Report *r) {
  if (r->simulated) return "Test";
  if (r->reason == 1) return "Stop";
  if (r->reason == 2) return "Limit";
  if (r->error) return "Error";
  return r->truncated ? "Short" : "OK";
}

static void drawLists(void) {
  char b[100];
  bevel(10,52,199,22,platinum,0);
  font(10,bold,ink);
  label(18,67,"Script Library");
  snprintf(b,sizeof b,"%d of %d",libraryCount,shelfLimit);
  label(131,67,b);
  bevel(10,73,183,162,paper,1);
  if (!libraryCount) {
    font(10,0,muted);
    label(20,96,"This session is empty.");
    label(20,119,"Choose a file or use");
    label(20,134,"File > Create examples.");
  }
  for (int i = first; i < libraryCount && i < first + visibleScripts; i++) {
    int y = 74 + (i-first)*20;
    int active = i == target;
    boxFill(11,y,181,20,active ? FamilySky : i%2 ? FamilyMist : paper);
    font(10,0,active ? paper : muted);
    number(32,y+14,i+1);
    nameOf(&library[i],b);
    font(10,active ? bold : 0,active ? paper : ink);
    clipped(40,y+14,146,b);
  }
  bevel(10,242,199,22,platinum,0);
  font(10,bold,ink);
  label(18,257,"Run History");
  font(10,0,muted);
  label(141,257,"Last five");
  bevel(10,263,199,92,paper,1);
  if (!history.count) label(19,283,"No runs this session.");
  for (int i = 0; i < history.count; i++) {
    Report *r = history.rows + i;
    int y = 264 + i*18, active = history.view == r;
    boxFill(11,y,197,18,active ? FamilyNight : i%2 ? FamilyMist : paper);
    font(10,0,active ? paper : ink);
    snprintf(b,sizeof b,"#%lu",r->serial);
    clipped(16,y+13,36,b);
    clipped(54,y+13,102,r->name);
    font(10,bold,active ? FamilyMint : r->error ? FamilyRust : FamilySage);
    label(163,y+13,outcome(r));
  }
}

static void draw(void) {
  Report *r = history.view;
  char b[320];
  unsigned long fg = LabText();
  boxFill(0,0,W,H,LabSurface());
  familyBar(W,171,"ScriptDeck",absent ? "Absence test ON" : "AppleScript");
  drawLists();
  font(10,bold,fg);
  label(222,66,"Run script");
  font(12,bold,fg);
  if (target >= 0) {
    FSSpec *f = &library[target];
    nameOf(f,b);
    clipped(299,66,310,b);
    if (ready)
      snprintf(b,sizeof b,"Folder     %s",folder);
    else if (sent[target].revision[0]) strcpy(b,"Run is disabled. Send the source again from SheepEdit.");
    else strcpy(b,"Run is disabled. Choose a script to review it.");
  } else {
    label(299,66,"None selected");
    strcpy(b,libraryCount?"Use Up and Down to select a script in the library."
                         :"Choose a compiled script or create a rehearsal schedule.");
  }
  font(10,0,fg);
  clipped(222,85,388,b);
  if (ready) {
    snprintf(b,sizeof b,"Data %ld bytes     Resource %ld bytes",reviewed.data,reviewed.resource);
    clipped(222,102,388,b);
  }
  bevel(219,113,395,205,FamilyNight,1);
  font(10,bold,r && r->error ? FamilyHoney : FamilyMint);
  if (!r) {
    label(231,134,target < 0 ? "Getting started" : "Before you run");
    font(12,0,paper);
    const char *hint = "Start with New Sample.";
    if (target >= 0) {
      if (sent[target].revision[0])
        hint = ready ? "Command-R compiles and runs this source." : "Use Command-T in SheepEdit.";
      else
        hint = ready ? "Command-R runs the selected script." : "Select the script again.";
    }
    label(231,168,hint);
    font(10,0,paper);
    label(231,193,target < 0 ? "New Sample creates a 24-cue rehearsal schedule." : "Scripts can change files and control other applications.");
    label(231,211,"Command-period requests Stop. Cooperative limit: 600 ticks.");
    label(231,248,"Click a previous run to inspect its saved text here.");
    label(231,266,"Left and Right browse older and newer results.");
    label(231,296,"History lasts until you quit.");
  } else {
    snprintf(b,sizeof b,"%s  #%lu     %s",r->error ? "Diagnostic" : "Result",r->serial,r->name);
    clipped(231,133,369,b);
    font(10,0,FamilyBlue);
    snprintf(b,sizeof b,"Copy and Save use #%lu      %lu ticks      %lu callbacks",
             r->serial,r->elapsed,r->calls);
    clipped(231,150,369,b);
    boxFill(231,158,369,1,FamilyGrid);
    font(10,0,paper);
    TextFont(4);
    size_t off = pageStart(r,r->page), n = strlen(r->text);
    if (!n) label(231,177,"No text returned.");
    for (int i = 0; i < linesPerPage && off < n; i++) {
      size_t end = lineEnd(r->text,off,n);
      MoveTo(231,177+i*16);
      DrawText(r->text,off,end-off);
      off = end;
    }
    boxFill(231,268,369,1,FamilyGrid);
    font(10,0,r->error ? FamilyHoney : FamilyMint);
    snprintf(b,sizeof b,"OSA %ld     Script %ld     %s",r->error,r->scriptError,
             r->reason == 1 ? "Stop requested" : r->reason == 2 ? "Time limit" :
             r->simulated ? "Simulated absence" : "No stop requested");
    clipped(231,286,369,b);
    font(10,0,r->truncated ? FamilyHoney : paper);
    if (r->truncated) snprintf(b,sizeof b,"Truncated. First 1023 of %lu bytes retained.",r->bytes);
    else snprintf(b,sizeof b,"%lu bytes retained",(unsigned long)n);
    label(231,303,b);
    unsigned pages = 1;
    while (pageStart(r,pages) < n) pages++;
    font(10,bold,fg);
    snprintf(b,sizeof b,"Page %u/%u",r->page+1,pages);
    label(222,345,b);
  }
  familyRule(0,362,W);
  font(10,0,fg);
  clipped(12,380,W-24,status);
}

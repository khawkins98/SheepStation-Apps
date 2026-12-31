#pragma once
#include "Handoff.h"
#include "SourceText.h"

/* Only an explicit SheepEdit handoff can add source to the library.
   Preserve Choose and Finder's compiled-script contract. */
#include "SourceShelf.h"
static SourceSlot sent[shelfLimit];
static const char resend[] = "Source changed or unavailable. Review in SheepEdit and send again with Command-T.";
static char source[DocCap+1], candidateText[DocCap+1];
static int readSourceText(FSSpec *file, Review *out, char *bytes) {
  CInfoPBRec pb;
  if (fileInfo(file, &pb) || is_directory(&pb)) return 0;
  OSType type = pb.hFileInfo.ioFlFndrInfo.fdType;
  LONGINT n = pb.hFileInfo.ioFlLgLen;
  if ((type != 'TEXT' && type != '????' && type) || n < 1 || n > DocCap ||
      pb.hFileInfo.ioFlRLgLen || (pb.hFileInfo.ioFlFndrInfo.fdFlags & 0x8000)) return 0;
  short ref = 0;
  OSErr e = FSpOpenDF(file, fsRdPerm, &ref);
  if (!e) e = readExact(ref, bytes, n);
  if (closeRef(&ref, e)) return 0;
  n = normalizeText(bytes, n);
  if (n <= 0 || returnsIn(bytes, n) >= RowCap) return 0;
  *out = (Review){pb.hFileInfo.ioDirID, pb.hFileInfo.ioFlMdDat, pb.hFileInfo.ioFlLgLen, 0};
  return 1;
}

static int diagnosticLine(ComponentInstance c) {
  AEDesc range = {typeNull, NULL};
  if (OSAScriptError(c, 'erng', typeAERecord, &range)) return 0;
  LONGINT pos = 0, len = 0;
  DescType type;
  AEKeyword key;
  OSErr e = AEGetNthPtr(&range, 1, typeSInt32, &key, &type, (Ptr)&pos, sizeof pos, &len);
  if (!e && key != 'srcs') {
    e = AEGetNthPtr(&range, 2, typeSInt32, &key, &type, (Ptr)&pos, sizeof pos, &len);
    if (!e && key != 'srcs') e = paramErr;
  }
  AEDisposeDesc(&range);
  if (e || len != 4 || pos < 0 || (size_t)pos > strlen(source)) return 0;
  return returnsIn(source, pos)+1;
}

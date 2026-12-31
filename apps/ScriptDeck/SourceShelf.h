#pragma once
#include "../../kit/SheepKit/SourceRevision.h"

/* A compiled script has no source revision. Only a new handoff can
   approve changed text, even after switching away and back. */
typedef struct { char revision[65]; } SourceSlot;
static int matchesSource(const SourceSlot *slot, const char *text) {
  char actual[65];
  sourceRevision(text,actual);
  return !strcmp(slot->revision,actual);
}

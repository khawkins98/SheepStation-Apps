#pragma once
#include <string.h>

/* A report owns its identity. Browsing history never substitutes the current
   script, even when two directories contain scripts with the same name. */
enum { historyLimit = 5, linesPerPage = 6, columns = 55 };
typedef struct {
  char name[64], text[1024];
  short volume;
  long parent, error, scriptError;
  unsigned long serial, bytes, elapsed, calls;
  int simulated, truncated, reason;
  unsigned page, line;
  char revision[65];
} Report;
typedef struct {
  Report rows[historyLimit];
  int count;
  Report *view;
} History;

static Report *beginReport(History *h, const char *name, short volume,
                           long parent, int simulated) {
  unsigned long serial = h->rows[0].serial + 1;
  if (h->count < historyLimit) h->count++;
  memmove(h->rows + 1, h->rows, (h->count - 1) * sizeof(Report));
  h->view = NULL;
  Report *r = h->rows;
  *r = (Report){0};
  r->serial = serial;
  strcpy(r->name, name);
  r->volume = volume;
  r->parent = parent;
  r->simulated = simulated;
  return r;
}

/* MacRoman, one byte per cell. Prefer field boundaries over word breaks.
   Only the display wraps. The exported text has no synthetic line breaks. */
static size_t lineEnd(const char *text, size_t off, size_t n) {
  size_t end = off + columns;
  if (end >= n) return n;
  for (size_t i = end; i > off + 35; i--)
    if (text[i-1] == ' ' && text[i-2] == ' ') return i;
  for (size_t i = end; i > off + 35; i--)
    if (text[i-1] == ' ') return i;
  return end;
}
static size_t pageStart(const Report *r, unsigned page) {
  size_t n = strlen(r->text), off = 0;
  for (unsigned i = 0; i < page * linesPerPage && off < n; i++)
    off = lineEnd(r->text, off, n);
  return off;
}

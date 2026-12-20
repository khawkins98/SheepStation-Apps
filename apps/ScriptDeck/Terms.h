#pragma once
#include <stddef.h>
#include <string.h>

/* English v1 event prefix emitted by the family Rez generators. Do not
   infer verbs from class names or parse beyond the command table. */
enum { termLimit=32 };
typedef struct {
  char name[64], description[128], event[9], reply[5], direct[5], argument[64];
  unsigned flags;
} Term;
typedef struct { char title[64]; unsigned count; Term terms[termLimit]; } Dictionary;
typedef struct { const unsigned char *p; size_t length,pos; int bad; } Reader;

static unsigned readWord(Reader *r) {
  if (r->length-r->pos<2) {r->bad=1;return 0;}
  unsigned value=r->p[r->pos]*256u+r->p[r->pos+1];
  r->pos+=2;
  return value;
}
static void takeText(Reader *r,char *out,size_t cap,size_t n) {
  if (n>r->length-r->pos || (out && n>=cap)) {r->bad=1;return;}
  if (out) {
    for (size_t i=0;i<n;i++) {
      unsigned char c=r->p[r->pos+i];
      if (c<32 || c==127) {r->bad=1;return;}
      out[i]=(char)c;
    }
    out[n]=0;
  }
  r->pos+=n;
}
static void takeString(Reader *r,char *out,size_t cap) {
  if (r->pos==r->length) {r->bad=1;return;}
  unsigned n=r->p[r->pos++];
  takeText(r,out,cap,n);
}
static void evenOffset(Reader *r) {
  if (r->pos&1) takeText(r,NULL,0,1);
}
static int readTerms(Dictionary *out,const unsigned char *bytes,size_t size) {
  Reader r={bytes,size,0,0};
  out->count=0;
  if (readWord(&r)!=256 || readWord(&r) || readWord(&r) || readWord(&r)!=1) return 0;
  takeString(&r,out->title,sizeof out->title);
  takeString(&r,NULL,0);evenOffset(&r);
  takeText(&r,NULL,0,8);
  unsigned count=readWord(&r);
  if (r.bad || !count || count>termLimit) return 0;
  for (unsigned i=0;i<count;i++) {
    Term *t=out->terms+i;
    takeString(&r,t->name,sizeof t->name);
    takeString(&r,t->description,sizeof t->description);evenOffset(&r);
    takeText(&r,t->event,sizeof t->event,8);
    takeText(&r,t->reply,sizeof t->reply,4);
    takeString(&r,NULL,0);evenOffset(&r);readWord(&r);
    takeText(&r,t->direct,sizeof t->direct,4);
    takeString(&r,t->argument,sizeof t->argument);evenOffset(&r);
    t->flags=readWord(&r);
    if (readWord(&r) || r.bad || !t->name[0]) return 0;
  }
  if (size-r.pos<6) return 0;
  out->count=count;
  return 1;
}

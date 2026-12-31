#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "../apps/ScriptDeck/Terms.h"
#include "../apps/ScriptDeck/Session.h"
#include "../apps/ScriptDeck/SourceShelf.h"

static void checkSource(void) {
  SourceSlot slot = {0};
  assert(!matchesSource(&slot,"return 42"));
  sourceRevision("return 42",slot.revision);
  assert(matchesSource(&slot,"return 42"));
  assert(!matchesSource(&slot,"return 43"));
  assert(!matchesSource(&slot,"return 43")); /* reselection cannot update the pin */
  sourceRevision("return 43",slot.revision);
  assert(matchesSource(&slot,"return 43"));
}

static void checkHistory(void) {
  History h = {0};
  for (int i = 1; i <= 6; i++) {
    Report *r = beginReport(&h, "Same.scpt", -1, i, 0);
    assert(!h.view && r->serial == (unsigned)i && !r->page);
    memset(r->text, '0' + i, sizeof r->text - 1);
    h.view = r;
  }
  assert(h.count == 5);
  h.view = &h.rows[4];
  assert(h.view->parent == 2 && h.view->serial == 2);
  assert(pageStart(h.view, 3) == 990 && pageStart(h.view, 4) == 1023);
  assert(h.view->text[1022] == '2' && h.rows[0].text[1022] == '6');
  assert(lineEnd("42", 0, 2) == 2);
  h.view->text[40] = h.view->text[41] = h.view->text[50] = ' ';
  assert(lineEnd(h.view->text, 0, 1023) == 42);
}

int main(int argc,char **argv){
  checkSource();
  checkHistory();
  static Dictionary d;
  unsigned char data[32768];
  size_t n=fread(data,1,sizeof data,stdin);
  assert(argc==4 && readTerms(&d,data,n));
  assert(d.count==(unsigned)atoi(argv[1]));
  assert(!strcmp(d.terms[0].event,argv[2]));
  assert(!strcmp(d.terms[d.count-1].name,argv[3]));
  if(!strcmp(argv[2],"ShL1fold")){
    assert(d.terms[0].flags==0x8000 && !strcmp(d.terms[0].reply,"reco"));
    assert(!d.terms[1].flags);
  }
  /* SheepShell also supplies class data. Once the event table and its
     trailer fit, extra class bytes must not change the displayed verbs. */
  Dictionary expected = d;
  int complete = 0;
  for (size_t i = 0; i <= n; i++) {
    memset(&d, 0, sizeof d);
    if (readTerms(&d, data, i)) {
      complete = 1;
      assert(!memcmp(&expected, &d, sizeof d));
    } else {
      assert(!complete && !d.count);
    }
  }
  assert(complete);
  data[7]=2;assert(!readTerms(&d,data,n));
  data[7]=1;data[8]=255;assert(!readTerms(&d,data,n));
}

#pragma once

typedef struct {App *app;OverviewDoc doc;int blocked;} Tile;

/* LabKit delivers held Return as repeated key events. A timeout can follow
   a successful pick, so block this card until Refresh builds a new snapshot.
   A failed pick must never fall through to foregrounding the application. */
static OSErr switchCard(Tile *t){
 if(t->blocked)return errAEEventNotHandled;
 t->blocked=1;
 App *a=t->app;
 if(!valid(a))return procNotFound;
 if(t->doc.id){
  OSErr e=ask(a,t->doc.id,NULL,NULL);
  if(e)return e;
  if(!valid(a))return procNotFound;
 }
 OSErr e=SetFrontProcess(&a->psn);
 if(!e)t->blocked=0;
 return e;
}

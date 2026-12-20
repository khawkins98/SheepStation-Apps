#pragma once
#include "Selection.h"

/* Redraws use only the last scan. A trusted receipt alone doesn't prove
   that the older application's forks are still the ones it describes. */
static RecordV1 records[Limit+1];
static int focus,preview;
static LabPalette inspector;
static const char *changeAt(int i){
 return i==1?"First install":versions[i]<versions[i-1]?"Restore":
        versions[i]==versions[i-1]?"Reinstall":"Upgrade";
}

static void paintEntry(void){
 char b[96],hex[65];
 unsigned long fg=LabText();
 boxFill(0,0,254,232,LabSurface());
 boxFill(6,6,242,48,FamilyNight);
 font(12,bold,paper);
 if(state||!focus){
  label(15,35,state?"Journal unavailable":"No entries yet");
  font(11,0,fg);
  label(14,79,state?"Check Vault and refresh.":"Install a release to start the journal.");
  return;
 }
 RecordV1 *r=records+focus;
 snprintf(b,sizeof b,"Entry %03d    /    %s",focus,changeAt(focus));label(15,25,b);
 font(10,0,FamilyMint);
 snprintf(b,sizeof b,"SheepMonitor %d     %s",versions[focus],focus==entries?"Current":"Retained");
 label(15,43,b);
 font(10,bold,fg);label(14,75,"Receipt");
 font(11,0,fg);
 snprintf(b,sizeof b,"Data fork       %lu bytes",(unsigned long)read32(r->head+60));label(14,96,b);
 snprintf(b,sizeof b,"Resource fork   %lu bytes",(unsigned long)read32(r->head+64));label(14,114,b);
 digestHex(hex,r->hash);
 font(10,0,fg);TextFont(4);snprintf(b,sizeof b,"SHA-256  %.22s",hex);label(14,136,b);
 familyRule(12,150,230);
 font(10,bold,fg);label(14,172,preview?"Both forks and package match":focus==entries?"Current copy verified":"Earlier receipt only");
 font(10,0,fg);
 label(14,192,preview?"Restore creates a new entry.":pending?"Finish recovery before restoring.":
       focus==entries?"Select an earlier row to preview.":"Preview checks both forks again.");
 label(14,211,"Earlier copies stay in Vault.");
}

static void openInspector(void){
 Rect screen=qd.screenBits.bounds;
 int fits=screen.right>=W+286;
 int x=fits?(screen.right-W-270)/2:8,y=(screen.bottom-H+36)/2;
 MoveWindow(LabWindow(),x,y,false);
 LabPaletteOpen(&inspector,"Entry Info",'M',"TimeCapsule Info Prefs",'TmC1',
                fits?x+W+16:13,fits?y:y+102,254,232,fits,paintEntry);
}

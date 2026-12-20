#pragma once
#include "PressReview.h"

static LabPalette inspector;
/* Append baseline indices without inserting ghosts into the live catalog.
   In particular, accepting a baseline must never resurrect a missing file. */
static int lost[MaxItems];
static Item *rowItem(int i){return i>n?base+lost[i-n-1]:current+i;}
static const char *rowChange(int i){return i>n?"Removed":current[i].change;}
static const char *rowAdvice(int i){
 Item *v=rowItem(i);
 return pressAdvice(v->dir?"Folder":types[v->alias],rowChange(i));
}

static void forkLine(Item *v,int fork,int y){
 char s[72],hex[65];
 if(!v||v->dir)strcpy(s,"-");
 else{
  digestHex(hex,v->hash[fork]);
  sprintf(s,"%lu    %.12s",v->bytes[fork],hex);
 }
 font(10,0,LabText());TextFont(4);label(77,y,s);
}
static void paintInfo(void){
 unsigned long fg=LabText();
 boxFill(0,0,242,242,LabSurface());
 boxFill(6,6,230,48,FamilyNight);
 font(12,bold,paper);
 if(!complete||!selected){
  label(15,35,complete?"File Info":working?"Scanning":"No complete scan");
  font(10,0,fg);
  label(14,79,complete?"Select a row or press Command-J.":"Finish a scan to compare files.");
  return;
 }
 Item *now=selected<=n?current+selected:NULL;
 int index=now?findBase(selected):lost[selected-n-1];
 Item *old=index?base+index:NULL,*v=now?now:old;
 const char *advice=rowAdvice(selected);
 clipped(15,26,211,v->name);
 font(10,bold,advice?FamilyHoney:FamilyMint);label(15,44,rowChange(selected));
 label(109,44,v->dir?"Folder":types[v->alias]);
 for(int k=0;k<2;k++){
  int y=74+k*66;
  int diff=old&&now&&!old->dir&&!now->dir&&memcmp(old->hash[k],now->hash[k],32);
  font(10,bold,fg);label(14,y,k?"RESOURCE FORK":"DATA FORK");
  if(diff)label(171,y,"Changed");
  font(10,0,fg);label(14,y+17,"Baseline");label(14,y+32,"Now");
  forkLine(old,k,y+17);forkLine(now,k,y+32);
  familyRule(12,y+42,218);
 }
 font(10,0,fg);label(14,201,"Bytes and SHA-256 prefixes");
 font(10,0,fg);label(14,225,advice?advice:"No change or alias risk flagged.");
}
static void openInspector(void){
 Rect screen=qd.screenBits.bounds;
 int fits=screen.right>=Width+274;
 int x=fits?(screen.right-Width-258)/2:8,y=(screen.bottom-Height+36)/2;
 MoveWindow(LabWindow(),x,y,false);
 LabPaletteOpen(&inspector,"File Info",'M',"PressCheck Info Prefs",'PrCk',
                fits?x+Width+16:13,fits?y:y+102,242,242,fits,paintInfo);
}

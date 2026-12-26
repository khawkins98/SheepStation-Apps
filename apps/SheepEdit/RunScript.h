#pragma once
#include "Handoff.h"
#include "SourceRevision.h"
static void runScript(FSSpec *file){
 char revision[65];
 sourceRevision(saved,revision);
 OSErr e=sendSiblingPick("ScriptDeck",'ScD1','srcF',file,revision);
 if(e)note("Cannot send this file. Check ScriptDeck is installed and the text is saved.");
 else note("Source sent. Check the target in ScriptDeck before running.");
}

static void centerSelection(int a);
static pascal OSErr scriptLine(const AppleEvent *event,AppleEvent *reply,long ref){
 (void)reply;(void)ref;
 FSSpec f;CInfoPBRec pb;
 if(inDialog||dirty||!current.id||siblingFile(event,&f)||
    f.vRefNum!=current.file.vRefNum||f.parID!=current.file.parID||
    !EqualString(f.name,current.file.name,true,true)||checkTarget(&f,1,&pb))return paramErr;
 char payload[69],revision[65];DescType type;Size size;int a,b;
 OSErr e=AEGetParamPtr((AppleEvent*)event,'pick',typeChar,&type,(Ptr)payload,68,&size);
 if(e||type!=typeChar||size<65||size>68)return paramErr;
 sourceRevision(saved,revision);
 if(memcmp(payload,revision,64))return paramErr;
 payload[size]=0;
 char *line=payload+64;
 if(!lineBounds(text,snapshot(),line,&a,&b))return paramErr;
 focus(0);style();TESetSelect(a,b,doc);centerSelection(a);
 note("ScriptDeck diagnostic. Edit this line, save, then press Command-T to review.");
 return noErr;
}

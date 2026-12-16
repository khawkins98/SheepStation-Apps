#pragma once
#include "Forks.h"

/* Managed upgrades move the entire executable folder. Both apps must resolve
   the same Documents folder without depending on their relative locations.
   The pinned headers omit kOnSystemDisk and kDocumentsFolderType. */
static OSErr fetchWorkspace(const char *leaf,int create,Folder *out){
 short vol;LONGINT id;Folder root;
 OSErr e=FindFolder(-32768,'docs',create,&vol,&id);
 if(!e)e=childFolder((Folder){vol,id},"SheepFetch",create,&root);
 return e?e:childFolder(root,leaf,create,out);
}

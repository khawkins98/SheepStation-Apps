#pragma once
#include "Forks.h"

/* A paired installation keeps the two apps in the same folder. Only explicit
   Depot actions may create these folders, never a launch or a refresh. */
static OSErr depotFolder(const char *name,int create,Folder *out){
 Folder base;OSErr e=appFolder(&base);if(e)return e;
 return childFolder(base,name,create,out);
}

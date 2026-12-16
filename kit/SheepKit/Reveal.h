#pragma once
#include <Multiverse.h>
/* Finder selection is read back as an alias, then resolved to a unique
   volume/parent/leaf. Identical leaf names are common on classic disks. */
OSErr LabReveal(short volume,long parent,const char *name);

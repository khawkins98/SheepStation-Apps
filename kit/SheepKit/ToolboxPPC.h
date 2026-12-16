#pragma once
/* Include before any Multiversal header on the pinned RetroPPC target.
   The 9.2.2 Toolbox returns a Point through structure-return storage.
   Merely unpacking the two halves of a scalar failed before the return. */
#if !defined(__POWERPC__) && !defined(__powerpc__) && !defined(__PPC__)
#error This interface was tested only with the pinned PowerPC Retro68 toolchain
#endif
#define TEGetPoint LabUnusedScalarDeclaration
#include <Multiverse.h>
#undef TEGetPoint
extern pascal Point TEGetPoint(INTEGER,TEHandle);
#include "LabSave.h"
#include <stddef.h>
_Static_assert(sizeof(Point)==4 && offsetof(Point,h)==2,"Point layout");
_Static_assert(sizeof(LabOptions)==2048 && sizeof(LabReply)==256,"Navigation storage");
_Static_assert(offsetof(NavDialogOptions,dialogOptionFlags)==2 &&
               offsetof(NavDialogOptions,windowTitle)==266 &&
               offsetof(NavDialogOptions,savedFileName)==1034 &&
               offsetof(NavDialogOptions,popupExtension)==1550,"Options layout");
_Static_assert(offsetof(NavReplyRecord,validRecord)==2 &&
               offsetof(NavReplyRecord,selection)==6 &&
               offsetof(NavReplyRecord,keyScript)==14 &&
               offsetof(NavReplyRecord,fileTranslation)==16,"Reply layout");

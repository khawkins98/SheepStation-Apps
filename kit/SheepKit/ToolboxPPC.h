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

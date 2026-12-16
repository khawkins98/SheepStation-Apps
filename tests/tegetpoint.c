/* Compile only. With corrected PPC headers this must build without a shim.
   The 68K branch checks preservation of the existing source contract only. */
#ifdef CHECK_LOCAL
#include "ToolboxPPC.h"
#else
#include <Multiverse.h>
#endif
#if TARGET_CPU_PPC
Point read_position(TEHandle text) {
    Point p = TEGetPoint(2, text);
    return p;
}
#elif TARGET_CPU_68K
LONGINT read_position(TEHandle text) {
    return TEGetPoint(2, text);
}
#else
#error Unexpected target
#endif

#ifndef SHEEP_HYBRID_MAC_H
#define SHEEP_HYBRID_MAC_H

#include "SheepHybrid.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Classic Mac OS 9 PowerPC transport adapter for SheepHybrid 1.0.
 *
 * Encapsulates Gestalt probing, a single cached 68k MixedMode trap descriptor
 * for OP_DEBUG_STR (0xfe67), 'ShHM' ID 128 manifest loading, and bounded
 * read-only data fork streaming via GetProcessInformation + FSpOpenDF + FSRead.
 *
 * Deliberately free of UI toolkit or application dependencies.
 */

/* Return the shared Classic Mac OS 9 transport vtable. */
const SheepHybridTransport *SheepHybridMacTransport(void);

/* Read 'ShHM' ID 128 manifest from the current resource fork (0 on success, -1 on error). */
int SheepHybridMacReadManifest(uint8_t out_buf[SH_MANIFEST_LEN]);

/* Close the app data fork if open. Safe to call repeatedly. */
void SheepHybridMacClose(void);

/* Close any open data fork and dispose the cached 68k MixedMode trap descriptor. */
void SheepHybridMacDispose(void);

#ifdef __cplusplus
}
#endif

#endif /* SHEEP_HYBRID_MAC_H */

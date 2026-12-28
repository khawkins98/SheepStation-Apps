#include "Processes.r"
#include "Types.r"

/* Classic Mac OS 9 SIZE partition fixed at 16 MiB (includes 320x240 32-bit GWorld). */
resource 'SIZE' (-1) {
    reserved,
    acceptSuspendResumeEvents,
    reserved,
    canBackground,
    needsActivateOnFGSwitch,
    backgroundAndForeground,
    dontGetFrontClicks,
    ignoreChildDiedEvents,
    is32BitCompatible,
    isHighLevelEventAware,
    onlyLocalHLEvents,
    notStationeryAware,
    dontUseTextEditServices,
    reserved,
    reserved,
    reserved,
    16 * 1024 * 1024,
    16 * 1024 * 1024
};

resource 'vers' (1) {
    0x01, 0x01,
    release,
    0x00,
    verUS,
    "1.1",
    "BounceRust 1.1"
};

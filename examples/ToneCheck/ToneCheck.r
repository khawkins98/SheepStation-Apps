#include "Processes.r"
#include "Types.r"

/* Classic Mac OS 9 SIZE partition fixed at 16 MiB (includes 256 KiB tile buffer and GWorld). */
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
    0x01, 0x00,
    release,
    0x00,
    verUS,
    "1.0",
    "ToneCheck 1.0"
};

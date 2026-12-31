#include "Processes.r"
/* The demo disc holds only the application, so the notices that must go
   with every copy travel inside it. */
data 'TEXT' (128, "PhotoCraft license") { $$read("LICENSE-MIT") };
data 'TEXT' (129, "stb license") { $$read("LICENSE-STB") };
resource 'SIZE' (-1) {
    reserved, acceptSuspendResumeEvents, reserved, canBackground,
    needsActivateOnFGSwitch, backgroundAndForeground, dontGetFrontClicks,
    ignoreChildDiedEvents, is32BitCompatible, isHighLevelEventAware,
    onlyLocalHLEvents, notStationeryAware, dontUseTextEditServices,
    reserved, reserved, reserved, 32768 * 1024, 28672 * 1024
};

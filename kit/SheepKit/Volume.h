#pragma once

/* Ejected, but still on the Desktop. Any further call on such a disk makes
 * Mac OS ask for it, and that alert stops the whole Mac. Matches gt_is_ejected
 * in kit/GuestTools/guest_tools_common.h. */
static inline int sheepkit_is_ejected(const HParamBlockRec *pb)
{
    return pb->volumeParam.ioVDrvInfo == 0 &&
           (pb->volumeParam.ioVDRefNum > 0 || pb->volumeParam.ioVFSID == 0);
}

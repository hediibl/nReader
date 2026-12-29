#include "broadway.h"

#include <ogc/machine/processor.h>

#define SPR_PVR     287
#define SPR_ECID0   924
#define SPR_ECID1   925
#define SPR_ECID2   926
#define SPR_ECID3   927
#define SPR_TDCL    1012
#define SPR_TDCH    1018

void broadway_read(broadway_t *broadway) {
    broadway -> pvr = PPCMfspr(SPR_PVR);
    broadway -> ecid[0] = PPCMfspr(SPR_ECID0);
    broadway -> ecid[1] = PPCMfspr(SPR_ECID1);
    broadway -> ecid[2] = PPCMfspr(SPR_ECID2);
    broadway -> ecid[3] = PPCMfspr(SPR_ECID3);
    broadway -> tdcl = PPCMfspr(SPR_TDCL);
    broadway -> tdch = PPCMfspr(SPR_TDCH);
}
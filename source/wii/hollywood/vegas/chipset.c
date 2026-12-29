#include "chipset.h"

#include <gctypes.h>

#define CHIPSET_VERSION (*(vu32 *)0xCD800214)

void chipset_read(chipset_t *chipset) {
    chipset -> version = CHIPSET_VERSION;
}
#include "gddr3.h"

#include <gctypes.h>

#define GDDR3_SIZE              (*(vu32 *)0xC0003118)
#define GDDR3_VENDOR_COPY       (*(vu32 *)0xC0003158)

void gddr3_read(gddr3_t *gddr3) {
    gddr3 -> size = GDDR3_SIZE;
    gddr3 -> vendor = GDDR3_VENDOR_COPY;
}

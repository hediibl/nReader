#include "napa.h"

#include <gctypes.h>

#define NAPA_SIZE (*(vu32 *)0xC0003100)

void napa_read(napa_t *napa) {
    napa -> size = NAPA_SIZE;
}

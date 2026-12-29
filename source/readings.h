#ifndef READINGS_H
#define READINGS_H

#include "utils/json.h"

typedef struct {
    const char *path;
    s32 (*extract)(void);
    void (*transform)(json_t *json);
} reading_t;

extern const reading_t *const readings[];
void readings_transform(json_t *json);

#endif

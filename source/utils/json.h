#ifndef JSON_H
#define JSON_H

#include <stddef.h>

#include <gctypes.h>

typedef struct {
    char *text;
    size_t length;
    size_t capacity;
    u32 depth;
    bool empty;
    bool failed;
} json_t;

void json_begin_object(json_t *json, const char *key);
void json_end_object(json_t *json);
void json_begin_array(json_t *json, const char *key);
void json_end_array(json_t *json);

void json_hex(json_t *json, const char *key, const void *data, u32 size);
void json_string(json_t *json, const char *key, const void *data, u32 size);
void json_signed(json_t *json, const char *key, const void *data, u32 size);
void json_float(json_t *json, const char *key, const void *data, u32 size);
void json_bool(json_t *json, const char *key, const void *data);

void json_finish(json_t *json);
void json_free(json_t *json);

#endif

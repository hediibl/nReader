#include "json.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void append(json_t *json, const char *text, size_t length) {
    if (json->failed)
        return;
    if (json->length + length + 1 > json->capacity) {
        size_t capacity = (json->length + length + 1) * 2;
        char *grown = realloc(json->text, capacity);
        if (!grown) {
            json->failed = true;
            return;
        }
        json->text = grown;
        json->capacity = capacity;
    }
    memcpy(json->text + json->length, text, length);
    json->length += length;
    json->text[json->length] = '\0';
}

static void append_text(json_t *json, const char *text) {
    append(json, text, strlen(text));
}

static void new_line(json_t *json) {
    append_text(json, "\n");
    for (u32 i = 0; i < json->depth; i++)
        append_text(json, "    ");
}

static void begin_value(json_t *json, const char *key) {
    if (json->depth > 0) {
        if (!json->empty)
            append_text(json, ",");
        new_line(json);
    }
    json->empty = false;
    if (key) {
        append_text(json, "\"");
        append_text(json, key);
        append_text(json, "\": ");
    }
}

static void begin_container(json_t *json, const char *key, const char *bracket) {
    begin_value(json, key);
    append_text(json, bracket);
    json->depth++;
    json->empty = true;
}

static void end_container(json_t *json, const char *bracket) {
    json->depth--;
    if (!json->empty)
        new_line(json);
    json->empty = false;
    append_text(json, bracket);
}

void json_begin_object(json_t *json, const char *key) {
    begin_container(json, key, "{");
}

void json_end_object(json_t *json) {
    end_container(json, "}");
}

void json_begin_array(json_t *json, const char *key) {
    begin_container(json, key, "[");
}

void json_end_array(json_t *json) {
    end_container(json, "]");
}

void json_hex(json_t *json, const char *key, const void *data, u32 size) {
    const u8 *bytes = data;
    char text[3];

    begin_value(json, key);
    append_text(json, "\"");
    for (u32 i = 0; i < size; i++) {
        snprintf(text, sizeof(text), "%02x", bytes[i]);
        append(json, text, 2);
    }
    append_text(json, "\"");
}

void json_string(json_t *json, const char *key, const void *data, u32 size) {
    const u8 *bytes = data;
    char text[8];

    begin_value(json, key);
    append_text(json, "\"");
    for (u32 i = 0; i < size && bytes[i]; i++) {
        if (bytes[i] == '"' || bytes[i] == '\\')
            snprintf(text, sizeof(text), "\\%c", bytes[i]);
        else if (bytes[i] < 0x20 || bytes[i] > 0x7e)
            snprintf(text, sizeof(text), "\\u%04x", bytes[i]);
        else
            snprintf(text, sizeof(text), "%c", bytes[i]);
        append_text(json, text);
    }
    append_text(json, "\"");
}

void json_signed(json_t *json, const char *key, const void *data, u32 size) {
    s64 value = 0;
    char text[24];

    memcpy((u8 *)&value + sizeof(value) - size, data, size);
    u32 shift = (sizeof(value) - size) * 8;
    value = (s64)((u64)value << shift) >> shift;

    begin_value(json, key);
    snprintf(text, sizeof(text), "%lld", value);
    append_text(json, text);
}

void json_float(json_t *json, const char *key, const void *data, u32 size) {
    double value;
    char text[32];

    if (size == sizeof(float)) {
        float single;
        memcpy(&single, data, size);
        value = single;
        snprintf(text, sizeof(text), "%.9g", value);
    } else {
        memcpy(&value, data, size);
        snprintf(text, sizeof(text), "%.17g", value);
    }

    begin_value(json, key);
    append_text(json, isfinite(value) ? text : "null");
}

void json_bool(json_t *json, const char *key, const void *data) {
    begin_value(json, key);
    append_text(json, *(const u8 *)data ? "true" : "false");
}

void json_finish(json_t *json) {
    append_text(json, "\n");
}

void json_free(json_t *json) {
    free(json->text);
    memset(json, 0, sizeof(*json));
}

#ifndef OUTPUTS_H
#define OUTPUTS_H

#include <stddef.h>

#include <gctypes.h>

typedef struct {
    const char *data;
    size_t size;
    char console_id[9];
} document_t;

typedef struct {
    const char *name;
    void (*write)(const document_t *document, s32 slot);
    s32 slot;
} output_t;

extern const output_t outputs[];
extern const u32 outputs_count;

#define FILE_NAME_SIZE 32
void document_file_name(const document_t *document, u32 copy, char name[FILE_NAME_SIZE]);

void usb_gecko_write(const document_t *document, s32 slot);
void sd_gecko_write(const document_t *document, s32 slot);
void memory_card_write(const document_t *document, s32 slot);
void sd_write(const document_t *document, s32 slot);
void usb_write(const document_t *document, s32 slot);
void http_write(const document_t *document, s32 slot);

#endif

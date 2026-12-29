#ifndef CERT_H
#define CERT_H

#include <gctypes.h>

#define CERT_CERTIFICATES   16

typedef struct {
    char issuer[64];
    char name[64];
    u32 key_type;
    u32 id;
    u8 key[256];
    u32 exponent;
    u8 hash[20];
    char valid[12];
} cert_certificate_t;

typedef struct {
    u32 certificates_count;
    cert_certificate_t certificates[CERT_CERTIFICATES];
} cert_t;

s32 cert_read(cert_t *cert);

#endif

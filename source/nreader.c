#include "nreader.h"

#include <string.h>

#include <gctypes.h>
#include <ogc/ios.h>

#include "config.h"
#include "schema.h"

static const u8 schema_hash[] = SCHEMA_HASH;

static nreader_t *report;

s32 nreader_read(nreader_t *nreader) {
    memset(nreader, 0, sizeof(*nreader));
    report = nreader;
    strncpy(nreader -> version, VERSION, sizeof(nreader -> version));
    memcpy(nreader -> schema, schema_hash, sizeof(nreader -> schema));

    s32 version = IOS_GetVersion();
    s32 revision = IOS_GetRevision();
    if (version < 0)
        return version;
    if (revision < 0)
        return revision;
    nreader -> ios = version;
    nreader -> ios_revision = revision;
    return 0;
}

void nreader_error(const char *reading, s32 code) {
    if (!report || report -> errors_count >= NREADER_ERRORS)
        return;
    strncpy(report -> errors[report -> errors_count].reading, reading, sizeof(report -> errors[0].reading));
    report -> errors[report -> errors_count++].code = code;
}

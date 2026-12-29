#include "websix_types.h"

const char *websix_status_string(websix_status status) {
    switch (status) {
        case WEBSIX_OK: return "ok";
        case WEBSIX_INVALID: return "invalid input";
        case WEBSIX_LIMIT: return "size or count limit exceeded";
        case WEBSIX_NOMEM: return "out of memory";
        case WEBSIX_NOT_FOUND: return "entry not found";
        case WEBSIX_STALE: return "stale navigation callback";
        case WEBSIX_STATE: return "invalid navigation state";
        case WEBSIX_BUSY: return "database is busy";
        case WEBSIX_IO: return "file access failed";
        case WEBSIX_STORAGE: return "database operation failed";
        case WEBSIX_CORRUPT: return "invalid database contents";
        case WEBSIX_SCHEMA: return "unsupported database schema";
    }
    return "unknown status";
}

websix_status websix_text_check(const char *text, size_t capacity, int allow_empty) {
    size_t length = 0, i = 0;
    if (!text || !capacity) return WEBSIX_INVALID;
    while (length < capacity && text[length]) ++length;
    if (length == capacity) return WEBSIX_LIMIT;
    if (!length && !allow_empty) return WEBSIX_INVALID;
    while (i < length) {
        unsigned char first = (unsigned char)text[i++];
        uint32_t value, minimum;
        size_t continuation, j;
        if (first < 0x80) continue;
        if (first >= 0xc2 && first <= 0xdf) {
            continuation = 1; value = first & 0x1f; minimum = 0x80;
        } else if (first >= 0xe0 && first <= 0xef) {
            continuation = 2; value = first & 0x0f; minimum = 0x800;
        } else if (first >= 0xf0 && first <= 0xf4) {
            continuation = 3; value = first & 0x07; minimum = 0x10000;
        } else {
            return WEBSIX_INVALID;
        }
        if (continuation > length - i) return WEBSIX_INVALID;
        for (j = 0; j < continuation; ++j) {
            unsigned char byte = (unsigned char)text[i++];
            if ((byte & 0xc0) != 0x80) return WEBSIX_INVALID;
            value = (value << 6) | (byte & 0x3f);
        }
        if (value < minimum || value > 0x10ffff || (value >= 0xd800 && value <= 0xdfff))
            return WEBSIX_INVALID;
    }
    return WEBSIX_OK;
}

websix_status websix_url_text_check(const char *url) {
    websix_status status = websix_text_check(url, WEBSIX_URL_CAP, 0);
    size_t i;
    if (status != WEBSIX_OK) return status;
    for (i = 0; url[i]; ++i) {
        unsigned char byte = (unsigned char)url[i];
        if (byte <= 0x20 || byte == 0x7f) return WEBSIX_INVALID;
    }
    return WEBSIX_OK;
}

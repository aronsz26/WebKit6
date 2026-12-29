#include "websix_font_unpack.h"
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_SYSTEM_H
#include <stdlib.h>
#include <string.h>

// skia opens every font twice, once to look at it and once to draw, and FreeType unpacks a woff file each time.
// FreeType keeps the unpacked file as the stream of the face, so it is taken from there
void *websix_font_unpack(const void *data, size_t size, size_t *unpacked)
{
    FT_Library library;
    FT_Face face;
    void *copy = NULL;
    if (size < 4 || (memcmp(data, "wOF2", 4) && memcmp(data, "wOFF", 4)) || FT_Init_FreeType(&library))
        return NULL;
    if (!FT_New_Memory_Face(library, (const FT_Byte *)data, (FT_Long)size, 0, &face)) {
        FT_Stream stream = face->stream;
        if (stream && stream->base && stream->size > 4 && stream->base != (const unsigned char *)data) {
            copy = malloc(stream->size);
            if (copy) {
                memcpy(copy, stream->base, stream->size);
                *unpacked = stream->size;
            }
        }
        FT_Done_Face(face);
    }
    FT_Done_FreeType(library);
    return copy;
}

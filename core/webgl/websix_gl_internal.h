#ifndef WEBSIX_GL_INTERNAL_H
#define WEBSIX_GL_INTERNAL_H

#include "websix_gl.h"

#ifdef __cplusplus
extern "C" {
#endif

/* what the entry points keep for the context current on the thread: ANGLE keeps the same in its own context
   and WebKit assumes it */
typedef struct websix_gl_state {
    int version;
    /* an error of the entry points themselves (a function the driver does not have), reported before the error of the driver */
    unsigned pending_error;
    /* GL_ANGLE_pack_reverse_row_order, GL_PACK_ROW_LENGTH on ES 2.0 and the alignments, which the driver does
       not report back in a form that costs nothing */
    int pack_reverse_row_order;
    int pack_row_length;
    int pack_alignment;
    int unpack_alignment;
    /* the extension string the context shows, made on the first request */
    char *extensions;
} websix_gl_state;

/* NULL when the thread has no current context */
websix_gl_state *websix_gl_current_state(void);

/* around each call of this layer into the driver, so that it waits while the gate of websix_gl_gate.c is shut.
   calls nest on a thread and only the outermost one waits */
void websix_gl_enter(void);
void websix_gl_leave(void);

#ifdef __cplusplus
}
#endif
#endif

#ifndef WEBSIX_PAGESAVE_H
#define WEBSIX_PAGESAVE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* saved pages: a page kept whole as one html text with its pictures, styles and fonts inside (data: addresses), shown again without the network.
   the library is a directory of <id>.html files with a <id>.meta next to each (the address, the title, the time and the size as four lines) */

#define WEBSIX_PAGESAVE_ID_LENGTH 16
#define WEBSIX_PAGESAVE_URL_MAX 1024
#define WEBSIX_PAGESAVE_TITLE_MAX 256
#define WEBSIX_PAGESAVE_PAGES_MAX 200
/* a page is at most this many bytes, the library holds at most this many in all */
#define WEBSIX_PAGESAVE_PAGE_BYTES_MAX (96u * 1024 * 1024)
#define WEBSIX_PAGESAVE_TOTAL_BYTES_MAX (768u * 1024 * 1024)

typedef enum {
    WEBSIX_PAGESAVE_OK,
    /* a null pointer, an empty text, a directory or an id that is not usable */
    WEBSIX_PAGESAVE_BAD_ARGUMENT,
    WEBSIX_PAGESAVE_TOO_LARGE,
    /* the library already holds the most pages or bytes it takes */
    WEBSIX_PAGESAVE_FULL,
    /* the file system refused: the status of the system call is in errno */
    WEBSIX_PAGESAVE_SYSTEM,
    WEBSIX_PAGESAVE_MISSING
} websix_pagesave_status;

typedef struct {
    char id[WEBSIX_PAGESAVE_ID_LENGTH + 1];
    char url[WEBSIX_PAGESAVE_URL_MAX];
    char title[WEBSIX_PAGESAVE_TITLE_MAX];
    int64_t saved_at;
    uint64_t bytes;
} websix_saved_page;

/* base 64 of the bytes with padding, the text ended by an end mark. returns its length, or 0 when capacity cannot hold the text and the mark.
   capacity for n bytes is 4 * ((n + 2) / 3) + 1 */
size_t websix_base64_encode(const unsigned char *data, size_t length, char *out, size_t capacity);

/* writes html as a new page. the id is made from the address and the time, so a page saved twice is two pages. line breaks in the address and
   the title become spaces, a title or address longer than its field is cut at a character boundary of UTF-8 */
websix_pagesave_status websix_pagesave_save(const char *dir, const char *url, const char *title, int64_t saved_at, const char *html, size_t length,
                                            char *id, size_t capacity);

/* fills items with the pages of the library, newest first, at most max. returns their number, -1 when the directory cannot be read (one that does
   not exist holds none) */
int websix_pagesave_list(const char *dir, websix_saved_page *items, int max);

/* the html of a page as a malloc'd text of length bytes, NULL when there is none */
char *websix_pagesave_read(const char *dir, const char *id, size_t *length);

websix_pagesave_status websix_pagesave_remove(const char *dir, const char *id);

#ifdef __cplusplus
}
#endif

#endif

#ifndef WEBSIX_ICONS_H
#define WEBSIX_ICONS_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define WEBSIX_ICON_URL_MAX 2048
#define WEBSIX_ICON_LINKS_MAX 8
/* the part of a page that is read: icons are declared in the head, a page that has not said it by then does not */
#define WEBSIX_ICON_SCAN_MAX (256 * 1024)

typedef struct {
    char url[WEBSIX_ICON_URL_MAX];
    /* the largest side the page declares for it, 0 when it says nothing */
    unsigned size;
    /* an apple-touch-icon, which is a picture meant for a home screen and not a 16 pixel favicon */
    int touch;
} websix_icon_link;

/* dimensions of the largest complete width x height pair, zero when none match */
unsigned websix_icon_size(const char *sizes, unsigned *width, unsigned *height);

/* the icons that the head of an http or https page declares with <link rel="icon">, "shortcut icon",
   "apple-touch-icon" and "apple-touch-icon-precomposed", best first (the largest, a home screen picture when
   sizes are equal). addresses are resolved against base and an address appears once. vector icons (svg), data:
   addresses, a mask-icon and tags past the bound are left out. writes at most capacity entries and returns how
   many, 0 for an empty page or a bad argument */
size_t websix_icon_links(const char *html, size_t length, const char *base, websix_icon_link *out, size_t capacity);

#ifdef __cplusplus
}
#endif
#endif

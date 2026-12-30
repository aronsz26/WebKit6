#include "websix_icons.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    static const struct { const char *sizes; unsigned side; } cases[] = {
        { "", 0 }, { "any", 0 }, { "16x16 120X80", 120 }, { "32x48\t70x90", 90 },
        { "48", 0 }, { "12x", 0 }, { "0x20", 0 }, { "10x0", 0 }, { "12x24px", 0 },
        { "999999999999912x22 16x16", 16 }, { "-32x32", 0 }, { "1x2x3", 0 }
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        char html[256];
        int length = snprintf(html, sizeof html, "<link rel='apple-touch-icon' href='/a.png' sizes='%s'>", cases[i].sizes);
        websix_icon_link icon;
        assert(length > 0 && (size_t)length < sizeof html);
        assert(websix_icon_links(html, (size_t)length, "https://example.org/", &icon, 1) == 1);
        assert(!strcmp(icon.url, "https://example.org/a.png") && icon.touch);
        assert(icon.size == cases[i].side);
    }
    unsigned width, height;
    assert(websix_icon_size("90x120 100x100", &width, &height) == 120);
    assert(width == 90 && height == 120);
    assert(!websix_icon_size(NULL, &width, &height));
    assert(!width && !height);
    return 0;
}

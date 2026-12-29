#ifndef WEBSIX_RENDER_PLAN_H
#define WEBSIX_RENDER_PLAN_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define WEBSIX_DAMAGE_RECTS 32
typedef struct {
    int x, y, width, height;
} websix_rect;
typedef struct {
    websix_rect rects[WEBSIX_DAMAGE_RECTS];
    unsigned count;
    int full;
} websix_damage;

/* disjoint changes stay separate, the cap bounds input from pages that animate many elements */
void websix_damage_add(websix_damage *damage, websix_rect rect);
int websix_damage_intersects(const websix_damage *damage, websix_rect rect);
/* the next future frame deadline, missed frames are skipped without adding the work time to the interval */
int64_t websix_frame_deadline(int64_t now, int64_t previous, int64_t interval);

#define WEBSIX_MAX_SCROLL_AREAS 32
typedef struct {
    uint64_t id;
    int x, y;
} websix_scroll_offset;
typedef struct {
    int root_y;
    unsigned count;
    websix_scroll_offset areas[WEBSIX_MAX_SCROLL_AREAS];
} websix_scroll_state;
/* id 1 is the main frame, missing ids leave both outputs at zero */
int websix_scroll_state_offset(const websix_scroll_state *state, uint64_t id, int *x, int *y);

typedef struct {
    uint64_t scroll_id;
    unsigned edges;
    float viewport[4], container[4], box[4];
    /* left, right, top, bottom */
    float offsets[4];
    float scroll_x, scroll_y;
} websix_sticky;
/* the change from the captured sticky offset, with the containing block as a hard boundary */
void websix_sticky_delta(const websix_sticky *sticky, float dx, float dy, float *x, float *y);

#ifdef __cplusplus
}
#endif
#endif

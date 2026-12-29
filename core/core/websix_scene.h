#ifndef WEBSIX_SCENE_H
#define WEBSIX_SCENE_H

#include <stddef.h>
#include <stdint.h>
#include "../websix_render_plan.h"
#include "websix_canvas.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct websix_scene websix_scene;
typedef struct websix_image websix_image;
/* the most keyframes one compositor animation holds, a turning or scaling transform is sampled into many (see
   GraphicsLayerWebSix.cpp) */
#define WEBSIX_ANIMATION_MAX_FRAMES 2048
typedef struct {
    double time;
    double values[16];
    float bezier[4];
} websix_scene_keyframe;
typedef struct {
    uint64_t id;
    /* 1 is opacity, 2 is a transform: a translation, or any other transform sampled into keyframes */
    unsigned property, count;
    double duration, iterations, elapsed;
    int alternate, fill, paused;
    const websix_scene_keyframe *frames;
} websix_scene_animation;
typedef struct {
    const uint8_t *pixels;
    size_t row_bytes;
    unsigned width, height;
    float x, y, scale;
    websix_image *image;
    void *surface;
    /* every pixel has full alpha, the tile needs no blending */
    int opaque;
    /* another number for every painted tile, the address of a surface comes back when it is used again */
    uint64_t serial;
} websix_scene_tile;
typedef struct {
    uint64_t id, parent, mask;
    float x, y, width, height;
    float anchor_x, anchor_y, anchor_z;
    float bounds_x, bounds_y;
    double transform[16], children_transform[16];
    float opacity;
    uint32_t background;
    int clips, hidden, backface_visible, preserves_3d;
    /* the corners a clipping layer cuts off: top left, top right, bottom right, bottom left. zero for square ones */
    float clip_radius[4];
    /* native clipping stays at the viewport, raster preparation extends beyond it */
    int viewport_clip;
    /* positive ids refer to scrollable blocks, 1 is the main frame */
    uint64_t scroll_id;
    float scroll_x, scroll_y;
    /* a viewport anchored layer compensates its scrolling ancestor */
    int fixed;
    websix_sticky sticky;
    /* a WebGL canvas that shows its frames in a native layer, NULL for a layer that has none. the surface is
       drawn into canvas_x, canvas_y, canvas_width, canvas_height of this layer, over its tiles. alive while the scene is */
    websix_canvas *canvas;
    float canvas_x, canvas_y, canvas_width, canvas_height;
    unsigned tile_count;
    const websix_scene_tile *tiles;
    unsigned animation_count;
    const websix_scene_animation *animations;
} websix_scene_layer;

/* evaluates supported compositor animations, returns zero outside their active and fill ranges */
int websix_scene_animation_values(const websix_scene_animation *animation, double elapsed, double values[16]);

/* the app checks the renderer layout before reading a tile */
size_t websix_scene_tile_size(void);

/* scene metadata is immutable, image providers retain individual pixel owners */
void websix_scene_retain(websix_scene *scene);
void websix_scene_release(websix_scene *scene);
/* providers hold one immutable image, retaining a scene for one unchanged tile would pin every tile in it */
void websix_image_retain(websix_image *image);
void websix_image_release(websix_image *image);
unsigned websix_scene_layer_count(const websix_scene *scene);
const websix_scene_layer *websix_scene_layers(const websix_scene *scene);
int websix_scene_scroll_y(const websix_scene *scene);
uint64_t websix_scene_generation(const websix_scene *scene);
int websix_scene_page_zoom(const websix_scene *scene);
const char *websix_scene_error(const websix_scene *scene);

#ifdef __cplusplus
}
#endif
#endif

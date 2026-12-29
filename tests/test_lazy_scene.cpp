#include "websix_core.h"
#include "websix_scene.h"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <thread>

static void collect(websix_core* core, websix_scene*& scene)
{
    if (auto* next = websix_core_take_scene(core)) {
        websix_scene_release(scene);
        scene = next;
    }
}

int main(int argc, char** argv)
{
    if (argc != 4)
        return 2;
    char error[256] { };
    auto* core = websix_core_create(argv[1], argv[2], error, sizeof(error));
    if (!core) {
        std::fprintf(stderr, "%s\n", error);
        return 1;
    }
    if (!websix_core_resize_display(core, 1025, 400, 2, 2.5f) || !websix_core_load(core, argv[3], error, sizeof(error))) {
        std::fprintf(stderr, "cannot load scene: %s\n", error);
        websix_core_destroy(core);
        return 1;
    }
    websix_scene* scene = nullptr;
    for (unsigned i = 0; i < 500 && websix_core_state(core) == WEBSIX_LOAD_LOADING; ++i) {
        collect(core, scene);
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    for (unsigned i = 0; i < 30; ++i) {
        websix_core_scroll(core, 150);
        std::this_thread::sleep_for(std::chrono::milliseconds(40));
        collect(core, scene);
    }
    for (unsigned i = 0; i < 200; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        collect(core, scene);
    }
    unsigned red = 0;
    bool wrong_scale = false;
    bool correct_dpr = !std::strcmp(websix_core_title(core), "dpr=2");
    if (scene && !*websix_scene_error(scene) && websix_scene_scroll_y(scene) >= 4000) {
        auto* layers = websix_scene_layers(scene);
        for (unsigned i = 0; i < websix_scene_layer_count(scene); ++i) {
            for (unsigned j = 0; j < layers[i].tile_count; ++j) {
                const auto& tile = layers[i].tiles[j];
                wrong_scale |= tile.scale != 2.5f;
                for (unsigned y = 0; y < tile.height; ++y) {
                    for (unsigned x = 0; x < tile.width; ++x) {
                        auto* p = tile.pixels + y * tile.row_bytes + x * 4;
                        red += p[0] == 0 && p[1] == 0 && p[2] == 255 && p[3] == 255;
                    }
                }
            }
        }
    }
    if (!red)
        std::fprintf(stderr, "no red image pixels in the scrolled native scene\n");
    if (wrong_scale || !correct_dpr)
        std::fprintf(stderr, "expected 2.5x tiles and 2x device pixel ratio, title was %s\n", websix_core_title(core));
    websix_scene_release(scene);
    websix_core_destroy(core);
    return red && !wrong_scale && correct_dpr ? 0 : 1;
}

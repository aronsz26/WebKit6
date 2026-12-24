#pragma once

#include "YozoraScene.h"
#include "yozora_core.h"
#include <memory>

namespace Yozora {

// owns a bounded queue and immutable Skia data, no worker operation enters WebCore
class Raster {
public:
    // raster_threads: 0 shares the process painting threads (two on a two core phone, YOZORA_RASTER_THREADS),
    // 1 paints on the raster thread alone, more make an own pool that wide, for tests
    explicit Raster(size_t byte_limit, unsigned raster_threads = 0);
    ~Raster();
    void submit(std::shared_ptr<const Scene>);
    // gives the speed of the page in points a second
    float scroll(int y, uint64_t revision = 0);
    // a page that moved and changed nothing else: the scene submitted last stays, its place follows as with a scene of that revision
    void follow(int y, uint64_t revision);
    void reset();
    // frees the tiles that the last pass did not use and keeps what it made, for a first warning about memory
    void trimUnused();
    bool pending() const;
    std::string error() const;
    yozora_scene* takeScene();
    bool takeFrame(yozora_frame&);
    void statistics(yozora_core_stats&) const;
    // for tests: as on a phone that takes this many nanoseconds for a pixel, 0 measures
    void pretendPixelCost(float);
private:
    struct State;
    std::unique_ptr<State> m_state;
};

}

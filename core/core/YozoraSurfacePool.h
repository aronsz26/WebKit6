#pragma once

#include <cstddef>
#include <pthread.h>
#include <vector>

namespace Yozora {

// memory that the processor paints into and the compositor of the system shows without a copy (IOSurface). it is a private framework before ios 11
// and is looked up at run time, without it the pool gives nothing and tiles stay images. making one costs a call into the kernel, so those
// the screen has let go of are used again
class SurfacePool {
public:
    struct Entry {
        void* surface;
        void* pixels;
        size_t row_bytes;
        unsigned width, height;
    };

    static SurfacePool& singleton();
    // locked for the processor, NULL for a small tile, on a phone without the framework or when memory is out. it may be larger than asked for,
    // what was painted lies in its top left corner
    Entry* take(unsigned width, unsigned height);
    // the pixels are ready for the compositor
    void painted(Entry*, unsigned width, unsigned height);
    // the image over the pixels is gone, the compositor may still show them
    void give(Entry*);
    // lets go of what waits to be used again
    void trim();

private:
    SurfacePool();

    pthread_mutex_t m_lock = PTHREAD_MUTEX_INITIALIZER;
    std::vector<Entry*> m_free;
    size_t m_freeBytes { 0 };
};

}

#include "config.h"
#include "YozoraSurfacePool.h"

#if defined(__APPLE__) && (defined(__arm__) || defined(__arm64__))

#include <CoreFoundation/CoreFoundation.h>
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include "yozora_core.h"
#include "../yozora_log.h"

#if defined(__arm__)
// page.c of mimalloc
extern "C" int yozora_address_drop(void);
#else
static int yozora_address_drop() { return 0; }
#endif

namespace Yozora {
namespace {

// under this an image costs less than a surface, which takes whole pages and an entry in the kernel
constexpr size_t smallestBytes = 32 * 1024;
static unsigned yozora_device_memory()
{
    yozora_device device;
    yozora_device_info(&device);
    return device.memory_mb;
}

// what waits to be used again. a fling gives tiles back in bursts
static size_t idleLimit()
{
    static size_t bytes = [] { auto* wanted = std::getenv("YOZORA_IDLE_MB"); return static_cast<size_t>(wanted ? std::atoi(wanted) : yozora_device_memory() > 512 ? 12 : 4) * 1024 * 1024; }();
    return bytes;
}
// the sampler of the PowerVR SGX reads rows of a multiple of 32 pixels
constexpr unsigned rowPixels = 32;

struct Functions {
    CFTypeRef (*create)(CFDictionaryRef) { nullptr };
    int (*lock)(CFTypeRef, uint32_t, uint32_t*) { nullptr };
    int (*unlock)(CFTypeRef, uint32_t, uint32_t*) { nullptr };
    void* (*base)(CFTypeRef) { nullptr };
    size_t (*rowBytes)(CFTypeRef) { nullptr };
    unsigned char (*inUse)(CFTypeRef) { nullptr };
    const CFStringRef* width { nullptr };
    const CFStringRef* height { nullptr };
    const CFStringRef* elementBytes { nullptr };
    const CFStringRef* rowBytesKey { nullptr };
    const CFStringRef* format { nullptr };
    bool usable { false };
};

const Functions& functions()
{
    static const Functions found = [] {
        Functions f;
        if (std::getenv("YOZORA_NO_SURFACES"))
            return f;
        void* library = dlopen("/System/Library/PrivateFrameworks/IOSurface.framework/IOSurface", RTLD_LAZY);
        if (!library)
            return f;
        auto find = [&](auto& place, const char* name) {
            place = reinterpret_cast<std::remove_reference_t<decltype(place)>>(dlsym(library, name));
            return place != nullptr;
        };
        f.usable = find(f.create, "IOSurfaceCreate") && find(f.lock, "IOSurfaceLock") && find(f.unlock, "IOSurfaceUnlock")
            && find(f.base, "IOSurfaceGetBaseAddress") && find(f.rowBytes, "IOSurfaceGetBytesPerRow") && find(f.inUse, "IOSurfaceIsInUse")
            && find(f.width, "kIOSurfaceWidth") && find(f.height, "kIOSurfaceHeight") && find(f.elementBytes, "kIOSurfaceBytesPerElement")
            && find(f.rowBytesKey, "kIOSurfaceBytesPerRow") && find(f.format, "kIOSurfacePixelFormat");
        return f;
    }();
    return found;
}

size_t bytesOf(const SurfacePool::Entry& entry) { return entry.row_bytes * entry.height; }

void destroy(SurfacePool::Entry* entry)
{
    CFRelease(entry->surface);
    delete entry;
}

}

SurfacePool::SurfacePool() = default;

SurfacePool& SurfacePool::singleton()
{
    // never destroyed, images of the last scene go after it
    static SurfacePool* pool = new SurfacePool;
    return *pool;
}

SurfacePool::Entry* SurfacePool::take(unsigned width, unsigned height)
{
    auto& f = functions();
    if (!f.usable || static_cast<size_t>(width) * height * 4 < smallestBytes)
        return nullptr;
    static const bool trace = std::getenv("YOZORA_POOL_TRACE");
    static unsigned asked, made, held, used; // trace only
    // the boxes of a page are 640, 626, 576, 544 pixels wide. with a stock for each of them half of the tiles of a fling had to be made while others
    // lay there unused, and the kernel takes some milliseconds for one. up to a quarter more is given away for the common size
    unsigned roomWidth = (width + 127) / 128 * 128, roomHeight = (height + 63) / 64 * 64;
    if (static_cast<uint64_t>(roomWidth) * roomHeight * 4 > static_cast<uint64_t>(width) * height * 5) {
        roomWidth = width;
        roomHeight = height;
    }
    Entry* entry = nullptr;
    pthread_mutex_lock(&m_lock);
    for (size_t i = 0; i < m_free.size(); ++i) {
        auto* candidate = m_free[i];
        // a layer that shows the surface holds a reference, the render server marks it as used until its next frame is out
        if (candidate->width != roomWidth || candidate->height != roomHeight)
            continue;
        if (CFGetRetainCount(candidate->surface) != 1 || f.inUse(candidate->surface)) {
            if (trace)
                ++(CFGetRetainCount(candidate->surface) != 1 ? held : used);
            continue;
        }
        entry = candidate;
        m_freeBytes -= bytesOf(*candidate);
        m_free.erase(m_free.begin() + i);
        break;
    }
    pthread_mutex_unlock(&m_lock);
    if (!entry) {
        int32_t values[] { static_cast<int32_t>(roomWidth), static_cast<int32_t>(roomHeight), 4, static_cast<int32_t>((roomWidth + rowPixels - 1) / rowPixels * rowPixels * 4), 'BGRA' };
        const void* keys[] { *f.width, *f.height, *f.elementBytes, *f.rowBytesKey, *f.format };
        const void* numbers[5];
        for (int i = 0; i < 5; ++i)
            numbers[i] = CFNumberCreate(nullptr, kCFNumberSInt32Type, &values[i]);
        auto properties = CFDictionaryCreate(nullptr, keys, numbers, 5, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        auto surface = f.create(properties);
        if (!surface) {
            // no addresses left for it: first what lies around, then the reserve
            trim();
            surface = f.create(properties);
        }
        if (!surface && yozora_address_drop())
            surface = f.create(properties);
        CFRelease(properties);
        for (auto* number : numbers)
            CFRelease(number);
        if (!surface) {
            static bool told = false;
            if (!told)
                yozora_log(YOZORA_LOG_ERROR, "raster", "no surface of %u by %u pixels, tiles are images", width, height);
            told = true;
            return nullptr;
        }
        ++made;
        if (trace) {
            pthread_mutex_lock(&m_lock);
            unsigned same = 0, wider = 0;
            for (auto* other : m_free)
                ++(other->width == roomWidth && other->height == roomHeight ? same : wider);
            yozora_log(YOZORA_LOG_INFO, "pool", "new %u by %u, free %zu of them same %u other %u, %zu kb", width, height, m_free.size(), same, wider, m_freeBytes >> 10);
            pthread_mutex_unlock(&m_lock);
        }
        entry = new Entry { const_cast<void*>(surface), nullptr, f.rowBytes(surface), roomWidth, roomHeight };
    }
    if (trace && ++asked % 50 == 0)
        yozora_log(YOZORA_LOG_INFO, "pool", "asked %u made %u held %u used %u free %zu, now %u by %u", asked, made, held, used, m_free.size(), width, height);
    if (f.lock(entry->surface, 0, nullptr)) {
        destroy(entry);
        return nullptr;
    }
    entry->pixels = f.base(entry->surface);
    if (!entry->pixels) {
        f.unlock(entry->surface, 0, nullptr);
        destroy(entry);
        return nullptr;
    }
    return entry;
}

void SurfacePool::painted(Entry* entry, unsigned width, unsigned height)
{
    // the surface may be larger than what was painted. the compositor mixes neighbours when a page is zoomed, so the edge goes on for one pixel
    auto* rows = static_cast<uint8_t*>(entry->pixels);
    if (width < entry->width) {
        for (unsigned y = 0; y < height; ++y) {
            auto* row = reinterpret_cast<uint32_t*>(rows + y * entry->row_bytes);
            row[width] = row[width - 1];
        }
    }
    if (height < entry->height)
        std::memcpy(rows + height * entry->row_bytes, rows + (height - 1) * entry->row_bytes, std::min<size_t>(width + 1, entry->width) * 4);
    functions().unlock(entry->surface, 0, nullptr);
}

void SurfacePool::give(Entry* entry)
{
    std::vector<Entry*> surplus;
    pthread_mutex_lock(&m_lock);
    m_free.push_back(entry);
    m_freeBytes += bytesOf(*entry);
    while (m_freeBytes > idleLimit() && !m_free.empty()) {
        surplus.push_back(m_free.front());
        m_freeBytes -= bytesOf(*m_free.front());
        m_free.erase(m_free.begin());
    }
    pthread_mutex_unlock(&m_lock);
    for (auto* old : surplus)
        destroy(old);
}

void SurfacePool::trim()
{
    std::vector<Entry*> all;
    pthread_mutex_lock(&m_lock);
    all.swap(m_free);
    m_freeBytes = 0;
    pthread_mutex_unlock(&m_lock);
    for (auto* entry : all)
        destroy(entry);
}

}

#endif

#include "config.h"
#include "FontManagerWebSix.h"

#include <atomic>
#include <cstdio>
#include <string>
#include <thread>
#include <wtf/Lock.h>
#include <wtf/NeverDestroyed.h>

namespace WebCore {

static Lock font_lock;
static NeverDestroyed<sk_sp<SkFontMgr>> font_manager WTF_GUARDED_BY_LOCK(font_lock);

static std::thread& font_thread()
{
    static NeverDestroyed<std::thread> thread;
    return thread.get();
}
static std::atomic<bool> fonts_loading { false };

static void wait_for_fonts()
{
    if (!fonts_loading.load(std::memory_order_acquire))
        return;
    static Lock join_lock;
    Locker locker { join_lock };
    if (font_thread().joinable())
        font_thread().join();
    fonts_loading.store(false, std::memory_order_release);
}

// the catalog is read on a thread of its own while the core thread makes the rest of the engine. whoever needs a font first waits for it
void startWebSixFonts(const char* directory)
{
    font_thread() = std::thread([path = std::string(directory)] {
        char error[256] = { 0 };
        if (!initializeWebSixFonts(path.c_str(), error, sizeof error))
            std::fprintf(stderr, "webkit6: %s\n", error);
    });
    fonts_loading.store(true, std::memory_order_release);
}

bool initializeWebSixFonts(const char* directory, char* error, size_t capacity)
{
    Locker locker { font_lock };
    if (font_manager.get()) {
        if (error && capacity)
            snprintf(error, capacity, "font catalog is already initialized");
        return false;
    }
    auto manager = createWebSixFontManager(directory, error, capacity);
    if (!manager)
        return false;
    // all WebCore font caches share one immutable catalog selected before page creation
    font_manager.get() = std::move(manager);
    return true;
}

sk_sp<SkFontMgr> websixFontManager()
{
    wait_for_fonts();
    Locker locker { font_lock };
    return font_manager.get();
}

}

#include "config.h"
#include <wtf/CPUTime.h>
#include "WebSixCoreInternal.h"
#include "WebSixScene.h"
#include "WebSixCookies.h"
#include "WebSixCoreThread.h"
#include "../websix_log.h"
#include "../websix_address.h"
#include "../websix_signin.h"
#include "WebSixSites.h"
#include "WebSixScriptLimits.h"
#include "WebSixStorage.h"
#include "WebSixBytecodeCache.h"
#include "WebSixPrivateSession.h"
#include "WebSixHttpCache.h"
#include "WebSixIDB.h"
#include "WebSixCacheStorage.h"
#include "WebSixLoaderStrategy.h"
#include "CurlContext.h"
#include "CurlSSLHandle.h"
#include "CurlSSLVerifier.h"
#include "CommonVM.h"
#include "Document.h"
#include "DocumentMarker.h"
#include "DocumentMarkerController.h"
#include "FindRevealAlgorithms.h"
#include "CharacterRange.h"
#include "CompositionHighlight.h"
#include "Editor.h"
#include "Element.h"
#include "FocusController.h"
#include "FrameSelection.h"
#include "HTMLAreaElement.h"
#include "HTMLCanvasElement.h"
#include "HTMLFieldSetElement.h"
#include "HTMLFormControlElement.h"
#include "HTMLFrameOwnerElement.h"
#include "HTMLLabelElement.h"
#include "HTMLMediaElement.h"
#include "NodeInlines.h"
#include "HTMLInputElement.h"
#include "HTMLTextAreaElement.h"
#include "HTMLTextFormControlElement.h"
#include "HandleUserInputEventResult.h"
#include "PlatformKeyboardEvent.h"
#include "PlatformMouseEvent.h"
#include "PlatformTouchEvent.h"
#include "PointerCaptureController.h"
#include "PointerEventTypeNames.h"
#include "PlatformTouchPoint.h"
#include "RemoteFrameGeometryTransformer.h"
#include "WindowsKeyboardCodes.h"
#include "websix_budget.h"
#include "websix_keys.h"
#include "websix_zoom.h"
#include "DocumentView.h"
#include "EventHandler.h"
#include "FontManagerWebSix.h"
#include "FrameLoadRequest.h"
#include "ResourceResponse.h"
#include "SharedBuffer.h"
#include "SubstituteData.h"
#include "FrameLoader.h"
#include "FormData.h"
#include "CommonVM.h"
#include "WebSixDownloads.h"
#include "NavigationAction.h"
#include "ResourceRequest.h"
#include "HitTestResult.h"
#include "LocalFrameInlines.h"
#include "LocalFrameView.h"
#include "CachedResource.h"
#include "MemoryCache.h"
#include "MemoryRelease.h"
#include "WorkerThread.h"
#include "PerformanceLogging.h"
#include "MediaProducer.h"
#include "PageConfiguration.h"
#include "PlatformScreen.h"
#include "RenderBox.h"
#include "ContainerNodeInlines.h"
#include "RenderBoxInlines.h"
#include "RenderLayer.h"
#include "RenderLayerScrollableArea.h"
#include "ScrollableArea.h"
#include "HitTestRequest.h"
#include "RenderObjectInlines.h"
#include "HitTestResult.h"
#include "TextGranularity.h"
#include "VisiblePosition.h"
#include "VisibleSelection.h"
#include "ProcessWarming.h"
#include "ResourceRequest.h"
#include "Settings.h"
#include <JavaScriptCore/DeferGCInlines.h>
#include <JavaScriptCore/HeapSnapshotBuilder.h>
#include <wtf/FilePrintStream.h>
#include <JavaScriptCore/InitializeThreading.h>
#include <JavaScriptCore/ExecutableAllocator.h>
#include <JavaScriptCore/Options.h>
#include <JavaScriptCore/JSLock.h>
#include <JavaScriptCore/VM.h>
#include <JavaScriptCore/Watchdog.h>
#include <wtf/MainThread.h>
#include <wtf/RAMSize.h>
#include <wtf/RunLoop.h>
#include <wtf/Scope.h>
#include <wtf/text/StringBuilder.h>
#include <wtf/MonotonicTime.h>
#include <wtf/Seconds.h>
#include <wtf/WallTime.h>
#include <skia/core/SkGraphics.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <sys/mman.h>
#include <sys/stat.h>
#if defined(__APPLE__)
#include <mach/mach.h>
#include <sys/sysctl.h>
#endif
#include <unistd.h>

namespace WebCore {
// from the patch webkit-ios6-scrollers
void websixAreaMoves(RenderLayerScrollableArea&);
extern Seconds (*websixStyleDelay)(Document&);
}

using namespace WebCore;
using namespace WTF::StringLiterals;

// milliseconds since the first message, to see where a page load spends its time
static long long log_time_ms()
{
    static MonotonicTime start = MonotonicTime::now();
    return static_cast<long long>((MonotonicTime::now() - start).milliseconds());
}

void websix_core_message(websix_core& core, const char* utf8)
{
    // an ASCIILiteral with Cyrillic bytes would be read as Latin-1, so fixed messages stay plain UTF-8
    std::snprintf(core.status, sizeof(core.status), "%s", utf8);
    std::fprintf(stderr, "webkit6: [%6lld ms] %s\n", log_time_ms(), core.status);
}

void websix_core_message(websix_core& core, const WTF::String& message)
{
    auto text = message.left(160).utf8();
    std::snprintf(core.status, sizeof(core.status), "%s", text.data());
    std::fprintf(stderr, "webkit6: [%6lld ms] %s\n", log_time_ms(), core.status);
}

// style resolution of the first empty document reads the screen, so it must exist before the page
static std::atomic<unsigned> screen_width { 0 }, screen_height { 0 };
extern "C" void websix_set_screen_size(unsigned width, unsigned height)
{
    screen_width = width;
    screen_height = height;
}

static void update_screen(unsigned width, unsigned height)
{
    // the glass, not the part of it that bars and keyboard leave to the page
    if (screen_width && screen_height) {
        width = screen_width;
        height = screen_height;
    }
    ScreenData data;
    data.screenRect = { 0, 0, static_cast<float>(width), static_cast<float>(height) };
    data.screenAvailableRect = data.screenRect;
    data.screenDepth = 24;
    data.screenDepthPerComponent = 8;
    ScreenProperties properties;
    properties.primaryDisplayID = 1;
    properties.screenDataMap.add(1, data);
    PlatformScreen::updateSingletonProperties(WTF::move(properties));
}

extern "C" void websix_device_info(websix_device* device)
{
    if (!device)
        return;
    unsigned cores = 1;
    unsigned long long memory = 256ull * 1024 * 1024;
#if defined(__APPLE__)
    int count = 0;
    size_t size = sizeof(count);
    if (!sysctlbyname("hw.ncpu", &count, &size, nullptr, 0) && count > 0)
        cores = static_cast<unsigned>(count);
    uint64_t bytes = 0;
    size = sizeof(bytes);
    // 32-bit ios 5 and 6 answer hw.memsize with eight bytes like the later systems
    if (!sysctlbyname("hw.memsize", &bytes, &size, nullptr, 0) && bytes)
        memory = bytes;
#else
    long count = sysconf(_SC_NPROCESSORS_ONLN);
    if (count > 0)
        cores = static_cast<unsigned>(count);
    long pages = sysconf(_SC_PHYS_PAGES), page = sysconf(_SC_PAGESIZE);
    if (pages > 0 && page > 0)
        memory = static_cast<unsigned long long>(pages) * static_cast<unsigned long long>(page);
#endif
    if (const char* value = std::getenv("WEBSIX_DEVICE_CORES"))
        cores = std::max(1, std::atoi(value));
    if (const char* value = std::getenv("WEBSIX_DEVICE_MEMORY_MB"))
        memory = static_cast<unsigned long long>(std::max(64, std::atoi(value))) * 1024 * 1024;
    device->cores = cores;
    device->memory_mb = static_cast<unsigned>(memory / (1024 * 1024));
}

// the phones go from 128 MB and one core (iPhone 3GS) to 6 GB and more: caches, the growth of the script heap, the optimizing compiler and the reach of
// tiles follow the memory (the table is core/websix_budget.c)
static websix_memory_limits memory_limits()
{
    websix_device device;
    websix_device_info(&device);
    websix_memory_limits limits;
    websix_memory_limits_for(device.memory_mb, &limits);
    return limits;
}

// the 32-bit phones of ios 5 and 6: up to 1 GB and two cores
static bool small_phone()
{
    static const bool small = [] {
        websix_device device;
        websix_device_info(&device);
        return device.memory_mb < 1700;
    }();
    return small;
}

// the next pass brings the style up to date anyway, the timer of the document is for a page no pass is due for
static Seconds style_delay(Document& document)
{
    RefPtr page = document.page();
    auto* core = page ? websix_core_for_page(page.get()) : nullptr;
    if (!core || core->state != WEBSIX_LOAD_LOADING || !core->next_loading_pass)
        return 0_s;
    return std::max(0_s, core->next_loading_pass - MonotonicTime::now()) + 50_ms;
}

static unsigned device_cores()
{
    websix_device device;
    websix_device_info(&device);
    return device.cores;
}

// where the bytecode cache lives, set by the interface thread before the first core and opened by the core thread once WTF runs
static std::string& bytecode_cache_directory()
{
    static std::string directory;
    return directory;
}

static uint64_t& bytecode_cache_limit()
{
    static uint64_t limit = 0;
    return limit;
}

// fonts, strategies and the root file exist once per process and every tab core reuses them. the shared vm
// and the moment the core thread last finished a pass, which the interface thread reads to spot a page that
// does not answer
static std::atomic<JSC::VM*> script_vm { nullptr };
static std::atomic<long long> last_pass_ms { 0 };

static long long steady_ms()
{
    return static_cast<long long>(MonotonicTime::now().secondsSinceEpoch().milliseconds());
}

static std::atomic<int> jit_requested { 1 };

extern "C" void websix_set_jit_requested(int enabled)
{
    jit_requested = enabled ? 1 : 0;
}

extern "C" void websix_jit_info_read(websix_jit_info* info)
{
    if (!info)
        return;
    *info = { };
    info->requested = jit_requested.load();
    info->forced_off = std::getenv("WEBSIX_NO_JIT") ? 1 : 0;
#if ENABLE(JIT)
    info->compiled = 1;
    info->active = JSC::Options::useJIT() ? 1 : 0;
#if ENABLE(DFG_JIT)
    info->dfg = info->active && JSC::Options::useDFGJIT() ? 1 : 0;
#endif
    info->regexp = info->active && JSC::Options::useRegExpJIT() ? 1 : 0;
    info->concurrent = info->active && JSC::Options::useConcurrentJIT() ? 1 : 0;
#if ENABLE(FTL_JIT)
    info->ftl = info->active && info->dfg && JSC::Options::useFTLJIT() ? 1 : 0;
#endif
    if (info->active) {
        info->pool_used = JSC::ExecutableAllocator::committedByteCount();
        // the size ExecutableAllocator.cpp reserves for this cpu when the option is not set (jump islands are on for thumb2 and arm64)
        constexpr unsigned long long megabyte = 1024ULL * 1024;
#if CPU(ARM64)
        info->pool_size = 512 * megabyte;
#elif CPU(ARM_THUMB2)
        info->pool_size = 32 * megabyte;
#else
        info->pool_size = 0;
#endif
        if (JSC::Options::jitMemoryReservationSize())
            info->pool_size = JSC::Options::jitMemoryReservationSize();
    }
#endif
}

static void initialize_javascript_on_core()
{
    // without a jit the vm runs in mini mode: every collection is full and the heap may grow only 20% over
    // live size, so a page with 20 to 30 MB of live script data collects every 5 MB of allocation (43
    // collections where 1.5 needs 21 in tests/js/gc-churn.html)
    auto limits = memory_limits();
    JSC::initialize([limits] {
        JSC::Options::miniVMHeapGrowthFactor() = limits.heap_growth_percent / 100.0;
#if ENABLE(JIT)
        // the jit is off by default on 32-bit. a phone that refuses the executable mapping makes
        // JavaScriptCore switch it off while the allocator starts, so nothing is probed here: ios allows one
        // MAP_JIT mapping per process even after munmap and a probe used it up, leaving the real code pool
        // without memory and every script in the interpreter
        bool jit = !std::getenv("WEBSIX_NO_JIT") && jit_requested.load();
        JSC::Options::useJIT() = jit;
#if CPU(ARM_THUMB2)
        // 32 mb of the 760 mb of addresses were set aside and an hour of browsing on a 4S filled one of them
        websix_device device;
        websix_device_info(&device);
        if (device.memory_mb && device.memory_mb < 900 && !JSC::Options::jitMemoryReservationSize())
            JSC::Options::jitMemoryReservationSize() = 12 * 1024 * 1024;
#endif
#if ENABLE(WEBASSEMBLY)
        // the first call from a script into a webassembly function aborted the core on an iPad mini 2 (ios 12.5.7, A7, no jit) 1 s after the
        // launch of economist.com and ebay.com, every launch: operationJSToWasmEntryWrapperBuildReturnFrame read the signature of the callee
        // as a function and the variant held another alternative, std::terminate. the interpreter entry is what runs without the jit, so
        // the page sees no WebAssembly and takes its fallback. JSC_useWasm in the environment still decides when it is set
        if (!jit && !std::getenv("JSC_useWasm"))
            JSC::Options::useWasm() = false;
#endif
#if ENABLE(DFG_JIT)
        // upstream leaves DFG off on 32-bit even when the port builds it
        if (!std::getenv("JSC_useDFGJIT"))
            JSC::Options::useDFGJIT() = jit;
#endif
        // the regexp jit passes the script tests on the armv7 baseline build and runs regexps 5 times faster
        JSC::Options::useRegExpJIT() = jit;
#if ENABLE(FTL_JIT)
        // the optimizing compiler needs memory and time that a small phone has not got, JSC_useFTLJIT in the environment still decides when it is set
        if (!std::getenv("JSC_useFTLJIT"))
            JSC::Options::useFTLJIT() = jit && limits.ftl;
#endif
#if CPU(ARM_THUMB2)
        // two armv7 crashes of 1.3.0 on an iPad 4 (ios 10.3.3) ended in generated code: one read at 0x64 inside optimized code, one jumped to the
        // first byte of a page that was not executable, both from a call out of the interpreter into a function. the dfg compiler thread and the
        // collector are the two writers of that memory besides the script thread, so on this cpu a function is compiled on the thread that runs it.
        // JSC_useConcurrentJIT in the environment still decides when it is set
        if (!std::getenv("JSC_useConcurrentJIT"))
            JSC::Options::useConcurrentJIT() = false;
#endif
#endif
    });
#if ENABLE(JIT)
    if (!JSC::Options::useJIT())
        std::fprintf(stderr, "webkit6: the jit is off (WEBSIX_NO_JIT or no executable memory), scripts run in the interpreter\n");
#endif
}

void websix_initialize_javascript(void)
{
    // WTF must register the core thread first, before UIKit reserves executable memory
    WebSixCoreThread::call([] { initialize_javascript_on_core(); });
}

// page.c of mimalloc
#if defined(__APPLE__) && defined(__arm__)
extern "C" int websix_address_room(void);
extern "C" int websix_address_drop(void);

// new() of the system heap wants 8 mb of addresses at a time and ended the app when there were none, the reserve helps here too
static std::atomic<int> new_failed { 0 };
static void room_for_new()
{
    if (websix_address_drop())
        new_failed = 0;
    else if (++new_failed > 20)
        std::set_new_handler(nullptr);
    else
        usleep(1000);
}
static void watch_new()
{
    new_failed = 0;
    std::set_new_handler(room_for_new);
}
#else
static int websix_address_room() { return 2; }
static void watch_new() { }
#endif

static bool initialize_process(const char* fonts, const char* roots, char* error, size_t capacity)
{
    static bool ready = false;
    if (ready)
        return true;
    struct stat info;
    if (!fonts || !roots || stat(roots, &info) || !S_ISREG(info.st_mode) || info.st_size < 1 || info.st_size > 1024 * 1024) {
        std::snprintf(error, capacity, "Не найден набор корневых сертификатов");
        return false;
    }
    static bool failed = false;
    if (failed) {
        std::snprintf(error, capacity, "cannot read the fonts");
        return false;
    }
    startWebSixFonts(fonts);
    auto limits = memory_limits();
    initialize_javascript_on_core();
    WTF::initializeMainThread();
    // the termination exception that ends a script is created together with the watchdog
    {
        Ref vm = commonVM();
        JSC::JSLockHolder lock(vm.get());
        vm->ensureWatchdog();
        script_vm = vm.ptr();
    }
    WebSixScriptLimits::installTimeLimit();
    if (small_phone())
        websixStyleDelay = style_delay;
    // the page itself is drawn 30 times a second there, scrolling is the work of the interface and keeps the rate of the screen
    if (small_phone())
        WebSixCoreThread::setTickInterval(33333);
    WebSixCoreThread::attachRunLoop();
    // phones with 512 MB share the smaller cache budget, their live DOM and script heaps need the remaining memory
    size_t bytecode_pending = limits.bytecode_pending_mb;
    if (!bytecode_cache_directory().empty() && !WebSixBytecodeCache::open(String::fromUTF8(bytecode_cache_directory()), bytecode_cache_limit(), bytecode_pending * 1024 * 1024))
        std::fprintf(stderr, "webkit6: bytecode cache is off\n");
    installWebSixPlatformStrategies();
    ProcessWarming::prewarmGlobally();
    // decoded images share the process budget with scenes and the script heap
    size_t cache_mb = limits.resource_cache_mb;
    MemoryCache::singleton().setCapacities(0, cache_mb * 1024 * 1024 / 2, cache_mb * 1024 * 1024);
    SkGraphics::SetFontCacheLimit(static_cast<size_t>(limits.font_cache_kb) * 1024);
    CurlContext::singleton().sslHandle().setCACertPath(String::fromUTF8(roots));
#if CPU(ARM)
    // a 32-bit phone has no AES in hardware: ChaCha20 first, then AES with the short key. a server that decides itself is not affected. for TLS 1.3 the
    // order stands in the build of OpenSSL, scripts/build_web_deps.py
    CurlContext::singleton().sslHandle().setCipherList("DEFAULT:+AES:+AES256:+DHE:+kRSA"_s);
#endif
    websix_translate_set_roots(roots);
    websix_media_install();
    if (!websixFontManager()) {
        failed = true;
        std::snprintf(error, capacity, "cannot read the fonts");
        return false;
    }
    ready = true;
    websix_address_room();
    watch_new();
    WebSixCookies::start();
    return true;
}

// what the settings chose, copied under the lock because the interface thread sets it and the core thread applies it
static pthread_mutex_t options_lock = PTHREAD_MUTEX_INITIALIZER;
static websix_options page_options { 1, 100, 0, 0, 1, 0, 1, 0 };

static websix_options current_options()
{
    pthread_mutex_lock(&options_lock);
    auto copy = page_options;
    pthread_mutex_unlock(&options_lock);
    return copy;
}

// core thread only
void core_apply_options(websix_core& core)
{
    auto options = current_options();
    auto& settings = core.page->settings();
    settings.setScriptEnabled(options.javascript != 0 && !core.bare);
#if ENABLE(WEBGL)
    // open pages keep the contexts they have, the pages that ask next get none
    settings.setWebGLEnabled(options.webgl != 0);
#endif
    settings.setForcedPrefersReducedMotionAccessibilityValue(options.reduce_motion ? ForcedAccessibilityValue::On : ForcedAccessibilityValue::System);
    // the low power mode of WebCore runs animation frames at 30 a second instead of 60
    core.page->setLowPowerModeEnabledOverrideForTesting(options.reduce_motion ? std::optional<bool>(true) : std::nullopt);
    core.page->setUseColorAppearance(options.dark_appearance != 0, false);
    // Restricted is the lockdown mode of Apple systems, it denies every font that is not on a built-in list of hashes
    settings.setDownloadableBinaryFontTrustedTypes(options.web_fonts ? DownloadableBinaryFontTrustedTypes::Any : DownloadableBinaryFontTrustedTypes::None);
    if (RefPtr frame = core.page->localMainFrame())
        frame->setPageAndTextZoomFactors(core.page_zoom_percent / 100.0f, std::clamp(options.text_zoom_percent, 50, 200) / 100.0f);
    core.dirty = true;
}

// the cores of the process, touched only on the core thread
static Vector<websix_core*>& live_cores()
{
    static NeverDestroyed<Vector<websix_core*>> list;
    return list.get();
}

// core thread only: a core that was destroyed while a request for it waited is not run
bool websix_core_is_live(websix_core* core)
{
    return live_cores().contains(core);
}

void websix_for_each_core(const std::function<void(websix_core&)>& visit)
{
    for (auto* core : live_cores())
        visit(*core);
}

static bool core_thread_tick();
static void tell_full_height(websix_core&);

static websix_core* core_create(const char* fonts, const char* roots, char* error, size_t capacity)
{
    if (!initialize_process(fonts, roots, error, capacity))
        return nullptr;
    update_screen(320, 480);
    auto* core = new websix_core;
    core->is_private = WebSixPrivateSession::active();
    // the pixel budget follows the device memory, a memory warning drops the cache and the scenes on top of that
    websix_device device;
    websix_device_info(&device);
    size_t raster_mb = websix_raster_budget_mb(device.memory_mb);
    if (auto* wanted = std::getenv("WEBSIX_RASTER_MB"))
        raster_mb = std::max(4, std::atoi(wanted));
    core->raster = std::make_unique<WebSix::Raster>(raster_mb * 1024 * 1024);
    if (websix_navigation_create(&core->navigation) != WEBSIX_OK) {
        delete core;
        std::snprintf(error, capacity, "Не хватает памяти для истории переходов");
        return nullptr;
    }
    core->page = Page::create(websix_page_configuration(*core));
    websix_geolocation_install(*core);
    websix_notification_install(*core);
    auto& settings = core->page->settings();
    // WebCore defaults these to off, the embedder owns them: without the first, no image request is ever made
    settings.setLoadsImagesAutomatically(true);
    settings.setScriptEnabled(true);
    settings.setScriptMarkupEnabled(true);
    settings.setJavaScriptCanOpenWindowsAutomatically(false);
    settings.setAcceleratedCompositingEnabled(true);
    settings.setAcceleratedCompositingForFixedPositionEnabled(true);
    settings.setForceCompositingMode(true);
    settings.setAsyncOverflowScrollingEnabled(true);
    // the storage provider keeps these in memory for the life of the tab, pages that read them no longer fail on null
    settings.setLocalStorageEnabled(true);
    // <a download>: without it a picture or text the page offers as a file was opened in its place
    settings.setDownloadAttributeEnabled(true);
    settings.setSessionStorageEnabled(true);
    settings.setNeedsSiteSpecificQuirks(true);
    // the default is 304 MB for a video, the page stops loading ahead at this
    if (small_phone())
        settings.setMaximumSourceBufferSize((ramSize() < 700 * MB ? 16 : 24) * MB);
    settings.setTextAreasAreResizable(false);
    // scripts of current sites probe these objects before anything else
    settings.setBeaconAPIEnabled(true);
    settings.setUserActivationAPIEnabled(true);
    settings.setAsyncClipboardAPIEnabled(true);
    settings.setVisualViewportAPIEnabled(true);
    // a date field opens the picker of the interface through the date chooser of the chrome client
    settings.setInputTypeDateEnabled(true);
    settings.setInputTypeDateTimeLocalEnabled(true);
    settings.setInputTypeMonthEnabled(true);
    settings.setInputTypeTimeEnabled(true);
    settings.setInputTypeWeekEnabled(true);
    settings.setInputTypeColorEnabled(true);
    settings.setCompressionStreamEnabled(true);
    // without coop webcore leaves crossOriginIsolated out, a page that just reads it throws
    settings.setCrossOriginOpenerPolicyEnabled(true);
    settings.setCrossOriginEmbedderPolicyEnabled(true);
#if ENABLE(WEBGL)
    // the context is made over the OpenGL ES of the system (core/webgl), WebCore keeps the preference off by
    // default. the option is applied by core_apply_options, a page that starts before it runs must not get a
    // context the setting refused
    settings.setWebGLEnabled(current_options().webgl != 0);
#endif
#if ENABLE(WEB_AUDIO)
    // AudioDestinationWebSix feeds the sound device of the port, WebCore keeps the preference off by default
    settings.setWebAudioEnabled(true);
#endif
#if ENABLE(OFFSCREEN_CANVAS)
    // the canvas of a page can hand its drawing to an OffscreenCanvas on the page thread, WebCore keeps the preference off by default
    settings.setOffscreenCanvasEnabled(!small_phone());
#endif
#if ENABLE(MEDIA_SOURCE)
    // WebSixMediaSource.cpp turns what a page appends into the HLS stream of the system player, WebCore keeps
    // the preference off by default
    settings.setMediaSourceEnabled(true);
#endif
    // the databases of sites come from the provider of the page configuration
    settings.setIndexedDBAPIEnabled(true);
    // the caches of sites come from the provider of the page configuration too (WebSixCacheStorage.cpp), WebCore keeps
    // the preference off by default and without it a page has no caches object
    settings.setCacheAPIEnabled(true);
    // WebSixNotifications.cpp is the client: permission is asked once per site and what a page shows reaches
    // the interface
    settings.setNotificationsEnabled(!small_phone());
    // WebSixGeolocation.cpp is the client, without one getCurrentPosition from google maps reaches a null
    // controller and aborts the core thread
    settings.setGeolocationAPIEnabled(true);
    // photos are decoded at the size they are drawn, a 12 megapixel frame needs 48 MB at full size
    settings.setImageSubsamplingEnabled(true);
    settings.setMinimumFontSize(9);
    settings.setDefaultFontSize(16);
    // the parser keeps the thread up to 500 ms before it lets a pass, tap or timer through, on these phones
    // that is half a second without any of them
    settings.setMaxParseDuration(0.1);
    // a second core decodes large and animated pictures while the first runs the page
    bool spare_core = device_cores() > 1;
    settings.setLargeImageAsyncDecodingEnabled(spare_core);
    settings.setAnimatedImageAsyncDecodingEnabled(spare_core);
    // pictures far below the view load when the page comes near them
    settings.setLazyImageLoadingEnabled(true);
    // WebCore timers run it and the loader already fetches a prefetched resource through the same path as any
    // other. preconnect stays off, the loader strategy has no connection to warm and answers it with an error
    settings.setRequestIdleCallbackEnabled(true);
    // on a slow phone what the next page may need is fetched when it is needed
    settings.setLinkPrefetchEnabled(!small_phone());
    // it matches every link of the page again after each script and maps memory for each match. krone.at spent 10 s on it
    // off everywhere: with every new link webcore compares all links of the page with all rules and compiles their patterns anew. krone.at
    // took 9.2 s to load on an iphone se with it and 2.3 s without
    settings.setSpeculationRulesPrefetchEnabled(false);
    // a page may ask for the full screen player, the chrome client answers for videos and for the containers that hold one
    settings.setFullScreenEnabled(true);
    // video plays inside the page, sound needs a tap and only a muted video starts alone. the stream is
    // fetched when the user asks, a feed of twenty videos must not open twenty players on a 512 MB phone
    settings.setAllowsInlineMediaPlayback(true);
    settings.setInlineMediaPlaybackRequiresPlaysInlineAttribute(false);
    settings.setRequiresUserGestureForVideoPlayback(true);
    settings.setInvisibleAutoplayNotPermitted(true);
    settings.setRequiresUserGestureForAudioPlayback(true);
    settings.setMediaDataLoadsAutomatically(false);
    core_apply_options(*core);
    RefPtr frame = core->page->localMainFrame();
    frame->setView(LocalFrameView::create(*frame, { 1, 1 }));
    // nothing holds this view, without a word webcore takes the whole page for hidden: animated pictures stop at their second frame
    frame->view()->setParentVisible(true);
    // the native page view scrolls the root, desktop scrollbar layers would consume width and repaint each drag
    frame->view()->setCanHaveScrollbars(false);
    frame->init();
    core->page->setIsVisible(true);
    core->page->setIsInWindow(true);
    // without an active and focused page no element takes focus and no caret is drawn
    core->page->focusController().setActive(true);
    core->page->focusController().setFocused(true);
    websix_core_message(*core, "Введите адрес страницы");
    live_cores().append(core);
    return core;
}

static void free_stuck_script();

extern "C" websix_core* websix_core_create(const char* fonts, const char* roots, char* error, size_t capacity)
{
    if (!error || !capacity)
        return nullptr;
    error[0] = 0;
    websix_core* core = nullptr;
    // every WebCore object lives on the core thread, the caller only waits for the first one to exist
    WebSixCoreThread::setTick(core_thread_tick);
    // a new tab would wait for ever behind a script of another one that does not end
    free_stuck_script();
    WebSixScriptLimits::tabWaits(true);
    WebSixCoreThread::call([&] {
        WebSixScriptLimits::tabWaits(false);
        core = core_create(fonts, roots, error, capacity);
    });
    return core;
}

extern "C" void websix_core_set_roots(const char* roots)
{
    struct stat info;
    if (!roots || stat(roots, &info) || !S_ISREG(info.st_mode) || info.st_size < 1 || info.st_size > 1024 * 1024)
        return;
    std::string path(roots);
    // the loader reads the path on the core thread, so it is changed there
    WebSixCoreThread::call([&] {
        CurlContext::singleton().sslHandle().setCACertPath(String::fromUTF8(path.c_str()));
        websix_translate_set_roots(path.c_str());
    });
}

websix_core* core_create_popup(websix_core& opener, LocalFrame& frame, bool keep_opener)
{
    // a window from an unload script had nobody to close it
    if (!websix_core_is_live(&opener))
        return nullptr;
    pthread_mutex_lock(&opener.lock);
    bool pending = opener.shared.popup != nullptr;
    pthread_mutex_unlock(&opener.lock);
    if (pending || opener.popup_depth >= 3 || live_cores().size() >= 8) {
        websix_core_message(opener, "Слишком много открытых окон");
        return nullptr;
    }
    char error[256] { };
    auto* child = core_create(nullptr, nullptr, error, sizeof(error));
    if (!child) {
        websix_core_message(opener, error);
        return nullptr;
    }
    child->popup_depth = opener.popup_depth + 1;
    child->desktop = opener.desktop;
    setWebSixDesktopPage(*child->page, child->desktop);
    if (keep_opener) {
        child->page->setGroupName(opener.page->groupName());
        opener.page->storageNamespaceProvider().cloneSessionStorageNamespaceForPage(*opener.page, *child->page);
        child->page->localMainFrame()->updateOpener(frame);
    }
    pthread_mutex_lock(&opener.lock);
    opener.shared.popup = child;
    pthread_mutex_unlock(&opener.lock);
    return child;
}

extern "C" websix_core* websix_core_take_popup(websix_core* core)
{
    if (!core)
        return nullptr;
    pthread_mutex_lock(&core->lock);
    auto* popup = std::exchange(core->shared.popup, nullptr);
    pthread_mutex_unlock(&core->lock);
    return popup;
}

extern "C" int websix_core_close_requested(websix_core* core)
{
    if (!core)
        return 0;
    pthread_mutex_lock(&core->lock);
    bool requested = core->shared.close_requested;
    pthread_mutex_unlock(&core->lock);
    return requested;
}

// core thread only: answers the held navigation, if any. a stale answer finds nothing
static void core_resolve_external(websix_core& core, PolicyAction action)
{
    if (auto decision = std::exchange(core.external_decision, nullptr))
        decision(action);
}

extern "C" void websix_core_expect_oauth(websix_core* core, const char* state)
{
    if (!core || !state || strlen(state) != 32)
        return;
    pthread_mutex_lock(&core->lock);
    core->shared.oauth_state = state;
    pthread_mutex_unlock(&core->lock);
}

bool core_offer_external(websix_core& core, const NavigationAction& action, const ResourceRequest& request, bool main_frame, bool may_wait, CompletionHandler<void(PolicyAction)>& decision)
{
    if (!current_options().external_links)
        return false;
    // a script that navigates on its own, a history step or a reload is not a person following a link; a button
    // handler that sets location arrives as NavigationType::Other with the gesture of the tap
    switch (action.type()) {
    case NavigationType::BackForward:
    case NavigationType::Reload:
    case NavigationType::FormResubmitted:
        return false;
    default:
        break;
    }
    auto text = request.url().string().utf8();
    // a completed OAuth form can redirect after the tap has expired
    if (main_frame && request.url().protocolIs("sc"_s)) {
        pthread_mutex_lock(&core.lock);
        if (!core.shared.oauth_state.empty()) {
            if (websix_signin_oauth_return(text.data(), core.shared.oauth_state.c_str())) {
                core.shared.external_url = text.data();
                core.shared.external_universal = false;
                core.shared.external_pending = true;
            }
            pthread_mutex_unlock(&core.lock);
            decision(PolicyAction::Ignore);
            return true;
        }
        pthread_mutex_unlock(&core.lock);
    }
    if (core.ask_navigation && !request.url().protocolIsInHTTPFamily() && websix_address_external(text.data(), nullptr) == WEBSIX_EXTERNAL_SCHEME) {
        bool person = action.type() == NavigationType::LinkClicked || action.processingUserGesture();
        pthread_mutex_lock(&core.lock);
        if (core.shared.external_calls.size() < 256)
            core.shared.external_calls.emplace_back(text.data(), person ? WEBSIX_NAVIGATION_LINK : WEBSIX_NAVIGATION_OTHER);
        pthread_mutex_unlock(&core.lock);
        decision(PolicyAction::Ignore);
        return true;
    }
    if (core.ask_navigation && main_frame && request.url().protocolIsInHTTPFamily()) {
        bool link = action.type() == NavigationType::LinkClicked || std::exchange(core.window_link, false) || action.processingUserGesture();
        if (!may_wait || std::exchange(core.quiet_navigation, false))
            return false;
        core_resolve_external(core, PolicyAction::Ignore);
        bool post = request.httpMethod() == "POST"_s;
        std::vector<uint8_t> sent;
        if (RefPtr body = post ? request.httpBody() : nullptr) {
            auto flat = body->flatten();
            sent.assign(flat.begin(), flat.end());
        }
        pthread_mutex_lock(&core.lock);
        core.shared.external_url = text.data();
        core.shared.external_universal = true;
        core.shared.external_post = post;
        core.shared.external_body = std::move(sent);
        core.shared.external_kind = action.type() == NavigationType::FormSubmitted ? WEBSIX_NAVIGATION_FORM : link ? WEBSIX_NAVIGATION_LINK : WEBSIX_NAVIGATION_OTHER;
        core.shared.external_pending = true;
        pthread_mutex_unlock(&core.lock);
        core.external_decision = WTF::move(decision);
        return true;
    }
    if (!action.processingUserGesture())
        return false;
    std::string page;
    if (auto* frame = core.page ? core.page->localMainFrame() : nullptr) {
        if (auto* document = frame->document())
            page = document->url().string().utf8().data();
    }
    auto kind = websix_address_external(text.data(), page.c_str());
    // universal links are for the page the person looks at, a frame inside it keeps its own navigation
    if (kind == WEBSIX_EXTERNAL_NONE || (kind == WEBSIX_EXTERNAL_UNIVERSAL && !main_frame))
        return false;
    core_resolve_external(core, PolicyAction::Ignore);
    bool universal = kind == WEBSIX_EXTERNAL_UNIVERSAL;
    pthread_mutex_lock(&core.lock);
    core.shared.external_url = text.data();
    core.shared.external_universal = universal;
    core.shared.external_kind = WEBSIX_NAVIGATION_LINK;
    core.shared.external_pending = true;
    pthread_mutex_unlock(&core.lock);
    if (universal)
        core.external_decision = WTF::move(decision);
    else
        decision(PolicyAction::Ignore);
    return true;
}

bool core_offer_redirect(websix_core& core, const NavigationAction& action, const URL& url)
{
    // only after a tap, a page must not open apps on its own
    if (!current_options().external_links || !action.processingUserGesture())
        return false;
    auto text = url.string().utf8();
    if (websix_address_external(text.data(), nullptr) != WEBSIX_EXTERNAL_SCHEME)
        return false;
    pthread_mutex_lock(&core.lock);
    core.shared.external_url = text.data();
    core.shared.external_universal = false;
    core.shared.external_kind = WEBSIX_NAVIGATION_LINK;
    core.shared.external_pending = true;
    pthread_mutex_unlock(&core.lock);
    core_nav_downloaded(core);
    return true;
}

extern "C" int websix_core_take_external(websix_core* core, char* url, size_t capacity, int* universal)
{
    if (!url || !capacity || !universal)
        return 0;
    url[0] = '\0';
    *universal = 0;
    if (!core)
        return 0;
    bool wanted = false, fits = false, held = false;
    pthread_mutex_lock(&core->lock);
    if (core->shared.external_pending) {
        wanted = true;
        core->shared.external_pending = false;
        held = core->shared.external_universal;
        fits = core->shared.external_url.size() < capacity;
        if (fits) {
            std::memcpy(url, core->shared.external_url.c_str(), core->shared.external_url.size() + 1);
            *universal = held ? 1 : 0;
        }
        core->shared.external_url.clear();
    } else if (!core->shared.external_calls.empty()) {
        auto& [address, kind] = core->shared.external_calls.front();
        fits = address.size() < capacity;
        if (fits)
            std::memcpy(url, address.c_str(), address.size() + 1);
        core->shared.external_kind = kind;
        core->shared.external_calls.pop_front();
    }
    pthread_mutex_unlock(&core->lock);
    // an address that does not fit cannot be offered: the page loads it, which is what happens without apps
    if (wanted && !fits && held)
        websix_core_answer_external(core, 0);
    return fits ? 1 : 0;
}

extern "C" void websix_core_ask_navigation(websix_core* core, int enabled)
{
    if (core)
        core->ask_navigation = enabled != 0;
}

extern "C" websix_navigation_kind websix_core_external_kind(websix_core* core)
{
    if (!core)
        return WEBSIX_NAVIGATION_OTHER;
    pthread_mutex_lock(&core->lock);
    auto kind = core->shared.external_kind;
    pthread_mutex_unlock(&core->lock);
    return kind;
}

extern "C" void* websix_core_external_post(websix_core* core, size_t* length)
{
    *length = 0;
    if (!core)
        return nullptr;
    void* body = nullptr;
    pthread_mutex_lock(&core->lock);
    if (core->shared.external_post) {
        auto& sent = core->shared.external_body;
        body = std::malloc(sent.size() + 1);
        if (body && !sent.empty())
            std::memcpy(body, sent.data(), sent.size());
        *length = sent.size();
    }
    pthread_mutex_unlock(&core->lock);
    return body;
}

extern "C" void websix_core_answer_external(websix_core* core, int opened)
{
    if (!core)
        return;
    WebSixCoreThread::post([core, opened] { core_resolve_external(*core, opened ? PolicyAction::Ignore : PolicyAction::Use); });
}

static void core_destroy(websix_core* core)
{
    long long start = steady_ms();
    if (auto* popup = websix_core_take_popup(core))
        core_destroy(popup);
    live_cores().removeFirst(core);
    websix_media_forget(*core);
    core_resolve_external(*core, PolicyAction::Ignore);
    // a page that is only let go of stays whole: its listeners and observers hold the window and the window holds them. vimeo.com left 100 mb behind
    // with every tab that was closed
    {
        Vector<Ref<Document>> documents;
        for (RefPtr<Frame> frame = core->page->mainFrame(); frame; frame = frame->tree().traverseNext()) {
            if (RefPtr local = dynamicDowncast<LocalFrame>(frame.get()); local && local->document())
                documents.append(*local->document());
        }
        // the private session is over (or began) before its pages are gone, what their last scripts send would go with the wrong cookies
        if (core->is_private != WebSixPrivateSession::active())
            core->page->settings().setScriptEnabled(false);
        Ref main = *core->page->localMainFrame();
        main->loader().stopAllLoaders();
        // the unload scripts still run in here and can ask the core for things
        main->loader().detachFromParent();
        for (auto& document : documents)
            document->removeAllEventListeners();
    }
    setWebSixHistoryLoad(*core->page, false);
    setWebSixDesktopPage(*core->page, false);
    core_resolve_external(*core, PolicyAction::Ignore);
    core->graphics_root = nullptr;
    core->raster.reset();
    core->page = nullptr;
    websix_navigation_destroy(core->navigation);
    delete core;
    std::fprintf(stderr, "webkit6: a tab was taken apart in %lld ms\n", steady_ms() - start);
}

// leaving a page that holds the core thread (new address, back, reload, stop, closing the tab) ends its
// script before the time limit of WebSixScriptLimits.cpp does: the request would wait behind the script for ever and a blocked call would
// hold the interface until the system ends the app
static bool end_dialog(websix_core*, unsigned id, bool accepted, const char* text, bool dropping = false);
static void free_stuck_script()
{
    end_dialog(nullptr, 0, false, nullptr);
    if (websix_core_stalled_ms() > 2000)
        websix_stop_scripts();
}

extern "C" void websix_core_destroy(websix_core* core)
{
    if (!core)
        return;
    core->closing = true;
    free_stuck_script();
    WebSixCoreThread::call([core] { core_destroy(core); });
}

extern "C" void websix_core_destroy_async(websix_core* core)
{
    if (!core)
        return;
    core->closing = true;
    // the question of another tab that somebody reads right now stays, this one goes once it is answered
    if (end_dialog(core, 0, false, nullptr, true) && websix_core_stalled_ms() > 2000)
        websix_stop_scripts();
    WebSixCoreThread::post([core] { core_destroy(core); });
}

static bool suspend_now(websix_core* core, bool suspend)
{
    if (core->suspended == suspend)
        return true;
    if (suspend) {
        pthread_mutex_lock(&core->lock);
        bool waiting = core->shared.popup || !core->shared.auth_requests.empty() || !core->shared.media.empty()
            || !core->shared.choices.empty() || !core->shared.files.empty() || !core->shared.dates.empty() || !core->shared.colors.empty()
            || core->shared.external_pending || core->shared.loads_requested != core->shared.loads_started;
        pthread_mutex_unlock(&core->lock);
        // a link held for the apps would stay unanswered in a parked page
        if (core->state != WEBSIX_LOAD_COMPLETE || waiting || core->external_decision || !core->auth_waiting.empty() || !core->choice_waiting.empty() || !core->file_waiting.empty()
            || !core->date_waiting.empty() || !core->multi_waiting.empty() || !core->color_waiting.empty() || core->page->mediaPlaybackExists())
            return false;
        // transaction and version-change callbacks cannot release shared database locks while suspended
        if (WebSixIDB::hasOpenDatabases())
            return false;
        core->suspended = true;
        core->page->setDefersLoading(true);
        core->page->setIsVisible(false);
        core->page->setIsInWindow(false);
        core->page->focusController().setFocused(false);
        core->page->focusController().setActive(false);
        core->page->suspendActiveDOMObjectsAndAnimations();
        core->raster->reset();
        core->recorded_scene.reset();
        websixPurgeScene(core->graphics_root.get());
    } else {
        core->suspended = false;
        core->unseen = false;
        core->page->setIsInWindow(true);
        core->page->setIsVisible(true);
        core->page->focusController().setActive(true);
        core->page->focusController().setFocused(true);
        core->page->resumeActiveDOMObjectsAndAnimations();
        core->page->setDefersLoading(false);
        core->dirty = true;
        core->rendering = true;
    }
    return true;
}

extern "C" int websix_core_set_suspended(websix_core* core, int suspended)
{
    if (!core)
        return 0;
    bool accepted = false;
    WebSixCoreThread::call([&] { accepted = suspend_now(core, suspended != 0); });
    return accepted;
}

extern "C" void websix_core_park(websix_core* core)
{
    if (!core)
        return;
    core->parked = 0;
    WebSixCoreThread::post([core] { core->parked = suspend_now(core, true) ? 1 : -1; });
}

extern "C" int websix_core_parked(websix_core* core)
{
    return core ? core->parked.load() : -1;
}

// a tab that nobody sees and that cannot rest yet, it still loads. all tabs share one thread: github.com went on with its moving pictures behind the
// next five pages, and each of those took twice as long
extern "C" void websix_core_set_visible(websix_core* core, int visible)
{
    if (!core)
        return;
    WebSixCoreThread::post([core, unseen = !visible] {
        if (core->unseen == unseen || core->suspended)
            return;
        core->unseen = unseen;
        core->page->setIsVisible(!unseen);
        core->timers_calm = unseen;
        core->page->forEachDocument([unseen](Document& document) { document.setTimerThrottlingEnabled(unseen); });
        core->dirty = core->rendering = true;
    });
}

extern "C" void websix_core_unpark(websix_core* core)
{
    if (core)
        WebSixCoreThread::post([core] { suspend_now(core, false); });
}

static int64_t now_ms()
{
    return static_cast<int64_t>(WallTime::now().secondsSinceEpoch().milliseconds());
}

static void refresh_history_flags(websix_core& core)
{
    websix_navigation_snapshot snapshot;
    if (websix_navigation_read(core.navigation, &snapshot) != WEBSIX_OK)
        return;
    core.can_go_back = snapshot.can_go_back;
    core.can_go_forward = snapshot.can_go_forward;
    ++core.history_serial;
}

enum class LoadKind { Navigate, Reload, History, Again };

// the caller already holds a navigation token for this address
// what an app wants to go along with an address
struct LoadExtras {
    std::string method;
    std::vector<std::pair<std::string, std::string>> headers;
    std::vector<uint8_t> body;
};

static void start_load(websix_core& core, const char* address, LoadKind kind, const LoadExtras* extras = nullptr)
{
    static long long lastTrim;
    auto now = steady_ms();
    watch_new();
    if ((!lastTrim || now - lastTrim >= 15000) && websix_address_room() < 2) {
        lastTrim = now;
        core.raster->trimUnused();
        SkGraphics::PurgeAllCaches();
        WTF::releaseFastMallocFreeMemory();
        std::fprintf(stderr, "webkit6: address room after trim %d in %lld ms\n",
            websix_address_room(), steady_ms() - now);
    }
    if (kind != LoadKind::Again)
        core.bare_next = false;
    // a back or forward load shows stored copies of the page and of everything it pulls in
    setWebSixHistoryLoad(*core.page, kind == LoadKind::History);
    RefPtr frame = core.page->localMainFrame();
    // the suspension belongs to the document that is about to go away
    URL url({ }, String::fromUTF8(address));
    core.url = url.string().utf8();
    core.begun = true;
    core.quiet_navigation = kind != LoadKind::Navigate;
    // the user interface reads the state right after asking for a load, it must not see the old page's state
    core.state = WEBSIX_LOAD_LOADING;
    core.page_error = WEBSIX_PAGE_ERROR_OTHER;
    core.progress = 0.05f;
    ResourceRequest request(WTF::move(url));
    request.setTimeoutInterval(30);
    if (kind == LoadKind::Reload)
        request.setCachePolicy(ResourceRequestCachePolicy::ReloadIgnoringCacheData);
    else if (kind == LoadKind::History)
        request.setCachePolicy(ResourceRequestCachePolicy::ReturnCacheDataElseLoad);
    if (extras) {
        if (!extras->method.empty())
            request.setHTTPMethod(String::fromUTF8(extras->method.c_str()));
        for (auto& [name, value] : extras->headers)
            request.setHTTPHeaderField(String::fromUTF8(name.c_str()), String::fromUTF8(value.c_str()));
        if (!extras->body.empty())
            request.setHTTPBody(FormData::create(std::span<const uint8_t>(extras->body.data(), extras->body.size())));
        // without one WebCore says "null", and some servers turn that away
        if (request.httpMethod() != "GET"_s && request.httpMethod() != "HEAD"_s && request.httpOrigin().isEmpty())
            request.setHTTPOrigin(SecurityOrigin::create(request.url())->toString());
    }
    FrameLoadRequest load(*frame, WTF::move(request));
    load.setIsRequestFromClientOrUserInput();
    // a form of the open page that led nowhere is still remembered, and WebCore holds every later address against the form-action rule of that page: the
    // address of the user was refused without a word, after claude.ai, reddit and pinterest. other ports forget the form with the event the user made
    frame->loader().resetMultipleFormSubmissionProtection();
    frame->loader().load(WTF::move(load));
}

// the caller reads the state right after asking for a load, the core thread has not seen the request yet
static void mark_loading(websix_core& core)
{
    pthread_mutex_lock(&core.lock);
    core.shared.state = WEBSIX_LOAD_LOADING;
    core.shared.page_error = WEBSIX_PAGE_ERROR_OTHER;
    core.shared.progress = 0.05f;
    ++core.shared.loads_requested;
    pthread_mutex_unlock(&core.lock);
}

// the core thread has acted on a request, its own state is the truth from here on
static void load_started(websix_core& core)
{
    pthread_mutex_lock(&core.lock);
    ++core.shared.loads_started;
    pthread_mutex_unlock(&core.lock);
}

static void fail_load(websix_core& core, const char* message)
{
    websix_core_message(core, message);
    core.page_error = WEBSIX_PAGE_ERROR_OTHER;
    core.state = WEBSIX_LOAD_FAILED;
}

static void core_load(websix_core& core, const char* input, const LoadExtras* extras = nullptr)
{
    auto acknowledge = makeScopeExit([&] { load_started(core); });
    URL url({ }, String::fromUTF8(input));
    if (!url.isValid() || !url.protocolIsInHTTPFamily() || !url.user().isEmpty() || !url.password().isEmpty())
        return fail_load(core, "Введите HTTP или HTTPS адрес без логина и пароля");
    // stopping first lets the old load report its cancellation against its own token
    core.page->localMainFrame()->loader().stopAllLoaders();
    auto text = url.string().utf8();
    websix_status status = websix_navigation_begin(core.navigation, text.data(), &core.token);
    if (status != WEBSIX_OK) {
        char message[160];
        std::snprintf(message, sizeof(message), "Не удалось начать переход: %s", websix_status_string(status));
        return fail_load(core, message);
    }
    start_load(core, text.data(), LoadKind::Navigate, extras);
}

// a page that is given as text: the saved page and the reader page. the address is the page's own, so relative addresses, the history entry and
// the title bar take it, and the text is what the load receives in place of the network
static void core_load_html(websix_core& core, const std::string& html, const std::string& address)
{
    auto acknowledge = makeScopeExit([&] { load_started(core); });
    URL url({ }, String::fromUTF8(address.c_str()));
    if (!url.isValid() || !url.protocolIsInHTTPFamily() || !url.user().isEmpty() || !url.password().isEmpty())
        return fail_load(core, "Введите HTTP или HTTPS адрес без логина и пароля");
    core.page->localMainFrame()->loader().stopAllLoaders();
    auto text = url.string().utf8();
    websix_status status = websix_navigation_begin(core.navigation, text.data(), &core.token);
    if (status != WEBSIX_OK) {
        char message[160];
        std::snprintf(message, sizeof(message), "Не удалось начать переход: %s", websix_status_string(status));
        return fail_load(core, message);
    }
    setWebSixHistoryLoad(*core.page, false);
    RefPtr frame = core.page->localMainFrame();
    core.url = text;
    core.begun = true;
    core.state = WEBSIX_LOAD_LOADING;
    core.page_error = WEBSIX_PAGE_ERROR_OTHER;
    core.progress = 0.05f;
    ResourceRequest request(URL { url });
    ResourceResponse response(URL { url }, "text/html"_s, static_cast<long long>(html.size()), "UTF-8"_s);
    auto content = SharedBuffer::create(std::span<const uint8_t> { reinterpret_cast<const uint8_t*>(html.data()), html.size() });
    SubstituteData substitute(WTF::move(content), URL { }, WTF::move(response), SubstituteData::SessionHistoryVisibility::Visible);
    FrameLoadRequest load(*frame, WTF::move(request), WTF::move(substitute));
    load.setIsRequestFromClientOrUserInput();
    frame->loader().load(WTF::move(load));
}

static bool has_http_prefix(const char* text)
{
    return !strncasecmp(text, "http://", 7) || !strncasecmp(text, "https://", 8);
}

extern "C" int websix_core_load_html(websix_core* core, const char* html, size_t length, const char* base_url)
{
    // a saved page holds at most what websix_pagesave.h allows, a text over that is not a page this core made
    if (!core || !html || !length || length > (96u << 20) || !base_url || strnlen(base_url, 4096) >= 4096 || !has_http_prefix(base_url))
        return 0;
    free_stuck_script();
    mark_loading(*core);
    std::string body(html, length);
    std::string address(base_url);
    WebSixCoreThread::post([core, body = std::move(body), address = std::move(address)] { core_load_html(*core, body, address); });
    return 1;
}

// the page may be busy for seconds, so the call only checks the text and queues the load, other failures show as a failed state
static int load_with(websix_core* core, const char* input, std::shared_ptr<LoadExtras> extras, char* error, size_t capacity)
{
    if (!core || !input || !error || !capacity)
        return 0;
    error[0] = 0;
    if (strnlen(input, 4096) >= 4096) {
        std::snprintf(error, capacity, "Адрес слишком длинный");
        return 0;
    }
    if (!has_http_prefix(input)) {
        std::snprintf(error, capacity, "Введите HTTP или HTTPS адрес без логина и пароля");
        return 0;
    }
    free_stuck_script();
    mark_loading(*core);
    std::string text(input);
    WebSixCoreThread::post([core, text, extras] { core_load(*core, text.c_str(), extras.get()); });
    return 1;
}

extern "C" int websix_core_load(websix_core* core, const char* input, char* error, size_t capacity)
{
    return load_with(core, input, nullptr, error, capacity);
}

extern "C" int websix_core_load_request(websix_core* core, const char* input, const char* method, const char* headers, const void* body, size_t length, char* error, size_t capacity)
{
    auto extras = std::make_shared<LoadExtras>();
    if (method)
        extras->method = method;
    std::string_view lines = headers ? headers : "";
    while (!lines.empty()) {
        auto end = lines.find('\n');
        auto line = lines.substr(0, end);
        lines = end == std::string_view::npos ? std::string_view { } : lines.substr(end + 1);
        auto colon = line.find(':');
        if (!colon || colon == std::string_view::npos)
            continue;
        auto value = line.substr(colon + 1);
        while (!value.empty() && value.front() == ' ')
            value.remove_prefix(1);
        extras->headers.emplace_back(line.substr(0, colon), value);
    }
    if (body && length)
        extras->body.assign(static_cast<const uint8_t*>(body), static_cast<const uint8_t*>(body) + length);
    return load_with(core, input, std::move(extras), error, capacity);
}

void core_history_changed(websix_core& core)
{
    refresh_history_flags(core);
}

static void core_go(websix_core& core, int offset)
{
    auto acknowledge = makeScopeExit([&] { load_started(core); });
    auto& loader = core.page->localMainFrame()->loader();
    if (offset == -1)
        offset = websix_navigation_back_over(core.navigation, core_history_back_offset(core));
    // an entry the open page made itself is no load. a load that was on its way to another page ends
    bool leaving = loader.provisionalDocumentLoader();
    if (leaving)
        loader.stopAllLoaders();
    if (core_history_go_own(core, offset)) {
        if (leaving && core.state == WEBSIX_LOAD_LOADING) {
            core.state = WEBSIX_LOAD_COMPLETE;
            core.progress = 0;
        }
        return;
    }
    loader.stopAllLoaders();
    if (websix_navigation_go(core.navigation, offset, &core.token) != WEBSIX_OK)
        return;
    websix_navigation_snapshot snapshot;
    if (websix_navigation_read(core.navigation, &snapshot) != WEBSIX_OK)
        return;
    start_load(core, snapshot.pending_url, offset ? LoadKind::History : LoadKind::Navigate);
}

// a script of the page asked for another document's entry, it ends before the load begins
bool core_history_leave(websix_core& core, int offset)
{
    mark_loading(core);
    WebSixCoreThread::post([core = &core, offset] {
        if (live_cores().contains(core))
            core_go(*core, offset);
    });
    return true;
}

// the answer is what the last published state allowed, the core thread checks it again
static int traverse(websix_core* core, int direction)
{
    if (!core)
        return 0;
    pthread_mutex_lock(&core->lock);
    bool allowed = direction < 0 ? core->shared.can_go_back : core->shared.can_go_forward;
    pthread_mutex_unlock(&core->lock);
    if (!allowed)
        return 0;
    free_stuck_script();
    mark_loading(*core);
    WebSixCoreThread::post([core, direction] { core_go(*core, direction); });
    return 1;
}

extern "C" int websix_core_back(websix_core* core) { return traverse(core, -1); }
extern "C" int websix_core_forward(websix_core* core) { return traverse(core, 1); }

extern "C" void websix_core_seed_history(websix_core* core, const char* const* urls, int count, int current)
{
    if (!core || !urls || count <= 0 || current < 0 || current >= count)
        return;
    std::vector<std::string> list(urls, urls + count);
    WebSixCoreThread::post([core, list = std::move(list), current] {
        std::vector<const char*> texts;
        for (auto& text : list)
            texts.push_back(text.c_str());
        websix_status status = websix_navigation_seed(core->navigation, texts.data(), texts.size(), current);
        if (status != WEBSIX_OK)
            websix_log(WEBSIX_LOG_WARN, "nav", "the saved list was not taken: %s", websix_status_string(status));
        refresh_history_flags(*core);
    });
}

extern "C" int websix_core_go(websix_core* core, int offset)
{
    if (!core)
        return 0;
    free_stuck_script();
    mark_loading(*core);
    WebSixCoreThread::post([core, offset] { core_go(*core, offset); });
    return 1;
}

extern "C" unsigned websix_core_navigations(websix_core* core)
{
    if (!core)
        return 0;
    pthread_mutex_lock(&core->lock);
    unsigned count = core->shared.navigations;
    pthread_mutex_unlock(&core->lock);
    return count;
}

extern "C" unsigned websix_core_history_serial(websix_core* core)
{
    if (!core)
        return 0;
    pthread_mutex_lock(&core->lock);
    unsigned serial = core->shared.history_serial;
    pthread_mutex_unlock(&core->lock);
    return serial;
}

extern "C" int websix_core_history(websix_core* core, char* out, size_t capacity, int* current)
{
    if (!core || !out || !current)
        return 0;
    int count = 0;
    pthread_mutex_lock(&core->lock);
    *current = core->shared.history_current;
    for (auto& url : core->shared.history) {
        if (url.size() + 1 > capacity)
            break;
        std::memcpy(out, url.c_str(), url.size() + 1);
        out += url.size() + 1;
        capacity -= url.size() + 1;
        ++count;
    }
    pthread_mutex_unlock(&core->lock);
    return count;
}

extern "C" void websix_core_set_handoff(websix_core* core, int enabled)
{
    if (core)
        WebSixCoreThread::post([core, enabled] { core->handoff = enabled; });
}

extern "C" int websix_core_take_handoff(websix_core* core, char* url, size_t capacity)
{
    if (!core || !url || !capacity)
        return 0;
    pthread_mutex_lock(&core->lock);
    bool found = !core->shared.handoff_url.empty() && core->shared.handoff_url.size() < capacity;
    if (found)
        std::memcpy(url, core->shared.handoff_url.c_str(), core->shared.handoff_url.size() + 1);
    core->shared.handoff_url.clear();
    pthread_mutex_unlock(&core->lock);
    return found ? 1 : 0;
}

static int reload_as(websix_core* core, LoadKind kind)
{
    if (!core)
        return 0;
    free_stuck_script();
    mark_loading(*core);
    auto reload = [core, kind] {
        auto acknowledge = makeScopeExit([&] { load_started(*core); });
        core->page->localMainFrame()->loader().stopAllLoaders();
        // the parser looks at this before the page is committed, and what is there now is nothing but the error
        if (core->bare_next)
            core->page->settings().setScriptEnabled(false);
        // scripts that were left out stay in memory as failed ones, and the page that may have them now got those
        if (core->skipped_scripts.load()) {
            MemoryCache::singleton().forEachResource([&](auto& resource) {
                if (resource.type() == CachedResource::Type::Script && core->refused_scripts.contains(resource.url().string()))
                    MemoryCache::singleton().remove(resource);
            });
        }
        auto status = websix_navigation_reload(core->navigation, &core->token);
        // a failed or stopped first load has no entry yet
        if (status == WEBSIX_NOT_FOUND && core->url.length()
            && (core->state == WEBSIX_LOAD_FAILED || core->state == WEBSIX_LOAD_IDLE))
            status = websix_navigation_begin(core->navigation, core->url.data(), &core->token);
        if (status != WEBSIX_OK)
            return;
        websix_navigation_snapshot snapshot;
        if (websix_navigation_read(core->navigation, &snapshot) != WEBSIX_OK)
            return;
        start_load(*core, snapshot.pending_url, kind);
    };
    // posted from here it could come after the end of the page
    if (WebSixCoreThread::isCurrent())
        reload();
    else
        WebSixCoreThread::post(WTF::move(reload));
    return 1;
}

extern "C" int websix_core_reload(websix_core* core) { return reload_as(core, LoadKind::Reload); }

// the pictures and styles that just came are good for this one
extern "C" int websix_core_load_again(websix_core* core) { return reload_as(core, LoadKind::Again); }

extern "C" void websix_core_stop(websix_core* core)
{
    if (!core)
        return;
    free_stuck_script();
    WebSixCoreThread::post([core] {
        core_resolve_external(*core, PolicyAction::Ignore);
        core->page->localMainFrame()->loader().stopAllLoaders();
        if (core->state == WEBSIX_LOAD_LOADING) {
            // the old page is still there, so is its address
            if (core->document_shown) {
                if (auto* document = core->page->localMainFrame()->document())
                    core->url = document->url().string().utf8();
            }
            core->state = core->document_shown ? WEBSIX_LOAD_COMPLETE : WEBSIX_LOAD_IDLE;
        }
        setWebSixHistoryLoad(*core->page, false);
        core->progress = 0;
    });
}

void core_nav_started(websix_core& core, const URL& url)
{
    core.download_navigation = false;
    ++core.navigations;
    core.state = WEBSIX_LOAD_LOADING;
    core.committed = false;
    core.progress = 0.05f;
    core.led_on = false;
    if (core.begun) {
        core.begun = false;
        return;
    }
    // the page started this navigation itself, by a link, a form or a script
    auto text = url.string().utf8();
    if (websix_navigation_begin(core.navigation, text.data(), &core.token) != WEBSIX_OK) {
        core.token = 0;
        return;
    }
    core.url = text;
    RefPtr frame = core.page->localMainFrame();
    RefPtr document = frame ? frame->document() : nullptr;
    core.led_on = document && !document->hasRecentUserInteractionForNavigationFromJS();
}

void core_nav_redirected(websix_core& core, LocalFrame& frame, const URL& url)
{
    auto text = url.string().utf8();
    websix_status status = websix_navigation_redirect(core.navigation, core.token, text.data());
    if (status == WEBSIX_LIMIT) {
        websix_core_message(core, "Слишком много перенаправлений");
        frame.loader().stopAllLoaders();
        return;
    }
    if (status == WEBSIX_OK)
        core.url = text;
}

// the desktop mode lays the page out 980 points wide where the zoom floor allows: a 390 point view reaches 50
// percent, which is 780 points
static int desktop_zoom_percent(const websix_core& core)
{
    if (!core.desktop || !core.width)
        return WEBSIX_ZOOM_DEFAULT;
    return websix_zoom_clamp(std::min(WEBSIX_ZOOM_DEFAULT, static_cast<int>(core.width) * 100 / 980));
}

// <meta name=viewport content="width=850"> on a 320 point view: the page lays out 850 wide and is scaled to
// the view as in mobile Safari. without it a fixed size page such as Speedometer 3.0 showed enlarged and cut.
// the desktop mode has its own width
void core_viewport_changed(websix_core& core, float width)
{
    core.viewport_free = !(width > 0);
    if (core.desktop)
        return;
    int percent = websix_zoom_for_viewport(static_cast<int>(core.width), width);
    if (percent == core.viewport_zoom_percent)
        return;
    core.viewport_zoom_percent = percent;
    websix_log(WEBSIX_LOG_INFO, "view", "the viewport tag asks for %d points, the page is shown at %d percent", static_cast<int>(width), percent);
    websix_core_set_page_zoom(&core, percent, 0);
}

// a page from before phones: it wraps at the width of the view, and what does not fit there, a wide table for example, would be out of reach. such a
// page is laid out as wide as it wants to be and scaled to the view
static void fit_wide_page(websix_core& core)
{
    if (!core.viewport_free || core.desktop || core.viewport_zoom_percent != WEBSIX_ZOOM_DEFAULT || core.page_zoom_percent != WEBSIX_ZOOM_DEFAULT)
        return;
    auto* frame = core.page->localMainFrame();
    RefPtr view = frame ? frame->view() : nullptr;
    if (!view || !frame->document())
        return;
    frame->document()->updateLayout();
    int wide = view->contentsWidth();
    if (wide > static_cast<int>(core.width) + 8) {
        core.fitted_width = std::min(wide + 4, 1280);
        core_viewport_changed(core, core.fitted_width);
        core.viewport_free = true;
    }
}

// the phone was turned: what filled the old width has to fill the new one
static void fit_new_width(websix_core& core)
{
    RefPtr frame = core.page->localMainFrame();
    RefPtr document = frame ? frame->document() : nullptr;
    if (!document || core.desktop)
        return;
    auto arguments = document->viewportArguments();
    float width = websix_zoom_viewport_width(static_cast<int>(core.width), arguments.width, arguments.zoom, arguments.minZoom, arguments.maxZoom);
    if (width > 0)
        core_viewport_changed(core, width);
    else if (core.viewport_zoom_percent != WEBSIX_ZOOM_DEFAULT) {
        core_viewport_changed(core, core.fitted_width);
        core.viewport_free = true;
    } else
        fit_wide_page(core);
}

// when the last page took the place of another one, 0 once its garbage is gone
static std::atomic<long long> replaced_ms { 0 };

void core_nav_committed(websix_core& core, const URL& url)
{
    // what was worked and touched until now belongs to the page before
    core.cpu_at_commit = WTF::CPUTime::forCurrentThread().seconds();
    core.input_at_commit = core.last_input_ms.load();
    core.wasm_seconds = 0;
    // the page before was still drawn while this one was on its way
    core.had_content = false;
    core.large_runs.clear();
    replaced_ms = steady_ms();
    core.raster->reset();
    core.recorded_scene.reset();
    // a zoom that the tag of the previous document made does not carry over to a document of the same site
    if (core.viewport_zoom_percent != WEBSIX_ZOOM_DEFAULT) {
        core.viewport_zoom_percent = WEBSIX_ZOOM_DEFAULT;
        core.page_zoom_percent = desktop_zoom_percent(core);
    }
    // the zoom a user set belongs to the site, another site starts at 100 percent
    if (url.host() != core.zoom_host) {
        core.zoom_host = url.host().toString();
        core.page_zoom_percent = desktop_zoom_percent(core);
    }
    websix_log(WEBSIX_LOG_INFO, "nav", "committed %s", url.host().utf8().data());
    core.bare = std::exchange(core.bare_next, false);
    // a new document starts with the default text size
    core_apply_options(core);
    auto text = url.string().utf8();
    websix_status status = websix_navigation_commit(core.navigation, core.token, text.data(), "", now_ms());
    if (status != WEBSIX_OK)
        return;
    if (core.led_on)
        websix_navigation_led_on(core.navigation);
    core.led_on = false;
    core.url = text;
    core.committed = true;
    core.document_shown = true;
    core.title = CString();
    // no lock for a server that was let through
    core.secure = url.protocolIs("https"_s) && !hasAcceptedCertificate(url.hostAndPort());
    refresh_history_flags(core);
}

void core_nav_finished(websix_core& core)
{
    websix_log(WEBSIX_LOG_INFO, "nav", "finished");
    // the ones scripts made come along here
    WebSixCookies::tellObserver(URL { String::fromUTF8(core.url.data()) });
    core.state = WEBSIX_LOAD_COMPLETE;
    core.progress = 1;
    core.dirty = true;
    fit_wide_page(core);
    WebSixScriptLimits::fillPictures(core);
    WebSixScriptLimits::noteEmptyPage(core);
    WebSixScriptLimits::noteGivenUp(core);
    // late requests of a finished page, such as a script's fetch, are ordinary ones
    setWebSixHistoryLoad(*core.page, false);
    if (websix_navigation_finish(core.navigation, core.token) != WEBSIX_OK)
        return;
    memset(&core.visit, 0, sizeof(core.visit));
    snprintf(core.visit.url, sizeof(core.visit.url), "%s", core.url.data());
    snprintf(core.visit.title, sizeof(core.visit.title), "%s", core.title.data() ? core.title.data() : "");
    core.visit.time_ms = now_ms();
    core.visit_ready = true;
}

void core_nav_downloaded(websix_core& core)
{
    core.download_handoff = true;
    core.download_navigation = true;
    websix_navigation_cancel(core.navigation, core.token);
    if (core.document_shown) {
        if (auto* document = core.page->localMainFrame()->document())
            core.url = document->url().string().utf8();
    } else
        core.url = CString();
    core.state = core.document_shown ? WEBSIX_LOAD_COMPLETE : WEBSIX_LOAD_IDLE;
    core.progress = 0;
    core.begun = false;
    refresh_history_flags(core);
}

void core_nav_failed(websix_core& core, bool cancelled)
{
    if (cancelled)
        websix_navigation_cancel(core.navigation, core.token);
    else {
        websix_navigation_fail(core.navigation, core.token, WEBSIX_IO);
        core.state = WEBSIX_LOAD_FAILED;
        // a cancellation belongs to the load that was replaced, the flag is already the new load's
        setWebSixHistoryLoad(*core.page, false);
    }
    core.progress = 0;
    refresh_history_flags(core);
}

void core_set_title(websix_core& core, const String& title)
{
    // the history core stores titles under 512 bytes, a longer one is cut by characters
    core.title = title.left(120).utf8();
}
static std::atomic<int> economy_raster { 0 };

// what is read when the phone turns: the first thing near the top that belongs to the page and not to a bar that stays in place
struct ReadPlace {
    RefPtr<Element> element;
    float part { 0 };
    int below { 0 };
};

static ReadPlace read_place(websix_core& core)
{
    RefPtr frame = core.page->localMainFrame();
    RefPtr view = frame ? frame->view() : nullptr;
    if (!view || !frame->document())
        return { };
    pthread_mutex_lock(&core.lock);
    int scroll = core.shared.scroll_y, top = core.shared.scroll_min;
    pthread_mutex_unlock(&core.lock);
    if (scroll <= top)
        return { };
    for (int step = 1; step < 6; ++step) {
        int below = static_cast<int>(core.height) * step / 10;
        auto hit = frame->eventHandler().hitTestResultAtPoint(IntPoint(core.width / 3, scroll + below), { HitTestRequest::Type::ReadOnly });
        RefPtr node = hit.innerNode();
        RefPtr element = dynamicDowncast<Element>(node.get());
        if (node && !element)
            element = node->parentElement();
        if (!element || !element->renderer() || element == frame->document()->documentElement() || element == frame->document()->bodyOrFrameset())
            continue;
        bool stays = false;
        for (auto* renderer = element->renderer(); renderer && !stays; renderer = renderer->parent())
            stays = renderer->isFixedPositioned() || renderer->isStickilyPositioned();
        auto rect = element->renderer()->absoluteBoundingBoxRect();
        if (stays || rect.height() <= 0 || rect.height() > 3 * static_cast<int>(core.height))
            continue;
        return { element, static_cast<float>(scroll + below - rect.y()) / rect.height(), below };
    }
    return { };
}

static void return_to_place(websix_core& core, const ReadPlace& place)
{
    RefPtr frame = core.page->localMainFrame();
    RefPtr view = frame ? frame->view() : nullptr;
    if (!view || !place.element)
        return;
    view->updateLayoutAndStyleIfNeededRecursive();
    if (!place.element->renderer())
        return;
    auto rect = place.element->renderer()->absoluteBoundingBoxRect();
    int minimum = view->minimumScrollPosition().y(), maximum = view->maximumScrollPosition().y();
    int target = std::clamp(static_cast<int>(rect.y() + place.part * rect.height()) - place.below, minimum, std::max(minimum, maximum));
    auto position = view->scrollPosition();
    position.setY(target);
    view->setScrollPosition(position);
    pthread_mutex_lock(&core.lock);
    core.shared.scroll_y = target;
    core.shared.scroll_min = minimum;
    core.shared.scroll_max = maximum;
    core.shared.scroll_pending = false;
    pthread_mutex_unlock(&core.lock);
    core.rendering = true;
}

static void core_resize(websix_core& core, unsigned width, unsigned height, float device_scale, float scale)
{
    if (core.width == width && core.height == height && core.page->deviceScaleFactor() == device_scale && core.scale == scale)
        return;
    // a keyboard or bar that only takes height leaves the tiles valid, they are keyed by layer, place, scale
    // and version and none moved. dropping them left a heavy page white until it laid out and painted again.
    // another width or scale makes new surfaces
    if (core.width != width || core.scale != scale)
        core.raster->reset();
    core.recorded_scene.reset();
    core.scale = scale;
    bool turned = core.width != width;
    ReadPlace place;
    if (turned)
        place = read_place(core);
    int zoom = core.viewport_zoom_percent;
    core.width = width;
    core.height = height;
    core.page->setDeviceScaleFactor(device_scale);
    RefPtr frame = core.page->localMainFrame();
    if (RefPtr view = frame ? frame->view() : nullptr) {
        view->setCanHaveScrollbars(false);
        view->setFrameRect({ 0, 0, static_cast<int>(width), static_cast<int>(height) });
        view->setNeedsLayoutAfterViewConfigurationChange();
    }
    update_screen(width, height);
    if (turned) {
        fit_new_width(core);
        // a new zoom keeps the row at the top by itself
        if (core.viewport_zoom_percent == zoom)
            return_to_place(core, place);
    }
    core.dirty = true;
}

static void tell_full_height(websix_core& core)
{
    RefPtr frame = core.page ? core.page->localMainFrame() : nullptr;
    RefPtr view = frame ? frame->view() : nullptr;
    // every page has a view of its own
    if (!view || !core.full_height || view->sizeForCSSLargeViewportUnits().height() == core.full_height)
        return;
    LocalFrameView::OverrideViewportSize size { std::nullopt, static_cast<float>(core.full_height) };
    view->setOverrideSizeForCSSLargeViewportUnits(size);
    view->setOverrideSizeForCSSDefaultViewportUnits(size);
}

extern "C" void websix_core_set_full_height(websix_core* core, unsigned height)
{
    if (!core || !height || height > 2048)
        return;
    WebSixCoreThread::post([core, height] {
        core->full_height = height;
        tell_full_height(*core);
    });
}

extern "C" int websix_core_resize(websix_core* core, unsigned width, unsigned height, float scale)
{
    if (!core || !width || !height || width > 2048 || height > 2048 || !(scale >= 1) || scale > 4)
        return 0;
    scale = std::min(scale, 2048.0f / std::max(width, height));
    return websix_core_resize_display(core, width, height, scale, scale);
}

extern "C" int websix_core_resize_display(websix_core* core, unsigned width, unsigned height, float device_scale, float raster_scale)
{
    if (!core || !width || !height || width > 2048 || height > 2048
        || !(device_scale >= 1 && device_scale <= raster_scale && raster_scale <= 4))
        return 0;
    WebSixCoreThread::post([core, width, height, device_scale, raster_scale] {
        core_resize(*core, width, height, device_scale, raster_scale);
    });
    return 1;
}

// the blocks that scroll on their own, for the interface to route a drag. the areas come out of a hash set in
// no useful order and a page like a Google answer has hundreds, so a count limit dropped a table wrapper at
// random and its swipe went to the page. only blocks on screen can lie under a finger, so the rest are left
// out
static constexpr size_t maximum_published_scrollers = 256;

using ScrollerList = std::vector<decltype(websix_core::shared.scrollers)::value_type>;

// the blocks of one frame. their places count in the document of the page, visible is what the page shows of the frame
static std::shared_ptr<const LayoutScrollSnapOffsetsInfo> snap_places(const ScrollableArea& area)
{
    auto* info = area.snapOffsetsInfo();
    return info && !info->isEmpty() ? std::make_shared<const LayoutScrollSnapOffsetsInfo>(*info) : nullptr;
}

static void collect_scrollers(ScrollerList& found, LocalFrameView& page, LocalFrameView& view, const IntRect& visible)
{
    bool embedded = &page != &view;
    // a frame scrolls as a whole too, consent windows are made of one
    if (embedded && view.isScrollable() && found.size() < maximum_published_scrollers) {
        auto offset = view.scrollOffset();
        auto maximum = view.maximumScrollOffset();
        ScrollerList::value_type entry;
        entry.id = reinterpret_cast<uint64_t>(static_cast<ScrollableArea*>(&view));
        entry.x = visible.x();
        entry.y = visible.y();
        entry.width = visible.width();
        entry.height = visible.height();
        entry.left = offset.x();
        entry.top = offset.y();
        entry.max_left = std::max(0, maximum.x());
        entry.max_top = std::max(0, maximum.y());
        entry.scrolls_x = entry.max_left > 0;
        entry.scrolls_y = entry.max_top > 0;
        entry.snap = snap_places(view);
        found.push_back(entry);
    }
    if (auto* areas = view.scrollableAreas()) {
        for (auto& area : *areas) {
            if (!area.isRenderLayer() || found.size() >= maximum_published_scrollers)
                continue;
            auto& layerArea = uncheckedDowncast<RenderLayerScrollableArea>(area);
            auto& layer = layerArea.layer();
            // the page itself scrolls through the core
            if (layer.isRenderViewLayer())
                continue;
            CheckedPtr box = layer.renderBox();
            if (!box)
                continue;
            bool scrolls_x = box->scrollsOverflowX() && box->hasScrollableOverflowX();
            bool scrolls_y = box->scrollsOverflowY() && box->hasScrollableOverflowY();
            IntRect rect = box->absoluteBoundingBoxRect();
            if (embedded) {
                rect = page.rootViewToContents(view.contentsToRootView(rect));
                rect.intersect(visible);
            }
            if ((!scrolls_x && !scrolls_y) || rect.isEmpty() || !rect.intersects(visible))
                continue;
            auto offset = layerArea.scrollOffset();
            auto maximum = layerArea.maximumScrollOffset();
            ScrollerList::value_type entry;
            entry.id = reinterpret_cast<uint64_t>(&area);
            entry.x = rect.x();
            entry.y = rect.y();
            entry.width = rect.width();
            entry.height = rect.height();
            entry.left = offset.x();
            entry.top = offset.y();
            entry.max_left = std::max(0, maximum.x());
            entry.max_top = std::max(0, maximum.y());
            entry.scrolls_x = scrolls_x;
            entry.scrolls_y = scrolls_y;
            entry.snap = snap_places(area);
            found.push_back(entry);
        }
    }
    for (RefPtr child = view.frame().tree().firstChild(); child; child = child->tree().nextSibling()) {
        RefPtr frame = dynamicDowncast<LocalFrame>(child);
        RefPtr inner = frame ? frame->view() : nullptr;
        CheckedPtr owner = frame ? frame->ownerRenderer() : nullptr;
        // one that is laid over the page unseen must not take its drags
        if (!inner || !owner || owner->style().usedVisibility() != Visibility::Visible || owner->style().usedPointerEvents() == PointerEvents::None)
            continue;
        auto rect = page.rootViewToContents(inner->contentsToRootView(inner->visibleContentRect()));
        rect.intersect(visible);
        if (!rect.isEmpty())
            collect_scrollers(found, page, *inner, rect);
    }
}

static void publish_scrollers(websix_core& core, LocalFrameView& view)
{
    ScrollerList found;
    collect_scrollers(found, view, view, view.visibleContentRect());
    auto position = view.scrollPosition();
    auto page_snap = snap_places(view);
    pthread_mutex_lock(&core.lock);
    auto& shared = core.shared;
    shared.page_snap = WTF::move(page_snap);
    // movement that was sent and not applied yet still counts against the room of a block
    for (auto& command : shared.inner_scrolls) {
        for (auto& entry : found) {
            if (entry.id == command.id) {
                entry.pending_x += command.dx;
                entry.pending_y += command.dy;
            }
        }
    }
    shared.scrollers = WTF::move(found);
    shared.scrollers_scroll_x = position.x();
    shared.scrollers_scroll_y = position.y();
    pthread_mutex_unlock(&core.lock);
}

// the movement the interface sent to blocks of the page, found again by their address among the areas that exist now
static void apply_inner_scrolls(websix_core& core, LocalFrameView& view)
{
    std::deque<decltype(core.shared.inner_scrolls)::value_type> work;
    pthread_mutex_lock(&core.lock);
    std::swap(work, core.shared.inner_scrolls);
    pthread_mutex_unlock(&core.lock);
    auto apply = [](ScrollableArea& area, auto& command) {
        if (reinterpret_cast<uint64_t>(&area) != command.id)
            return false;
        if (area.isRenderLayer())
            websixAreaMoves(uncheckedDowncast<RenderLayerScrollableArea>(area));
        area.scrollToOffsetWithoutAnimation(FloatPoint(area.scrollOffset() + IntSize(command.dx, command.dy)));
        return true;
    };
    auto applyIn = [&](LocalFrameView& inner, auto& command) {
        if (&inner != &view && apply(inner, command))
            return true;
        if (auto* areas = inner.scrollableAreas()) {
            for (auto& area : *areas) {
                if (apply(area, command))
                    return true;
            }
        }
        return false;
    };
    for (auto& command : work) {
        for (RefPtr<Frame> frame = &view.frame(); frame; frame = frame->tree().traverseNext()) {
            RefPtr local = dynamicDowncast<LocalFrame>(frame);
            RefPtr inner = local ? local->view() : nullptr;
            if (inner && applyIn(*inner, command))
                break;
        }
    }
}

// the selection the interface shows handles and a menu for: text and the places of its two ends, read again only when it changed
static void publish_selection(websix_core& core)
{
    RefPtr frame = core.page->localMainFrame();
    RefPtr view = frame ? frame->view() : nullptr;
    if (!view)
        return;
    auto selection = frame->selection().selection();
    if (!selection.isRange() || selection.isInPasswordField()) {
        if (!core.published_selection)
            return;
        core.published_selection.reset();
        pthread_mutex_lock(&core.lock);
        core.shared.selection = { };
        core.shared.selection_text = { };
        pthread_mutex_unlock(&core.lock);
        return;
    }
    websix_selection result { };
    result.active = 1;
    result.scroll_y = view->scrollPosition().y();
    // the caret of an end is taken inside its text, a block end that has no line gives an empty rectangle
    auto start = selection.visibleStart().absoluteCaretBounds();
    auto end = selection.visibleEnd().absoluteCaretBounds();
    result.start_x = start.x();
    result.start_y = start.y();
    result.start_height = start.height();
    result.end_x = end.maxX();
    result.end_y = end.y();
    result.end_height = end.height();
    bool changed = !core.published_selection || !(*core.published_selection == selection);
    if (changed) {
        core.published_selection = selection;
        auto text = frame->editor().selectedText().utf8();
        std::snprintf(result.text, sizeof(result.text), "%s", text.data() ? text.data() : "");
        pthread_mutex_lock(&core.lock);
        core.shared.selection_text = WTF::move(text);
    } else {
        pthread_mutex_lock(&core.lock);
        std::memcpy(result.text, core.shared.selection.text, sizeof(result.text));
    }
    core.shared.selection = result;
    pthread_mutex_unlock(&core.lock);
}

// layout and display-list recording stay on WebCore, raster work never holds this thread
// the page moved and nothing in it changed: the raster holds the same pictures and places the layers for the new position itself
static bool onlyScrolled(const WebSix::Scene& before, const WebSix::Scene& after)
{
    if (before.scale != after.scale || before.width != after.width || before.height != after.height || before.page_zoom != after.page_zoom
        || before.layers.size() != after.layers.size() || !before.error.empty() || !after.error.empty())
        return false;
    float delta = after.scroll_y - before.scroll_y;
    for (size_t i = 0; i < after.layers.size(); ++i) {
        const auto& old = before.layers[i];
        const auto& now = after.layers[i];
        if (old.version != now.version || old.animations.size() != now.animations.size()
            || !WebSix::sameLayerState(WebSix::scrolledLayerState(old.state, delta), now.state))
            return false;
        for (size_t j = 0; j < now.animations.size(); ++j) {
            if (old.animations[j].state.id != now.animations[j].state.id)
                return false;
        }
    }
    return true;
}

static bool tick_core(websix_core& core)
{
    auto error = core.raster->error();
    if (!error.empty() && core.state != WEBSIX_LOAD_FAILED)
        fail_load(core, error.c_str());
    if (!core.rendering && !core.dirty && !core.media_dirty)
        return false;
    auto began = MonotonicTime::now();
    // a page that arrives is styled and laid out anew for each pass, which took more than half of the time the page needed.
    // the passes get a quarter of it, so the first ones come at once and those of a large page seldom
    static const double share = [] { const char* text = getenv("W6_SPARING"); return text ? atof(text) : small_phone() ? 3 : 1; }();
    static const double most = small_phone() ? 1 : 0.2;
    if (core.state == WEBSIX_LOAD_LOADING)
        WebSixScriptLimits::noteContent(core);
    bool sparing = share > 0 && core.state == WEBSIX_LOAD_LOADING;
    if (sparing && began < core.next_loading_pass) {
        WebSixCoreThread::putOff();
        return false;
    }
    auto spare = makeScopeExit([&core, sparing, began] {
        auto end = MonotonicTime::now();
        core.next_loading_pass = sparing ? end + std::min((end - began) * share, Seconds(most)) : MonotonicTime();
    });
    if (core.rendering) {
        core.rendering = false;
        tell_full_height(core);
        // a page that asks for overflow-y: scroll gets a scrollbar of its own whatever setCanHaveScrollbars said. nobody sees it under the page view,
        // and its layer was painted anew with every move
        if (RefPtr main = core.page->localMainFrame(); main && main->view() && (main->view()->verticalScrollbar() || main->view()->horizontalScrollbar()))
            main->view()->setScrollbarModes(ScrollbarMode::AlwaysOff, ScrollbarMode::AlwaysOff, true, true);
        core.page->updateRendering();
        core.page->finalizeRenderingUpdate({ });
        core.stats.rendering_ms += static_cast<long long>((MonotonicTime::now() - began).milliseconds());
        ++core.stats.rendering_updates;
    }
    RefPtr view = core.page->localMainFrame()->view();
    if (!view || !core.width || !core.height)
        return false;
    auto layout_began = MonotonicTime::now();
    view->updateLayoutAndStyleIfNeededRecursive();
    core.stats.layout_ms += static_cast<long long>((MonotonicTime::now() - layout_began).milliseconds());
    if (view->needsLayout())
        return false;
    publish_scrollers(core, *view);
    websix_media_publish(core, *view);
    auto scene = websixRecordScene(core.graphics_root.get(), *view, core.width, core.height,
        economy_raster.load() ? 1 : core.scale, ++core.scene_generation);
    scene->page_zoom = core.page_zoom_percent;
    scene->scroll_revision = core.applied_scroll_revision;
    bool changed = !core.recorded_scene || core.recorded_scene->scale != scene->scale
        || core.recorded_scene->width != scene->width || core.recorded_scene->height != scene->height
        || core.recorded_scene->page_zoom != scene->page_zoom
        || core.recorded_scene->scroll_y != scene->scroll_y || core.recorded_scene->layers.size() != scene->layers.size();
    if (!changed) {
        for (size_t i = 0; i < scene->layers.size(); ++i) {
            const auto& before = core.recorded_scene->layers[i];
            const auto& after = scene->layers[i];
            bool animations_changed = before.animations.size() != after.animations.size();
            if (!animations_changed) {
                for (size_t j = 0; j < after.animations.size(); ++j)
                    animations_changed = animations_changed || before.animations[j].state.id != after.animations[j].state.id;
            }
            if (before.version != after.version || !WebSix::sameLayerState(before.state, after.state) || animations_changed) {
                changed = true;
                break;
            }
        }
    }
    // the rows around the screen are not all recorded: this pass hands over what there is and another follows at once
    core.dirty = websixRecordingIncomplete();
    if (core.dirty)
        WebSixCoreThread::hurry();
    if (changed && core.recorded_scene && core.raster->error().empty() && onlyScrolled(*core.recorded_scene, *scene)) {
        core.raster->follow(scene->scroll_y, scene->scroll_revision);
        return true;
    }
    if (changed) {
        core.recorded_scene = scene;
        core.raster->submit(WTF::move(scene));
    }
    return changed;
}

static websix_input_kind compute_input_kind(websix_core& core);

// the numbers the interface reads, copied once per pass of the core thread
static void publish_state(websix_core& core)
{
    RefPtr view = core.page->localMainFrame()->view();
    int scroll = view ? view->scrollPosition().y() : 0;
    int minimum = view ? view->minimumScrollPosition().y() : 0;
    int maximum = view ? view->maximumScrollPosition().y() : 0;
    auto kind = compute_input_kind(core);
    auto stats = core.stats;
    core.raster->statistics(stats);
    if (view)
        stats.layouts = view->layoutUpdateCount();
    pthread_mutex_lock(&core.lock);
    auto& shared = core.shared;
    if (shared.loads_requested == shared.loads_started) {
        shared.state = core.state;
        shared.navigations = core.navigations;
        shared.download_navigation = core.download_navigation;
        shared.progress = core.progress;
        shared.page_error = core.page_error;
        shared.refused = core.refused.data() ? core.refused.data() : "";
        while (!core.download_events.empty()) {
            if (shared.download_events.size() >= 32) {
                websix_log(WEBSIX_LOG_WARN, "download", "the interface did not read a download event");
                shared.download_events.pop_front();
            }
            shared.download_events.push_back(core.download_events.front());
            core.download_events.pop_front();
        }
    }
    shared.secure = core.secure;
    shared.can_go_back = core.can_go_back;
    shared.can_go_forward = core.can_go_forward;
    if (core.published_history != core.history_serial) {
        core.published_history = core.history_serial;
        shared.history.clear();
        websix_navigation_snapshot snapshot;
        if (websix_navigation_read(core.navigation, &snapshot) == WEBSIX_OK) {
            shared.history_current = snapshot.current_index;
            for (uint32_t i = 0; i < snapshot.entry_count; ++i)
                shared.history.push_back(websix_navigation_entry(core.navigation, i));
        }
        shared.history_serial = core.history_serial;
    }
    shared.url = core.url.data() ? core.url.data() : "";
    shared.title = core.title.data() ? core.title.data() : "";
    shared.status = core.status;
    shared.input_kind = kind;
    shared.stats = stats;
    // a scroll the interface asked for and the core has not applied yet stays as it is
    if (!shared.scroll_pending)
        shared.scroll_y = scroll;
    shared.scroll_min = minimum;
    shared.scroll_max = maximum;
    shared.page_zoom = core.page_zoom_percent;
    if (core.visit_ready) {
        core.visit_ready = false;
        // the interface drains this every frame, a backlog means it is not running
        if (shared.visits.size() >= 16)
            shared.visits.pop_front();
        shared.visits.push_back(core.visit);
    }
    pthread_mutex_unlock(&core.lock);
}

static void apply_scroll_request(websix_core& core)
{
    if (RefPtr view = core.page->localMainFrame() ? core.page->localMainFrame()->view() : nullptr)
        apply_inner_scrolls(core, *view);
    pthread_mutex_lock(&core.lock);
    bool pending = core.shared.scroll_pending;
    int target = core.shared.scroll_y;
    uint64_t revision = core.shared.scroll_revision;
    core.shared.scroll_pending = false;
    pthread_mutex_unlock(&core.lock);
    if (!pending)
        return;
    RefPtr view = core.page->localMainFrame()->view();
    if (!view)
        return;
    auto position = view->scrollPosition();
    position.setY(std::clamp(target, view->minimumScrollPosition().y(), view->maximumScrollPosition().y()));
    // setScrollPosition moves on to the next place to rest with every step of the finger, the end of a drag does that
    if (view->snapOffsetsInfo())
        view->scrollToOffsetWithoutAnimation(FloatPoint(view->scrollOffsetFromPosition(position)));
    else
        view->setScrollPosition(position);
    core.applied_scroll_revision = revision;
    core.next_loading_pass = { };
    core.rendering = true;
}

// some pages search themselves from a timer for ever, for ads most of the time, and keep a processor busy while nobody touches them. once nothing
// has been touched or has changed for a few seconds, their repeating timers come together once a second, as webkit does it for a page that is
// covered. the first change or finger ends that
static void calm_timers(websix_core& core, bool changed)
{
    static constexpr long long quietMs = 3000, sampleMs = 2000;
    auto calm = [&core](bool on) {
        if (core.timers_calm == on)
            return;
        core.timers_calm = on;
        core.page->forEachDocument([on](Document& document) { document.setTimerThrottlingEnabled(on); });
    };
    long long now = steady_ms();
    auto playing = core.page->mediaState();
    if (changed || core.state == WEBSIX_LOAD_LOADING || playing.contains(MediaProducerMediaState::IsPlayingAudio) || playing.contains(MediaProducerMediaState::IsPlayingVideo))
        core.last_change_ms = now;
    long long quiet = now - std::max(core.last_change_ms, core.last_input_ms.load());
    if (quiet < quietMs)
        calm(false);
    if (now - core.usage_since_ms < sampleMs)
        return;
    long long used = WebSixCoreThread::cpuMilliseconds();
    double share = static_cast<double>(used - core.usage_ms) / (now - core.usage_since_ms);
    bool measured = core.usage_since_ms;
    core.usage_since_ms = now;
    core.usage_ms = used;
    if (measured && quiet >= quietMs + sampleMs && share > 0.12)
        calm(true);
}

static bool core_thread_tick()
{
    auto stamp_pass = makeScopeExit([] { last_pass_ms = steady_ms(); });
    // timers, scripts and network callbacks run in the run loop between ticks, their share is the processor
    // time the thread used since the last tick ended
    static long long last_end_ms = 0;
    long long started_ms = WebSixCoreThread::cpuMilliseconds();
    static MonotonicTime last_tick;
    auto tick_time = MonotonicTime::now();
    long long gap_ms = last_tick ? static_cast<long long>((tick_time - last_tick).milliseconds()) : 0;
    last_tick = tick_time;
    // a script may add a window while this pass runs, the vector can move underneath an iterator
    size_t count = live_cores().size();
    bool counted = false;
    for (size_t index = 0; index < count; ++index) {
        auto* core = live_cores()[index];
        if (core->suspended)
            continue;
        if (!counted) {
            counted = true;
            core->stats.events_ms += started_ms - last_end_ms;
            ++core->stats.ticks;
            if (gap_ms > 100)
                ++core->stats.slow_ticks;
            core->stats.longest_tick_gap_ms = std::max(core->stats.longest_tick_gap_ms, gap_ms);
        }
        apply_scroll_request(*core);
        if (core->unseen)
            core->rendering = core->dirty = false;
        else
            calm_timers(*core, tick_core(*core));
        publish_selection(*core);
        publish_state(*core);
    }
    // bytecode that scripts gathered is written once the pages have been quiet for a moment, one script for each tick
    static MonotonicTime last_busy;
    auto now = MonotonicTime::now();
    bool busy = false;
    for (auto* core : live_cores())
        busy = busy || (!core->suspended && (core->state == WEBSIX_LOAD_LOADING || core->rendering || core->raster->pending() || core->dirty));
    if (busy || !last_busy)
        last_busy = now;
    else if ((now - last_busy) >= 1500_ms && WebSixBytecodeCache::pending())
        WebSixBytecodeCache::flush(1);
    last_end_ms = WebSixCoreThread::cpuMilliseconds();
    return busy;
}

extern "C" int websix_core_tick(websix_core* core, websix_frame* frame)
{
    if (!core || !frame)
        return 0;
    return core->raster->takeFrame(*frame);
}

extern "C" websix_scene* websix_core_take_scene(websix_core* core)
{
    return core ? core->raster->takeScene() : nullptr;
}

// how long the core thread has been away from its passes, 0 while the app is in the background or no page exists yet
extern "C" long long websix_core_stalled_ms(void)
{
    long long last = last_pass_ms.load();
    if (!last || WebSixCoreThread::isPaused())
        return 0;
    return std::max(0LL, steady_ms() - last);
}

// a script that runs without end keeps the core thread, so this is for the interface thread. the request is
// dropped when no script runs, a pending one would end the next script that starts
extern "C" int websix_stop_scripts(void)
{
    auto* vm = script_vm.load();
    if (!vm || !vm->isEntered())
        return 0;
    vm->notifyNeedTermination();
    return 1;
}

extern "C" void websix_set_options(const websix_options* options)
{
    if (!options)
        return;
    pthread_mutex_lock(&options_lock);
    page_options = *options;
    pthread_mutex_unlock(&options_lock);
    bool blocked = options->block_third_party_cookies != 0;
    WebSixCoreThread::post([blocked] {
        WebSixCookies::setThirdPartyBlocked(blocked);
        for (auto* core : live_cores())
            core_apply_options(*core);
    });
}

extern "C" void websix_set_economy_raster(int enabled)
{
    if (economy_raster.exchange(enabled ? 1 : 0) == (enabled ? 1 : 0))
        return;
    WebSixCoreThread::post([] {
        for (auto* core : live_cores()) {
            core->raster->reset();
            core->recorded_scene.reset();
            core->dirty = true;
        }
    });
}

extern "C" int websix_core_painting(websix_core* core)
{
    return core && core->raster->pending();
}

extern "C" void websix_core_read_stats(websix_core* core, websix_core_stats* stats)
{
    if (!stats)
        return;
    *stats = { };
    if (!core)
        return;
    pthread_mutex_lock(&core->lock);
    *stats = core->shared.stats;
    pthread_mutex_unlock(&core->lock);
}

// the move is decided here against the limits the core thread published, so a page that is busy still follows the finger
extern "C" int websix_core_scroll(websix_core* core, int delta_y)
{
    if (core)
        core->last_input_ms = steady_ms();
    if (!core)
        return 0;
    pthread_mutex_lock(&core->lock);
    auto& shared = core->shared;
    int before = shared.scroll_y;
    int target = std::clamp(before + std::clamp(delta_y, -2048, 2048), shared.scroll_min, std::max(shared.scroll_min, shared.scroll_max));
    int moved = target - before;
    uint64_t revision = shared.scroll_revision;
    if (moved) {
        shared.scroll_y = target;
        shared.scroll_pending = true;
        revision = ++shared.scroll_revision;
    }
    pthread_mutex_unlock(&core->lock);
    if (moved) {
        float speed = core->raster->scroll(target, revision);
        // half of the screen that is recorded beyond the visible one may pass by until the page is recorded anew
        WebSixCoreThread::pageMoves(static_cast<int64_t>(core->height * 0.5f / std::max(speed, 1.0f) * 1000000));
    }
    return moved;
}

extern "C" void websix_core_scroll_range(websix_core* core, int* minimum, int* maximum)
{
    *minimum = *maximum = 0;
    if (!core)
        return;
    pthread_mutex_lock(&core->lock);
    *minimum = core->shared.scroll_min;
    *maximum = std::max(core->shared.scroll_min, core->shared.scroll_max);
    pthread_mutex_unlock(&core->lock);
}

extern "C" void websix_core_read_scroll_state(websix_core* core, websix_scroll_state* state)
{
    if (!state)
        return;
    *state = { };
    if (!core)
        return;
    pthread_mutex_lock(&core->lock);
    state->root_y = core->shared.scroll_y;
    for (auto& area : core->shared.scrollers) {
        if (state->count == WEBSIX_MAX_SCROLL_AREAS)
            break;
        auto& offset = state->areas[state->count++];
        offset.id = area.id;
        offset.x = area.left + area.pending_x;
        offset.y = area.top + area.pending_y;
    }
    pthread_mutex_unlock(&core->lock);
}

extern "C" int websix_core_scroll_offset(websix_core* core, uint64_t id, int* x, int* y)
{
    if (!x || !y)
        return 0;
    *x = *y = 0;
    if (!core || !id)
        return 0;
    pthread_mutex_lock(&core->lock);
    bool found = id == 1;
    if (id == 1)
        *y = core->shared.scroll_y;
    else {
        for (auto& area : core->shared.scrollers) {
            if (area.id == id) {
                *x = area.left + area.pending_x;
                *y = area.top + area.pending_y;
                found = true;
                break;
            }
        }
    }
    pthread_mutex_unlock(&core->lock);
    return found;
}

extern "C" int websix_core_scroll_inner(websix_core* core, int x, int y, int dx, int dy, int* rest_dx, int* rest_dy)
{
    if (core)
        core->last_input_ms = steady_ms();
    int remaining_x = dx, remaining_y = dy;
    bool consumed = false;
    if (core) {
        pthread_mutex_lock(&core->lock);
        auto& shared = core->shared;
        int point_x = x + shared.scrollers_scroll_x;
        int point_y = y + shared.scrollers_scroll_y;
        // the smallest block under the point first, the page gets what the blocks around it cannot take
        std::vector<size_t> order;
        for (size_t i = 0; i < shared.scrollers.size(); ++i) {
            auto& entry = shared.scrollers[i];
            if (point_x >= entry.x && point_x < entry.x + entry.width && point_y >= entry.y && point_y < entry.y + entry.height)
                order.push_back(i);
        }
        std::sort(order.begin(), order.end(), [&](size_t a, size_t b) {
            auto& first = shared.scrollers[a];
            auto& second = shared.scrollers[b];
            return static_cast<long long>(first.width) * first.height < static_cast<long long>(second.width) * second.height;
        });
        auto room = [](int position, int wanted, int maximum) { return std::clamp(position + wanted, 0, maximum) - position; };
        for (size_t index : order) {
            auto& entry = shared.scrollers[index];
            int move_x = entry.scrolls_x && remaining_x ? room(entry.left + entry.pending_x, remaining_x, entry.max_left) : 0;
            int move_y = entry.scrolls_y && remaining_y ? room(entry.top + entry.pending_y, remaining_y, entry.max_top) : 0;
            if (!move_x && !move_y)
                continue;
            entry.pending_x += move_x;
            entry.pending_y += move_y;
            remaining_x -= move_x;
            remaining_y -= move_y;
            // a long drag between two passes of the core thread is one movement, the queue stays short
            if (!shared.inner_scrolls.empty() && shared.inner_scrolls.back().id == entry.id) {
                shared.inner_scrolls.back().dx += move_x;
                shared.inner_scrolls.back().dy += move_y;
            } else if (shared.inner_scrolls.size() < 64)
                shared.inner_scrolls.push_back({ entry.id, move_x, move_y });
            consumed = true;
            if (!remaining_x && !remaining_y)
                break;
        }
        pthread_mutex_unlock(&core->lock);
        if (consumed)
            WebSixCoreThread::wake();
    }
    if (rest_dx)
        *rest_dx = remaining_x;
    if (rest_dy)
        *rest_dy = remaining_y;
    return consumed ? 1 : 0;
}

extern "C" uint64_t websix_core_snap_target(websix_core* core, int x, int y, int vertical, float glide, float velocity, int* target)
{
    if (!core || !target)
        return 0;
    auto axis = vertical ? ScrollEventAxis::Vertical : ScrollEventAxis::Horizontal;
    pthread_mutex_lock(&core->lock);
    auto& shared = core->shared;
    int point_x = x + shared.scrollers_scroll_x;
    int point_y = y + shared.scrollers_scroll_y;
    // the block that takes the movement of this axis, as websix_core_scroll_inner finds it
    const decltype(shared.scrollers)::value_type* block = nullptr;
    for (auto& entry : shared.scrollers) {
        if (point_x < entry.x || point_x >= entry.x + entry.width || point_y < entry.y || point_y >= entry.y + entry.height || !(vertical ? entry.scrolls_y : entry.scrolls_x))
            continue;
        int at = vertical ? entry.top + entry.pending_y : entry.left + entry.pending_x;
        int most = vertical ? entry.max_top : entry.max_left;
        if ((velocity > 0 && at >= most) || (velocity < 0 && at <= 0))
            continue;
        if (!block || static_cast<long long>(entry.width) * entry.height < static_cast<long long>(block->width) * block->height)
            block = &entry;
    }
    uint64_t id = 0;
    LayoutPoint at;
    LayoutSize size;
    int most = 0;
    std::shared_ptr<const LayoutScrollSnapOffsetsInfo> places;
    if (block) {
        id = block->id;
        places = block->snap;
        at = { block->left + block->pending_x, block->top + block->pending_y };
        size = { block->width, block->height };
        most = vertical ? block->max_top : block->max_left;
    } else if (vertical) {
        id = 1;
        places = shared.page_snap;
        at = { 0, shared.scroll_y - shared.scroll_min };
        size = { static_cast<int>(core->width), static_cast<int>(core->height) };
        most = shared.scroll_max - shared.scroll_min;
    }
    int origin = id == 1 ? shared.scroll_min : 0;
    pthread_mutex_unlock(&core->lock);
    if (!places)
        return 0;
    auto end = at;
    LayoutUnit from = vertical ? at.y() : at.x();
    LayoutUnit wanted { std::clamp(from.toFloat() + glide, 0.0f, static_cast<float>(most)) };
    vertical ? end.setY(wanted) : end.setX(wanted);
    auto result = places->closestSnapOffset(axis, size, end, velocity, velocity ? std::optional { from } : std::nullopt);
    if (!result.second)
        return 0;
    *target = std::clamp(result.first.round(), 0, most) + origin;
    return id;
}

extern "C" int websix_core_page_zoom(websix_core* core)
{
    if (!core)
        return WEBSIX_ZOOM_DEFAULT;
    pthread_mutex_lock(&core->lock);
    int result = core->shared.page_zoom;
    pthread_mutex_unlock(&core->lock);
    return result;
}

// the layout is zoomed, not stretched: the page reflows to the narrower width and keeps the row under the fingers where it was
extern "C" void websix_core_set_page_zoom(websix_core* core, int percent, int focal_y)
{
    if (!core)
        return;
    percent = websix_zoom_clamp_fit(percent);
    focal_y = std::clamp(focal_y, 0, 16384);
    WebSixCoreThread::post([core, percent, focal_y] {
        if (!websix_core_is_live(core) || core->page_zoom_percent == percent)
            return;
        RefPtr frame = core->page->localMainFrame();
        RefPtr view = frame ? frame->view() : nullptr;
        if (!view)
            return;
        // the scroll the finger asked for last may not have reached the page yet
        pthread_mutex_lock(&core->lock);
        int scroll = core->shared.scroll_y;
        pthread_mutex_unlock(&core->lock);
        int before = core->page_zoom_percent;
        core->page_zoom_percent = percent;
        core_apply_options(*core);
        view->updateLayoutAndStyleIfNeededRecursive();
        int minimum = view->minimumScrollPosition().y();
        int maximum = view->maximumScrollPosition().y();
        int target = websix_zoom_anchor_scroll(scroll, focal_y, before, percent, minimum, maximum);
        auto position = view->scrollPosition();
        position.setY(target);
        view->setScrollPosition(position);
        pthread_mutex_lock(&core->lock);
        core->shared.scroll_y = target;
        core->shared.scroll_min = minimum;
        core->shared.scroll_max = maximum;
        core->shared.scroll_pending = false;
        core->shared.page_zoom = percent;
        pthread_mutex_unlock(&core->lock);
        core->dirty = true;
        core->rendering = true;
    });
}

// the layout follows the mode at once for the site that is open, the interface reloads the page for the user agent
extern "C" void websix_core_set_desktop(websix_core* core, int enabled)
{
    if (!core)
        return;
    bool on = enabled != 0;
    pthread_mutex_lock(&core->lock);
    core->shared.desktop = on;
    pthread_mutex_unlock(&core->lock);
    WebSixCoreThread::post([core, on] {
        if (core->desktop == on)
            return;
        core->desktop = on;
        setWebSixDesktopPage(*core->page, on);
        // what the other mode loaded stays in the process memory cache under its address: resources the page
        // still shows are kept by their owners, the rest is dropped so the next load of this page asks the
        // network
        MemoryCache::singleton().evictResources();
        websix_core_set_page_zoom(core, desktop_zoom_percent(*core), 0);
    });
}

extern "C" int websix_core_desktop(websix_core* core)
{
    if (!core)
        return 0;
    pthread_mutex_lock(&core->lock);
    int result = core->shared.desktop ? 1 : 0;
    pthread_mutex_unlock(&core->lock);
    return result;
}

static void publish_find(websix_core& core, bool active)
{
    pthread_mutex_lock(&core.lock);
    core.shared.find.active = active ? 1 : 0;
    core.shared.find.count = active ? core.find_count : 0;
    core.shared.find.index = active ? core.find_index : 0;
    pthread_mutex_unlock(&core.lock);
}

// a mark is as high as its line, higher than what a text draws again by itself: pieces of old marks stayed above the words
static void repaint_marks(websix_core& core)
{
    for (RefPtr<Frame> frame = core.page->mainFrame(); frame; frame = frame->tree().traverseNext()) {
        RefPtr local = dynamicDowncast<LocalFrame>(frame.get());
        if (CheckedPtr view = local ? local->contentRenderer() : nullptr)
            view->repaintViewAndCompositedLayers();
    }
}

static void find_clear_now(websix_core& core)
{
    core.page->unmarkAllTextMatches();
    core.page->removeAllActiveTextMatches();
    repaint_marks(core);
    if (RefPtr frame = core.page->localMainFrame())
        frame->selection().clear();
    core.find_text = String();
    core.find_count = 0;
    core.find_index = 0;
    publish_find(core, false);
    core.dirty = true;
    core.rendering = true;
}

extern "C" void websix_core_find(websix_core* core, const char* text, int direction)
{
    if (!core)
        return;
    auto query = text ? String::fromUTF8(text) : String();
    int step = direction > 0 ? 1 : (direction < 0 ? -1 : 0);
    WebSixCoreThread::post([core, query = WTF::move(query), step]() mutable {
        RefPtr frame = core->page->localMainFrame();
        if (!frame)
            return;
        if (query.isEmpty()) {
            find_clear_now(*core);
            return;
        }
        bool restart = !step || query != core->find_text;
        if (restart) {
            core->page->unmarkAllTextMatches();
            repaint_marks(*core);
            frame->selection().clear();
            core->find_text = query;
            core->find_count = static_cast<int>(core->page->markAllMatchesForText(query, { FindOption::CaseInsensitive }, true, WEBSIX_FIND_MAX));
        }
        core->find_index = 0;
        if (core->find_count > 0) {
            // the match is selected and scrolled into view, a next or previous search starts from the selected one and wraps around the page
            FindOptions options { FindOption::CaseInsensitive, FindOption::WrapAround };
            if (step < 0)
                options.add(FindOption::Backwards);
            if (auto found = core->page->findString(query, options).range) {
                auto matches = core->page->findTextMatches(query, { FindOption::CaseInsensitive }, WEBSIX_FIND_MAX, false);
                core->find_count = static_cast<int>(matches.ranges.size());
                core->find_index = matches.indexForSelection ? static_cast<int>(*matches.indexForSelection) : core->find_count;
                // adjacent matches share a boundary
                for (int i = 0; i < core->find_count; ++i) {
                    if (matches.ranges[i] == *found) {
                        core->find_index = i + 1;
                        break;
                    }
                }
                core->find_index = std::clamp(core->find_index, core->find_count ? 1 : 0, core->find_count);
            }
        }
        publish_find(*core, true);
        core->dirty = true;
        core->rendering = true;
    });
}

static void post_search(websix_core* core, const char* text, Function<void(websix_core&, const String&)>&& search)
{
    if (!core)
        return;
    pthread_mutex_lock(&core->lock);
    ++core->shared.finds_pending;
    pthread_mutex_unlock(&core->lock);
    WebSixCoreThread::post([core, query = text ? String::fromUTF8(text) : String(), search = WTF::move(search)] {
        search(*core, query);
        pthread_mutex_lock(&core->lock);
        --core->shared.finds_pending;
        pthread_mutex_unlock(&core->lock);
    });
}

extern "C" void websix_core_find_count(websix_core* core, const char* text)
{
    post_search(core, text, [](websix_core& core, const String& query) {
        core.find_index = 0;
        core.find_count = query.isEmpty() ? 0 : static_cast<int>(core.page->countFindMatches(query, { FindOption::CaseInsensitive }, WEBSIX_FIND_MAX));
        publish_find(core, true);
    });
}

extern "C" void websix_core_find_step(websix_core* core, const char* text, int direction)
{
    post_search(core, text, [direction](websix_core& core, const String& query) {
        if (query.isEmpty())
            return find_clear_now(core);
        // the ranges are looked for anew each time, the page may have changed since
        auto ranges = core.page->findTextMatches(query, { FindOption::CaseInsensitive }, WEBSIX_FIND_MAX, false).ranges;
        int count = static_cast<int>(ranges.size());
        bool restart = !direction || query != core.find_text || !core.find_index;
        int index = restart ? (direction < 0 ? count : 1) : core.find_index + (direction < 0 ? -1 : 1);
        core.find_text = query;
        core.find_count = count;
        core.find_index = !count ? 0 : index < 1 ? count : index > count ? 1 : index;
        core.page->removeAllActiveTextMatches();
        if (count) {
            // a place inside a closed section opens it. one that still cannot be seen is passed over
            for (int tried = 0; tried < std::min(count, 100); ++tried) {
                auto range = ranges[core.find_index - 1];
                Ref container = range.start.container;
                if (revealClosedDetailsAndHiddenUntilFoundAncestors(container))
                    container->document().updateLayoutIgnorePendingStylesheets();
                IntRect rect;
                if (container->isConnected()) {
                    for (auto& part : RenderObject::absoluteTextRects(range))
                        rect.unite(part);
                }
                RefPtr view = container->document().view();
                CheckedPtr renderer = container->renderer();
                if (!rect.isEmpty() && view && renderer) {
                    addMarker(range, DocumentMarkerType::ActiveTextMatch);
                    view->setLastUserScrollType(LocalFrameView::UserScrollType::Implicit);
                    LocalFrameView::scrollRectToVisible(rect, *renderer, false, { SelectionRevealMode::Reveal, ScrollAlignment::alignCenterIfNeeded, ScrollAlignment::alignCenterIfNeeded, ShouldAllowCrossOriginScrolling::Yes });
                    break;
                }
                core.find_index = direction < 0 ? (core.find_index > 1 ? core.find_index - 1 : count) : (core.find_index < count ? core.find_index + 1 : 1);
            }
        }
        repaint_marks(core);
        publish_find(core, true);
        core.dirty = true;
        core.rendering = true;
    });
}

extern "C" int websix_core_find_pending(websix_core* core)
{
    if (!core)
        return 0;
    pthread_mutex_lock(&core->lock);
    int pending = core->shared.finds_pending;
    pthread_mutex_unlock(&core->lock);
    return pending;
}

extern "C" void websix_core_find_clear(websix_core* core)
{
    if (!core)
        return;
    WebSixCoreThread::post([core] { find_clear_now(*core); });
}

extern "C" void websix_core_find_state(websix_core* core, websix_find_state* out)
{
    if (!out)
        return;
    *out = { };
    if (!core)
        return;
    pthread_mutex_lock(&core->lock);
    *out = core->shared.find;
    pthread_mutex_unlock(&core->lock);
}

extern "C" int websix_core_scroll_y(websix_core* core)
{
    if (!core)
        return 0;
    pthread_mutex_lock(&core->lock);
    int result = core->shared.scroll_y;
    pthread_mutex_unlock(&core->lock);
    return result;
}

// a finger, not a mouse: youtube pauses on a mouse click and shows its buttons on a touch
// the pointer of the first finger, as PointerEvent::pointerIdForTouchPoint counts
static constexpr PointerID touchPointer = mousePointerID + 1;

class WebSixTapEvent final : public PlatformMouseEvent {
public:
    WebSixTapEvent(PlatformEvent::Type type, const IntPoint& point, bool moved)
        : PlatformMouseEvent(DoublePoint(point), DoublePoint(point), moved ? MouseButton::None : MouseButton::Left, type, moved ? 0 : 1, { }, MonotonicTime::now(), 0, SyntheticClickType::OneFingerTap, MouseEventInputSource::UserDriven, touchPointer)
    {
        // the touch before it was the pointer, these are only the mouse events that follow a tap
        m_pointerType = touchPointerEventType();
        m_buttons = type == PlatformEvent::Type::MousePressed ? 1 : 0;
    }
};

static void send_mouse(LocalFrame& frame, PlatformEvent::Type type, const IntPoint& point)
{
    WebSixTapEvent event(type, point, type == PlatformEvent::Type::MouseMoved);
    if (type == PlatformEvent::Type::MousePressed)
        frame.eventHandler().handleMousePressEvent(event);
    else if (type == PlatformEvent::Type::MouseReleased)
        frame.eventHandler().handleMouseReleaseEvent(event);
    else
        frame.eventHandler().handleMouseMoveEvent(event);
}

static RefPtr<HTMLTextFormControlElement> text_control_at(Node* node)
{
    for (RefPtr current = node; current; current = current->parentOrShadowHostElement()) {
        if (RefPtr input = dynamicDowncast<HTMLInputElement>(current.get()); input && input->isTextField()
            && !input->isPasswordField() && !input->isDisabledFormControl())
            return input;
        if (RefPtr area = dynamicDowncast<HTMLTextAreaElement>(current.get()); area && !area->isDisabledFormControl())
            return area;
    }
    return nullptr;
}

// the point is in the page the interface shows, at the scroll position it asked for last. the two ends of a
// selection are found as a mouse finds them. a hit test counts from the top of the page, not of the view
static bool select_between(websix_core& core, int from_x, int from_document_y, int to_x, int to_document_y)
{
    RefPtr frame = core.page->localMainFrame();
    if (!frame || !frame->view())
        return false;
    // text the page marks as not selectable is skipped, the position lookup would take the nearest text that can be
    RefPtr<HTMLTextFormControlElement> control;
    bool first = true;
    for (auto point : { IntPoint(from_x, from_document_y), IntPoint(to_x, to_document_y) }) {
        auto hit = frame->eventHandler().hitTestResultAtPoint(point, { HitTestRequest::Type::ReadOnly, HitTestRequest::Type::AllowChildFrameContent });
        RefPtr node = hit.innerNode();
        CheckedPtr renderer = node ? node->renderer() : nullptr;
        auto field = text_control_at(node.get());
        if (first)
            control = field;
        else if (control != field)
            return false;
        first = false;
        if (!renderer || (!field && renderer->style().usedUserSelect() == UserSelect::None))
            return false;
    }
    auto from = frame->visiblePositionForPoint(IntPoint(from_x, from_document_y));
    auto to = frame->visiblePositionForPoint(IntPoint(to_x, to_document_y));
    if (from.isNull() || to.isNull())
        return false;
    if (control && (text_control_at(from.deepEquivalent().anchorNode()) != control
        || text_control_at(to.deepEquivalent().anchorNode()) != control))
        return false;
    VisibleSelection selection(from, to);
    selection.expandUsingGranularity(TextGranularity::WordGranularity);
    if (!selection.isRange() || selection.isInPasswordField())
        return false;
    if (control && (text_control_at(selection.start().anchorNode()) != control
        || text_control_at(selection.end().anchorNode()) != control))
        return false;
    auto options = FrameSelection::defaultSetSelectionOptions(UserTriggered::Yes);
    if (control)
        options.add(FrameSelection::SetSelectionOption::FireSelectEvent);
    else
        // the text is under the finger. a page with places to rest at went on to the next one with each word
        options.remove(FrameSelection::SetSelectionOption::RevealSelection);
    frame->selection().setSelection(selection, options);
    core.rendering = true;
    return true;
}

extern "C" void websix_core_select_word(websix_core* core, int x, int y)
{
    if (!core)
        return;
    int document_y = websix_core_scroll_y(core) + y;
    WebSixCoreThread::post([core, x, document_y] { select_between(*core, x, document_y, x, document_y); });
}

extern "C" void websix_core_select_range(websix_core* core, int from_x, int from_y, int to_x, int to_y)
{
    if (!core)
        return;
    int scroll = websix_core_scroll_y(core);
    WebSixCoreThread::post([core, from_x, from_document = scroll + from_y, to_x, to_document = scroll + to_y] {
        // a finger the page still has selects nothing on its way
        if (core->press_on_target || core->touch_open)
            return;
        select_between(*core, from_x, from_document, to_x, to_document);
    });
}

// a hit address the interface may open or copy: web addresses only, a javascript or data address does nothing useful on a sheet
static bool copy_hit_url(const URL& url, char* out, size_t capacity)
{
    if (url.isEmpty() || !url.protocolIsInHTTPFamily())
        return false;
    CString text = url.string().utf8();
    if (text.length() >= capacity)
        return false;
    std::memcpy(out, text.data(), text.length() + 1);
    return true;
}

static void cancel_open_touch(websix_core&, LocalFrame&);

extern "C" void websix_core_long_press(websix_core* core, int x, int y)
{
    if (core)
        core->last_input_ms = steady_ms();
    if (!core)
        return;
    int document_y = websix_core_scroll_y(core) + y;
    WebSixCoreThread::post([core, x, y, document_y] {
        RefPtr frame = core->page->localMainFrame();
        if (!frame || !frame->view())
            return;
        core->touch_held = true;
        // a page that cancelled the touchstart keeps the finger, such as the pad of a game
        if (core->touch_open && core->touch_start_prevented) {
            core->press_on_target = true;
            core->press_passes_through = false;
            return;
        }
        auto hit = frame->eventHandler().hitTestResultAtPoint(IntPoint(x, document_y),
            { HitTestRequest::Type::ReadOnly, HitTestRequest::Type::AllowChildFrameContent });
        auto found = std::make_unique<websix_hit>();
        std::memset(found.get(), 0, sizeof(*found));
        found->x = x;
        found->y = y;
        bool link = copy_hit_url(hit.absoluteLinkURL(), found->link, sizeof(found->link));
        bool image = copy_hit_url(hit.absoluteImageURL(), found->image, sizeof(found->image));
        bool media = copy_hit_url(hit.absoluteMediaURL(), found->media, sizeof(found->media));
        core->press_on_target = link || image || media;
        core->press_passes_through = false;
        if (!core->press_on_target) {
            // blank areas and controls stay slow taps unless the hit is in editable text
            RefPtr node = hit.innerNode();
            bool onText = node && (node->isTextNode() || node->hasEditableStyle());
            auto field = text_control_at(node.get());
            if (field) {
                field->focus(FocusOptions { .preventScroll = true });
                core->press_passes_through = !select_between(*core, x, document_y, x, document_y);
                if (!core->press_passes_through)
                    cancel_open_touch(*core, *frame);
                return;
            }
            for (RefPtr ancestor = onText ? node->parentOrShadowHostElement() : nullptr; ancestor; ancestor = ancestor->parentOrShadowHostElement()) {
                if (is<HTMLFormControlElement>(*ancestor)) {
                    onText = false;
                    break;
                }
            }
            core->press_passes_through = !onText || !select_between(*core, x, document_y, x, document_y);
            if (!core->press_passes_through)
                cancel_open_touch(*core, *frame);
            return;
        }
        cancel_open_touch(*core, *frame);
        // a selection that was open would stay under the sheet
        frame->selection().clear();
        core->rendering = true;
        if (link) {
            String text = hit.textContent().simplifyWhiteSpace(deprecatedIsSpaceOrNewline);
            std::snprintf(found->link_text, sizeof(found->link_text), "%s", text.left(80).utf8().data());
        }
        pthread_mutex_lock(&core->lock);
        if (core->shared.hits.size() < 4)
            core->shared.hits.push_back(WTF::move(found));
        pthread_mutex_unlock(&core->lock);
    });
}

extern "C" void websix_core_download(websix_core* core, const char* url)
{
    if (!core || !url)
        return;
    std::string address(url);
    WebSixCoreThread::post([core, address] {
        // the session was changed meanwhile, the file would take the cookies of the other one
        if (core->is_private != WebSixPrivateSession::active())
            return;
        RefPtr frame = core->page->localMainFrame();
        URL target { String::fromUTF8(address.c_str()) };
        if (!frame || !target.isValid() || !target.protocolIsInHTTPFamily()) {
            websix_core_message(*core, "Этот файл не удалось загрузить");
            core_download_event(*core, false);
            return;
        }
        // asked the way a click on the link would ask: the page is the referrer and the first party
        ResourceRequest request { URL(target) };
        if (RefPtr document = frame->document()) {
            request.setHTTPReferrer(document->url().string());
            request.setFirstPartyForCookies(document->url());
        }
        request.setHTTPUserAgent(frame->loader().userAgent(target));
        bool started = WebSixDownloads::start(request, String(), true);
        core_download_event(*core, started);
        if (started)
            websix_core_message(*core, "Загрузка файла началась");
        else
            websix_core_message(*core, "Этот файл не удалось загрузить");
    });
}

extern "C" int websix_core_take_hit(websix_core* core, websix_hit* out)
{
    if (!core || !out)
        return 0;
    pthread_mutex_lock(&core->lock);
    bool taken = !core->shared.hits.empty();
    if (taken) {
        *out = *core->shared.hits.front();
        core->shared.hits.pop_front();
    }
    pthread_mutex_unlock(&core->lock);
    return taken ? 1 : 0;
}

extern "C" void websix_core_select_all(websix_core* core)
{
    if (!core)
        return;
    WebSixCoreThread::post([core] {
        if (RefPtr frame = core->page->localMainFrame()) {
            frame->selection().selectAll();
            core->rendering = true;
        }
    });
}

websix_core* websix_core_for_page(const WebCore::Page* page)
{
    for (auto* core : live_cores()) {
        if (core->page.get() == page)
            return core;
    }
    return nullptr;
}

void websix_core_ask_credentials(websix_core& core, const String& host, int port, const String& realm, const String& scheme, bool secure, unsigned failures,
                                 std::function<void(std::optional<std::pair<String, String>>)>&& answer)
{
    websix_auth_request request { };
    request.id = core.next_auth_id++;
    std::snprintf(request.host, sizeof(request.host), "%s", host.left(250).utf8().data());
    request.port = port;
    std::snprintf(request.realm, sizeof(request.realm), "%s", realm.left(250).utf8().data());
    std::snprintf(request.scheme, sizeof(request.scheme), "%s", scheme.left(15).utf8().data());
    request.secure = secure ? 1 : 0;
    request.failures = static_cast<int>(failures);
    core.auth_waiting[request.id] = WTF::move(answer);
    pthread_mutex_lock(&core.lock);
    core.shared.auth_requests.push_back(request);
    pthread_mutex_unlock(&core.lock);
}

extern "C" int websix_core_take_auth(websix_core* core, websix_auth_request* out)
{
    if (!core || !out)
        return 0;
    pthread_mutex_lock(&core->lock);
    bool taken = !core->shared.auth_requests.empty();
    if (taken) {
        *out = core->shared.auth_requests.front();
        core->shared.auth_requests.pop_front();
    }
    pthread_mutex_unlock(&core->lock);
    return taken ? 1 : 0;
}

extern "C" void websix_core_auth_respond(websix_core* core, unsigned id, const char* user, const char* password)
{
    if (!core)
        return;
    std::optional<std::pair<String, String>> credentials;
    if (user)
        credentials = std::make_pair(String::fromUTF8(user), String::fromUTF8(password ? password : ""));
    WebSixCoreThread::post([core, id, credentials = WTF::move(credentials)]() mutable {
        auto found = core->auth_waiting.find(id);
        if (found == core->auth_waiting.end())
            return;
        auto answer = WTF::move(found->second);
        core->auth_waiting.erase(found);
        answer(WTF::move(credentials));
    });
}

// scripts run on one thread, so only one dialog can be open
static pthread_mutex_t dialog_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t dialog_answered = PTHREAD_COND_INITIALIZER;
static bool dialogs_enabled;
static websix_core* dialog_core;
static websix_dialog dialog;
static bool dialog_taken;
static bool dialog_accepted;
static std::string dialog_text;

extern "C" void websix_dialogs_enable(int enabled)
{
    pthread_mutex_lock(&dialog_lock);
    dialogs_enabled = enabled != 0;
    pthread_mutex_unlock(&dialog_lock);
}

static void copy_text(char* out, size_t capacity, const String& text)
{
    // cut by characters, half a character would make the whole text unreadable for the interface
    std::snprintf(out, capacity, "%s", text.left((capacity - 1) / 4).utf8().data());
}

bool core_ask(websix_core& core, LocalFrame& frame, int kind, const String& message, const String& value, String& result)
{
    // a page that asks again and again would never let the person leave
    auto now = MonotonicTime::now();
    if (now - core.dialogs_since > 10_s) {
        core.dialogs_since = now;
        core.dialogs = 0;
    }
    if (core.suspended || ++core.dialogs > 5)
        return false;
    RefPtr document = frame.document();
    pthread_mutex_lock(&dialog_lock);
    if (!dialogs_enabled || core.closing) {
        pthread_mutex_unlock(&dialog_lock);
        return false;
    }
    dialog.id = dialog.id + 1;
    dialog.kind = kind;
    copy_text(dialog.host, sizeof(dialog.host), document ? document->securityOrigin().host() : String());
    copy_text(dialog.message, sizeof(dialog.message), message);
    copy_text(dialog.value, sizeof(dialog.value), value);
    dialog_taken = dialog_accepted = false;
    dialog_text.clear();
    dialog_core = &core;
    while (dialog_core)
        pthread_cond_wait(&dialog_answered, &dialog_lock);
    bool accepted = dialog_accepted;
    if (accepted && kind == WEBSIX_DIALOG_PROMPT)
        result = String::fromUTF8(dialog_text.c_str());
    pthread_mutex_unlock(&dialog_lock);
    return accepted;
}

extern "C" int websix_core_take_dialog(websix_core* core, websix_dialog* out)
{
    if (!core || !out)
        return 0;
    pthread_mutex_lock(&dialog_lock);
    bool take = dialog_core == core && !dialog_taken;
    if (take) {
        *out = dialog;
        dialog_taken = true;
    }
    pthread_mutex_unlock(&dialog_lock);
    return take ? 1 : 0;
}

static bool end_dialog(websix_core* core, unsigned id, bool accepted, const char* text, bool dropping)
{
    pthread_mutex_lock(&dialog_lock);
    if (dialog_core && (!core || dialog_core == core || (dropping && !dialog_taken)) && (!id || dialog.id == id)) {
        dialog_accepted = accepted;
        dialog_text = text ? text : "";
        dialog_core = nullptr;
        pthread_cond_signal(&dialog_answered);
    }
    bool idle = !dialog_core;
    pthread_mutex_unlock(&dialog_lock);
    return idle;
}

extern "C" void websix_core_answer_dialog(websix_core* core, unsigned id, int accepted, const char* text)
{
    if (core)
        end_dialog(core, id, accepted != 0, text);
}

extern "C" void websix_core_drop_dialog(websix_core* core)
{
    if (core)
        end_dialog(core, 0, false, nullptr);
}

extern "C" void websix_core_select_clear(websix_core* core)
{
    if (!core)
        return;
    WebSixCoreThread::post([core] {
        if (RefPtr frame = core->page->localMainFrame()) {
            frame->selection().clear();
            core->rendering = true;
        }
    });
}

extern "C" int websix_core_selection(websix_core* core, websix_selection* out)
{
    if (!core || !out)
        return 0;
    pthread_mutex_lock(&core->lock);
    *out = core->shared.selection;
    pthread_mutex_unlock(&core->lock);
    return out->active;
}

extern "C" char* websix_core_selection_text(websix_core* core)
{
    if (!core)
        return nullptr;
    pthread_mutex_lock(&core->lock);
    char* text = core->shared.selection_text.length() ? strdup(core->shared.selection_text.data()) : nullptr;
    pthread_mutex_unlock(&core->lock);
    return text;
}

// the mouse sequence of a tap at a point of the document, on the core thread
static void click_at(websix_core& core, int x, int document_y)
{
    RefPtr frame = core.page->localMainFrame();
    if (!frame || !frame->view())
        return;
    IntPoint point(x, document_y - frame->view()->scrollPosition().y());
    // a list with several choices is operated by the sheet of the interface, a tap on it would only replace the choice with one item
    if (websix_tap_multiple_select(core, *frame, IntPoint(x, document_y))) {
        core.rendering = true;
        return;
    }
    send_mouse(*frame, PlatformEvent::Type::MouseMoved, point);
    send_mouse(*frame, PlatformEvent::Type::MousePressed, point);
    send_mouse(*frame, PlatformEvent::Type::MouseReleased, point);
    core.rendering = true;
}

// one finger as the page sees it, the shape of the synthetic touch of EventHandler that is private to its file
class WebSixTouchPoint final : public PlatformTouchPoint {
public:
    WebSixTouchPoint(State state, const IntPoint& point, unsigned id = 0)
    {
        m_id = id;
        m_state = state;
        m_screenPos = DoublePoint(point);
        m_pos = DoublePoint(point);
        m_radius = { 1, 1 };
        m_rotationAngle = 0;
        m_twist = 0;
        m_force = 1;
    }
};

class WebSixTouchEvent final : public PlatformTouchEvent {
public:
    WebSixTouchEvent(PlatformEvent::Type type, PlatformTouchPoint::State state, const IntPoint& point)
    {
        m_type = type;
        m_timestamp = MonotonicTime::now();
        m_touchPoints.append(WebSixTouchPoint(state, point));
    }
    WebSixTouchEvent(PlatformEvent::Type type, Vector<PlatformTouchPoint>&& points)
    {
        m_type = type;
        m_timestamp = MonotonicTime::now();
        m_touchPoints = WTF::move(points);
    }
};

static bool send_touch(LocalFrame& frame, PlatformEvent::Type type, PlatformTouchPoint::State state, const IntPoint& point)
{
    WebSixTouchEvent event(type, state, point);
    const auto handled = frame.eventHandler().handleTouchEvent(event);
    return handled.has_value() && handled.value();
}

// the finger belongs to a selection or a sheet from here on
static void cancel_open_touch(websix_core& core, LocalFrame& frame)
{
    if (!core.touch_open)
        return;
    core.touch_open = false;
    if (core.second_open) {
        core.second_open = false;
        WebSixTouchEvent event(PlatformEvent::Type::TouchCancel, { WebSixTouchPoint(PlatformTouchPoint::TouchCancelled, core.touch_last), WebSixTouchPoint(PlatformTouchPoint::TouchCancelled, core.second_last, 1) });
        frame.eventHandler().handleTouchEvent(event);
        return;
    }
    send_touch(frame, PlatformEvent::Type::TouchCancel, PlatformTouchPoint::TouchCancelled, core.touch_last);
}

// https://w3c.github.io/pointerevents/#the-touch-action-css-property, the style already holds what the ancestors leave
// the finger goes this way: the box that will scroll under it gets its layers before the first movement of the interface arrives
static void ready_scroller(LocalFrame& frame, const IntPoint& point, bool across)
{
    auto hit = frame.eventHandler().hitTestResultAtPoint(point, { HitTestRequest::Type::ReadOnly, HitTestRequest::Type::AllowChildFrameContent });
    RefPtr node = hit.innerNode();
    if (!node || !node->renderer())
        return;
    for (CheckedPtr layer = node->renderer()->enclosingLayer(); layer && !layer->isRenderViewLayer(); layer = layer->parent()) {
        CheckedPtr box = layer->renderBox();
        if (!box || !layer->scrollableArea() || !(across ? box->scrollsOverflowX() && box->hasScrollableOverflowX() : box->scrollsOverflowY() && box->hasScrollableOverflowY()))
            continue;
        websixAreaMoves(*layer->scrollableArea());
        return;
    }
}

static void find_touch_action(websix_core& core, LocalFrame& frame, const IntPoint& point)
{
    core.touch_scrolls_x = core.touch_scrolls_y = core.touch_zooms = true;
    auto hit = frame.eventHandler().hitTestResultAtPoint(point, { HitTestRequest::Type::ReadOnly, HitTestRequest::Type::AllowChildFrameContent });
    RefPtr node = hit.innerNode();
    if (!node || !node->renderer())
        return;
    auto action = node->renderer()->style().usedTouchAction();
    if (action.isNone())
        core.touch_scrolls_x = core.touch_scrolls_y = core.touch_zooms = false;
    else if (auto parts = action.tryEnumSet()) {
        core.touch_scrolls_x = parts->contains(Style::TouchActionValue::PanX);
        core.touch_scrolls_y = parts->contains(Style::TouchActionValue::PanY);
        core.touch_zooms = parts->contains(Style::TouchActionValue::PinchZoom);
    }
}

// two quick taps on the key of a calculator are two digits. a link keeps the zoom, that is where the letters are small
static bool tap_at_once(LocalFrame& frame, const IntPoint& point)
{
    auto hit = frame.eventHandler().hitTestResultAtPoint(point, { HitTestRequest::Type::ReadOnly, HitTestRequest::Type::DisallowUserAgentShadowContent, HitTestRequest::Type::AllowChildFrameContent });
    RefPtr node = hit.innerNode();
    if (!node)
        return false;
    if (node->renderer() && !node->renderer()->style().usedTouchAction().isAuto())
        return true;
    RefPtr element = dynamicDowncast<Element>(*node);
    if (!element)
        element = node->parentElementInComposedTree();
    for (; element; element = element->parentElementInComposedTree()) {
        if (equalLettersIgnoringASCIICase(element->getAttribute(HTMLNames::roleAttr), "button"_s))
            return true;
        if (element->isLink())
            return false;
        if (RefPtr control = dynamicDowncast<HTMLFormControlElement>(*element)) {
            RefPtr input = dynamicDowncast<HTMLInputElement>(*control);
            return !is<HTMLFieldSetElement>(*control) && !is<HTMLTextAreaElement>(*control) && !(input && input->isTextField());
        }
    }
    return false;
}

enum class TapTarget { Nothing, Something, Closed };

// what a tap at this point of the document would reach. a box that takes clicks for half of the screen or more takes them for its children and is nothing itself
static TapTarget tap_target(LocalFrame& frame, const IntPoint& point)
{
    if (!frame.view()->visibleContentRect().contains(point))
        return TapTarget::Nothing;
    auto hit = frame.eventHandler().hitTestResultAtPoint(point, { HitTestRequest::Type::ReadOnly, HitTestRequest::Type::DisallowUserAgentShadowContent, HitTestRequest::Type::AllowChildFrameContent });
    RefPtr node = hit.innerNode();
    // image map areas have no renderer of their own
    if (node && is<HTMLAreaElement>(*node))
        return TapTarget::Closed;
    if (!node || !node->renderer())
        return TapTarget::Nothing;
    // these look at the place themselves
    if (&node->document() != frame.document() || is<HTMLFrameOwnerElement>(*node) || is<HTMLCanvasElement>(*node) || is<HTMLMediaElement>(*node))
        return TapTarget::Closed;
    float most = static_cast<float>(frame.view()->visibleWidth()) * frame.view()->visibleHeight() / 2;
    auto small = [&](Element& element) {
        auto box = element.renderer() ? element.renderer()->absoluteBoundingBoxRect() : IntRect();
        return static_cast<float>(box.width()) * box.height() < most;
    };
    RefPtr first = dynamicDowncast<Element>(*node);
    if (!first)
        first = node->parentElementInComposedTree();
    // games and maps
    if (first && first->renderer() && first->renderer()->style().usedTouchAction().isNone())
        return TapTarget::Closed;
    for (RefPtr element = first; element && element != frame.document()->bodyOrFrameset() && element != frame.document()->documentElement(); element = element->parentElementInComposedTree()) {
        if (element->isLink() || is<HTMLLabelElement>(*element) || (is<HTMLFormControlElement>(*element) && !is<HTMLFieldSetElement>(*element)))
            return TapTarget::Something;
        // what listens to fingers only gets nothing from the click
        bool clicks = element->willRespondToMouseClickEvents();
        if (clicks || element->willRespondToTouchEvents()) {
            if (small(*element))
                return clicks ? TapTarget::Something : TapTarget::Closed;
            // the dark back of a menu, a tap on it closes the menu
            if (element == first)
                return TapTarget::Closed;
        }
    }
    return first && first->renderer() && first->renderer()->style().cursorType() == CursorType::Pointer ? TapTarget::Closed : TapTarget::Nothing;
}

// a finger is wide and a link is thin: next to one it means the link, as in the Safari of ios 6
static IntPoint near_target(LocalFrame& frame, const IntPoint& point, int reach)
{
    // a heavy page takes long to look at, the tap must not wait for it
    auto until = steady_ms() + 80;
    if (reach < 4 || tap_target(frame, point) != TapTarget::Nothing)
        return point;
    static constexpr int ways[][2] = { { 0, -10 }, { 0, 10 }, { -10, 0 }, { 10, 0 }, { -7, -7 }, { 7, -7 }, { -7, 7 }, { 7, 7 } };
    for (int step = 4; step <= reach; step += 4) {
        for (auto& way : ways) {
            if (steady_ms() >= until)
                return point;
            IntPoint other(point.x() + way[0] * step / 10, point.y() + way[1] * step / 10);
            if (tap_target(frame, other) == TapTarget::Something)
                return other;
        }
    }
    return point;
}

extern "C" void websix_core_tap(websix_core* core, int x, int y) { websix_core_tap_near(core, x, y, 0); }

extern "C" void websix_core_tap_near(websix_core* core, int x, int y, int reach)
{
    if (core)
        core->last_input_ms = steady_ms();
    if (!core)
        return;
    int document_y = websix_core_scroll_y(core) + y;
    WebSixCoreThread::post([core, x, document_y, reach] {
        RefPtr frame = core->page->localMainFrame();
        if (!frame || !frame->view())
            return;
        RefPtr document = frame->document();
        IntPoint point(x, document_y - frame->view()->scrollPosition().y());
        core->rendering = true;
        core->next_loading_pass = { };
        // the finger is known since it came down, a tap from elsewhere such as a test has no beginning yet
        bool startPrevented = core->touch_open ? core->touch_start_prevented : send_touch(*frame, PlatformEvent::Type::TouchStart, PlatformTouchPoint::TouchPressed, point);
        core->touch_open = false;
        if (!frame->view() || frame->document() != document.get())
            return;
        // a player that cancels either touch already handled the tap, a click would toggle it back
        bool endPrevented = send_touch(*frame, PlatformEvent::Type::TouchEnd, PlatformTouchPoint::TouchReleased, point);
        if (startPrevented || endPrevented || frame->document() != document.get() || core->page->localMainFrame() != frame.get())
            return;
        auto target = near_target(*frame, IntPoint(x, document_y), reach);
        click_at(*core, target.x(), target.y());
    });
}

extern "C" void websix_core_long_press_release(websix_core* core, int x, int y)
{
    if (!core)
        return;
    int document_y = websix_core_scroll_y(core) + y;
    WebSixCoreThread::post([core, x, document_y] {
        bool prevented = false;
        if (core->touch_open) {
            core->touch_open = false;
            RefPtr frame = core->page->localMainFrame();
            if (!frame || !frame->view())
                return;
            // a finger that went away from where it was held is no slow tap any more
            auto way = core->touch_last - core->touch_from;
            prevented = std::abs(way.width()) > 10 || std::abs(way.height()) > 10;
            if (send_touch(*frame, PlatformEvent::Type::TouchEnd, PlatformTouchPoint::TouchReleased, core->touch_last) || core->touch_start_prevented)
                prevented = true;
            core->rendering = true;
        }
        if (!core->press_passes_through)
            return;
        core->press_passes_through = false;
        if (!prevented)
            click_at(*core, x, document_y);
    });
}

extern "C" void websix_core_touch(websix_core* core, int phase, int x, int y)
{
    if (core)
        core->last_input_ms = steady_ms();
    if (!core || phase < 0 || phase > 3)
        return;
    int document_y = websix_core_scroll_y(core) + y;
    if (!phase) {
        // the answer of the touch before is not for this one
        pthread_mutex_lock(&core->lock);
        core->shared.tap_at_once = false;
        pthread_mutex_unlock(&core->lock);
    }
    WebSixCoreThread::post([core, phase, x, document_y] {
        RefPtr frame = core->page->localMainFrame();
        if (!frame || !frame->view())
            return;
        IntPoint point(x, document_y - frame->view()->scrollPosition().y());
        static constexpr PlatformEvent::Type types[] = { PlatformEvent::Type::TouchStart, PlatformEvent::Type::TouchMove, PlatformEvent::Type::TouchEnd, PlatformEvent::Type::TouchCancel };
        static constexpr PlatformTouchPoint::State states[] = { PlatformTouchPoint::TouchPressed, PlatformTouchPoint::TouchMoved, PlatformTouchPoint::TouchReleased, PlatformTouchPoint::TouchCancelled };
        if (phase && !core->touch_open)
            return;
        if (phase == 0)
            find_touch_action(*core, *frame, IntPoint(x, document_y));
        bool at_once = !phase && tap_at_once(*frame, IntPoint(x, document_y));
        if (phase < 2)
            core->touch_last = point;
        core->touch_open = phase < 2;
        bool prevented = send_touch(*frame, types[phase], states[phase], point);
        if (phase == 0) {
            core->touch_from = point;
            core->touch_start_prevented = prevented;
            core->touch_held = false;
            core->touch_decided = false;
        }
        // the first way of the finger tells whom the gesture belongs to: the page if it asked for it by touch-action or preventDefault,
        // else it scrolls and the pointer events of the finger end
        auto way = point - core->touch_from;
        bool claimed = prevented || (phase == 0 && !core->touch_scrolls_x && !core->touch_scrolls_y);
        if (phase == 1 && !core->touch_decided && !way.isZero()) {
            core->touch_decided = true;
            if (!(std::abs(way.width()) > std::abs(way.height()) ? core->touch_scrolls_x : core->touch_scrolls_y))
                claimed = true;
            else if (!claimed && !core->touch_start_prevented && !core->touch_held) {
                ready_scroller(*frame, IntPoint(x, document_y), std::abs(way.width()) > std::abs(way.height()));
                core->page->pointerCaptureController().cancelPointer(touchPointer, IntPoint(x, document_y));
            }
        }
        pthread_mutex_lock(&core->lock);
        // a new gesture starts unclaimed, a claim lasts until the finger leaves
        if (phase == 0)
            core->shared.touch_claimed = core->shared.pinch_claimed = false;
        if (claimed && phase < 2)
            core->shared.touch_claimed = true;
        if (at_once || prevented)
            core->shared.tap_at_once = true;
        pthread_mutex_unlock(&core->lock);
        core->next_loading_pass = { };
        core->rendering = true;
    });
}

extern "C" void websix_core_two_touches(websix_core* core, int phase, int x, int y, int second_phase, int second_x, int second_y)
{
    if (!core || phase < -1 || phase > 4 || second_phase < -1 || second_phase > 4)
        return;
    core->last_input_ms = steady_ms();
    int scroll = websix_core_scroll_y(core);
    WebSixCoreThread::post([core, phases = std::array { phase, second_phase }, places = std::array { IntPoint(x, scroll + y), IntPoint(second_x, scroll + second_y) }] {
        RefPtr frame = core->page->localMainFrame();
        if (!frame || !frame->view())
            return;
        static constexpr PlatformEvent::Type types[] = { PlatformEvent::Type::TouchStart, PlatformEvent::Type::TouchMove, PlatformEvent::Type::TouchEnd, PlatformEvent::Type::TouchCancel };
        static constexpr PlatformTouchPoint::State states[] = { PlatformTouchPoint::TouchPressed, PlatformTouchPoint::TouchMoved, PlatformTouchPoint::TouchReleased, PlatformTouchPoint::TouchCancelled, PlatformTouchPoint::TouchStationary };
        bool* open[] = { &core->touch_open, &core->second_open };
        IntPoint* last[] = { &core->touch_last, &core->second_last };
        Vector<PlatformTouchPoint> points;
        int acting = -1;
        bool fresh = !core->touch_open && !core->second_open;
        for (int i = 0; i < 2; ++i) {
            int phase = phases[i];
            // the page lost this finger, to a sheet or with the page it was on
            if (phase < 0 || (phase && !*open[i]))
                continue;
            IntPoint point(places[i].x(), places[i].y() - frame->view()->scrollPosition().y());
            // not every touch action reaches from the first finger to the second
            if (phase == 0) {
                bool zooms = core->touch_zooms;
                find_touch_action(*core, *frame, places[i]);
                core->touch_zooms = core->touch_zooms && (zooms || !*open[1 - i]);
            }
            *open[i] = phase < 2 || phase == 4;
            if (*open[i])
                *last[i] = point;
            points.append(WebSixTouchPoint(states[phase], point, i));
            if (phase < 4)
                acting = phase;
        }
        if (acting < 0)
            return;
        bool both = core->touch_open && core->second_open;
        WebSixTouchEvent event(types[acting], WTF::move(points));
        const auto handled = frame->eventHandler().handleTouchEvent(event);
        bool prevented = handled.has_value() && handled.value();
        if (fresh) {
            core->touch_from = core->touch_last;
            core->touch_start_prevented = prevented;
            core->touch_held = core->touch_decided = false;
        }
        pthread_mutex_lock(&core->lock);
        if (fresh)
            core->shared.touch_claimed = core->shared.pinch_claimed = false;
        if (acting < 2 && both && (prevented || !core->touch_zooms))
            core->shared.pinch_claimed = true;
        if (acting < 2 && prevented)
            core->shared.touch_claimed = true;
        pthread_mutex_unlock(&core->lock);
        core->next_loading_pass = { };
        core->rendering = true;
    });
}

extern "C" int websix_core_pinch_claimed(websix_core* core)
{
    if (!core)
        return 0;
    pthread_mutex_lock(&core->lock);
    int claimed = core->shared.pinch_claimed ? 1 : 0;
    pthread_mutex_unlock(&core->lock);
    return claimed;
}

extern "C" int websix_core_touch_claimed(websix_core* core)
{
    if (!core)
        return 0;
    pthread_mutex_lock(&core->lock);
    int claimed = core->shared.touch_claimed ? 1 : 0;
    pthread_mutex_unlock(&core->lock);
    return claimed;
}

extern "C" int websix_core_tap_at_once(websix_core* core)
{
    if (!core)
        return 0;
    pthread_mutex_lock(&core->lock);
    int at_once = core->shared.tap_at_once ? 1 : 0;
    pthread_mutex_unlock(&core->lock);
    return at_once;
}

// the caret of a field is placed by a timer after focus, so the focused element is what tells whether the keyboard is wanted
static websix_input_kind compute_input_kind(websix_core& core)
{
    RefPtr frame = core.page->focusController().focusedOrMainFrame();
    RefPtr document = frame ? frame->document() : nullptr;
    RefPtr element = document ? document->focusedElement() : nullptr;
    if (!element)
        return WEBSIX_INPUT_NONE;
    if (RefPtr input = dynamicDowncast<HTMLInputElement>(element.get())) {
        if (!input->isTextField() || input->isReadOnly() || input->isDisabledFormControl())
            return WEBSIX_INPUT_NONE;
        if (input->isPasswordField())
            return WEBSIX_INPUT_PASSWORD;
        if (input->isEmailField())
            return WEBSIX_INPUT_EMAIL;
        if (input->isURLField())
            return WEBSIX_INPUT_URL;
        if (input->isNumberField())
            return WEBSIX_INPUT_NUMBER;
        if (input->isSearchField())
            return WEBSIX_INPUT_SEARCH;
        return WEBSIX_INPUT_TEXT;
    }
    if (RefPtr area = dynamicDowncast<HTMLTextAreaElement>(element.get()))
        return area->isReadOnly() || area->isDisabledFormControl() ? WEBSIX_INPUT_NONE : WEBSIX_INPUT_MULTILINE;
    return element->isRootEditableElement() ? WEBSIX_INPUT_MULTILINE : WEBSIX_INPUT_NONE;
}

extern "C" websix_input_kind websix_core_input_kind(websix_core* core)
{
    if (!core)
        return WEBSIX_INPUT_NONE;
    pthread_mutex_lock(&core->lock);
    auto kind = core->shared.input_kind;
    pthread_mutex_unlock(&core->lock);
    return kind;
}

static void send_key(LocalFrame& frame, PlatformEvent::Type type, const String& text, const String& key, const websix_key& info)
{
    OptionSet<PlatformEvent::Modifier> modifiers;
    if (info.shift)
        modifiers.add(PlatformEvent::Modifier::ShiftKey);
    // pages read code and the identifier too: widgets that act on the space or return key test them, not only the text
    PlatformKeyboardEvent event(type, text, text, key, String::fromLatin1(info.code), String::fromLatin1(info.identifier), info.windows_code, false, false, false, modifiers, MonotonicTime::now());
    frame.eventHandler().keyEvent(event);
}

// the keypress default action, which inserts the text or submits the form, is in the editor client
static void type_character(LocalFrame& frame, char32_t character)
{
    bool enter = character == '\n';
    StringBuilder builder;
    builder.append(enter ? U'\r' : character);
    String text = builder.toString();
    String key = enter ? "Enter"_s : text;
    websix_key info;
    websix_key_for_character(character, &info);
    // the key goes down without text and the character follows as its own event, as the platforms of WebKit send them
    send_key(frame, PlatformEvent::Type::RawKeyDown, String(), key, info);
    websix_key typed = info;
    typed.windows_code = 0;
    send_key(frame, PlatformEvent::Type::Char, text, key, typed);
    send_key(frame, PlatformEvent::Type::KeyUp, String(), key, info);
}


extern "C" int websix_core_insert_text(websix_core* core, const char* text)
{
    if (core)
        core->last_input_ms = steady_ms();
    if (!core || !text || websix_core_input_kind(core) == WEBSIX_INPUT_NONE)
        return 0;
    std::string copy(text);
    WebSixCoreThread::post([core, copy] {
        if (compute_input_kind(*core) == WEBSIX_INPUT_NONE)
            return;
        RefPtr frame = core->page->focusController().focusedOrMainFrame();
        auto string = String::fromUTF8(copy.c_str());
        // nobody types this much at once. key by key a long paste takes the old phones half a minute
        if (string.length() > 100) {
            frame->editor().insertText(string, nullptr);
            core->rendering = true;
            return;
        }
        for (auto character : StringView(string).codePoints())
            type_character(*frame, character);
        core->rendering = true;
    });
    return 1;
}

extern "C" int websix_core_delete_backward(websix_core* core)
{
    if (core)
        core->last_input_ms = steady_ms();
    if (!core || websix_core_input_kind(core) == WEBSIX_INPUT_NONE)
        return 0;
    WebSixCoreThread::post([core] {
        if (compute_input_kind(*core) == WEBSIX_INPUT_NONE)
            return;
        RefPtr frame = core->page->focusController().focusedOrMainFrame();
        websix_key info;
        websix_key_for_backspace(&info);
        send_key(*frame, PlatformEvent::Type::RawKeyDown, String(), "Backspace"_s, info);
        send_key(*frame, PlatformEvent::Type::KeyUp, String(), "Backspace"_s, info);
        core->rendering = true;
    });
    return 1;
}

// an input method composes text before it is final: Japanese kana become kanji when the person picks a candidate. the editor keeps
// the composed text in the field as an underlined run, and replaces it with the final text when the composition is confirmed
extern "C" int websix_core_set_composition(websix_core* core, const char* text, int caret_start, int caret_end)
{
    if (!core || !text || websix_core_input_kind(core) == WEBSIX_INPUT_NONE)
        return 0;
    core->last_input_ms = steady_ms();
    std::string copy(text);
    unsigned start = caret_start < 0 ? 0 : static_cast<unsigned>(caret_start);
    unsigned end = caret_end < caret_start ? start : static_cast<unsigned>(caret_end);
    WebSixCoreThread::post([core, copy, start, end] {
        if (compute_input_kind(*core) == WEBSIX_INPUT_NONE)
            return;
        RefPtr frame = core->page->focusController().focusedOrMainFrame();
        String composed = String::fromUTF8(copy.c_str());
        if (composed.isEmpty()) {
            frame->editor().cancelComposition();
        } else {
            Vector<CompositionUnderline> underlines;
            underlines.append(CompositionUnderline(0, composed.length(), CompositionUnderlineColor::TextColor, Color::black, false));
            unsigned length = composed.length();
            Vector<CompositionHighlight> highlights;
            HashMap<String, Vector<CharacterRange>> annotations;
            frame->editor().setComposition(composed, underlines, highlights, annotations, std::min(start, length), std::min(end, length));
        }
        core->rendering = true;
    });
    return 1;
}

extern "C" int websix_core_confirm_composition(websix_core* core, const char* text)
{
    if (!core || websix_core_input_kind(core) == WEBSIX_INPUT_NONE)
        return 0;
    core->last_input_ms = steady_ms();
    bool replace = text != nullptr;
    std::string copy(text ? text : "");
    WebSixCoreThread::post([core, copy, replace] {
        if (compute_input_kind(*core) == WEBSIX_INPUT_NONE)
            return;
        RefPtr frame = core->page->focusController().focusedOrMainFrame();
        if (replace)
            frame->editor().confirmComposition(String::fromUTF8(copy.c_str()));
        else
            frame->editor().confirmComposition();
        core->rendering = true;
    });
    return 1;
}

extern "C" void websix_core_reveal_input(websix_core* core)
{
    if (!core)
        return;
    WebSixCoreThread::post([core] {
        if (RefPtr frame = core->page->focusController().focusedOrMainFrame())
            frame->selection().revealSelection();
    });
}

// a first warning gives back what the page on screen does not need: tiles the last pass did not touch and the
// WebCore caches. tiles, scene and recordings of the page stay so it is not blank while painted again, which
// takes seconds on a heavy page. a second warning close behind means the memory did not come back, then
// everything goes
static void release_memory_on_core(bool everything)
{
    // the last page may just have gone, its garbage has not
    if (!script_vm.load())
        return;
    for (auto* core : live_cores()) {
        if (everything) {
            core->raster->reset();
            core->recorded_scene.reset();
            websixPurgeScene(core->graphics_root.get());
            core->dirty = true;
        } else
            core->raster->trimUnused();
    }
    // pending bytecode is handed to its writer before the collection drops its providers
    WebSixBytecodeCache::flush(0);
    websix_wasm_forget(*script_vm.load());
    // synchronous critical release already performs a full script collection
    releaseMemory(Critical::Yes, Synchronous::Yes);
    SkGraphics::PurgeAllCaches();
}

extern "C" void websix_core_release_memory(websix_core* core)
{
    if (core)
        WebSixCoreThread::call([] { release_memory_on_core(true); });
}

extern "C" void websix_release_memory_async(void)
{
    static std::atomic<bool> pending { false };
    if (pending.exchange(true))
        return;
    // a busy script must not hold UIKit inside its memory warning handler
    static std::atomic<long long> last_release { 0 };
    long long now = steady_ms();
    bool everything = last_release.load() && now - last_release.load() < 15000;
    last_release = now;
    WebSixCoreThread::post([everything] {
        release_memory_on_core(everything);
        pending = false;
        std::fprintf(stderr, everything ? "webkit6: memory pressure, everything released\n" : "webkit6: memory pressure, unused tiles and caches released\n");
    });
}

static unsigned held_mb();
static unsigned footprint_mb();

extern "C" void websix_sweep_memory_async(void)
{
    WebSixCoreThread::post([] {
        long long start = steady_ms();
        unsigned before = held_mb();
        release_memory_on_core(false);
        unsigned left = held_mb();
        std::fprintf(stderr, "webkit6: memory swept, %u to %u MB in %lld ms\n", before, left, steady_ms() - start);
        // much of it stays: what is it
        static long long told;
        auto* vm = script_vm.load();
        if (vm && left > 180 && start - told > 30000) {
            told = start;
            unsigned documents = 0, detached = 0, popups = 0;
            for (auto& document : Document::allDocuments()) {
                ++documents;
                detached += !document->page();
            }
            for (auto* core : live_cores())
                popups += !!core->popup_depth;
            auto files = MemoryCache::singleton().getStatistics();
            JSC::JSLockHolder lock(*vm);
            std::fprintf(stderr, "webkit6: still held by %u tabs (%u popups), %u documents (%u without a page), %u workers, scripts %u of %u MB, %u protected (%u pages), files %u MB (images in use %d MB), %u MB in the app\n",
                static_cast<unsigned>(live_cores().size()), popups, documents, detached, WorkerThread::workerThreadCount(), static_cast<unsigned>(vm->heap.size() >> 20),
                static_cast<unsigned>(vm->heap.capacity() >> 20), static_cast<unsigned>(vm->heap.protectedObjectCount()), static_cast<unsigned>(vm->heap.protectedGlobalObjectCount()),
                MemoryCache::singleton().size() >> 20, files.images.liveSize >> 20, footprint_mb());
        }
    });
}

#if defined(__APPLE__)
static unsigned footprint_mb()
{
#if !defined(__LP64__)
    // ios 6 only counts what is resident
    task_basic_info_data_t basic;
    mach_msg_type_number_t fields = TASK_BASIC_INFO_COUNT;
    return task_info(mach_task_self(), TASK_BASIC_INFO, reinterpret_cast<task_info_t>(&basic), &fields) == KERN_SUCCESS ? static_cast<unsigned>(basic.resident_size >> 20) : 0;
#else
    task_vm_info_data_t info;
    mach_msg_type_number_t count = TASK_VM_INFO_COUNT;
    if (task_info(mach_task_self(), TASK_VM_INFO, reinterpret_cast<task_info_t>(&info), &count) != KERN_SUCCESS)
        return 0;
    return static_cast<unsigned>(info.phys_footprint >> 20);
#endif
}
#else
static unsigned footprint_mb() { return 0; }
#endif

// what the whole phone can still give: free pages, the ones of files, which come back from the disk, and the ones an app gave up
static unsigned available_mb()
{
#if defined(__APPLE__) && !defined(__LP64__)
    vm_statistics_data_t info;
    mach_msg_type_number_t count = HOST_VM_INFO_COUNT;
    static mach_port_t host = mach_host_self();
    if (host_statistics(host, HOST_VM_INFO, reinterpret_cast<host_info_t>(&info), &count) != KERN_SUCCESS)
        return 0;
    return std::max(1u, static_cast<unsigned>((static_cast<uint64_t>(info.free_count) + info.active_count + info.inactive_count) * vm_page_size >> 20));
#else
    return 0;
#endif
}

extern "C" unsigned websix_memory_left_mb(void) { return available_mb(); }

// memory that was given back counts as resident until the kernel has a use for it, so this goes by what the phone has less than it had
static unsigned held_mb()
{
    static std::atomic<unsigned> most { 0 };
    unsigned resident = footprint_mb(), left = available_mb();
    if (!left)
        return resident;
    unsigned best = most;
    while (left > best && !most.compare_exchange_weak(best, left)) { }
    return std::min(resident, std::max(best, left) - left);
}

extern "C" unsigned websix_memory_mb(void) { return held_mb(); }

// ios 6 ends an app at a fixed size, however much the phone has left: 645 mb with 1 gb, about 286 mb with 512 mb. justice.gov grew into it
static bool near_app_limit(unsigned memory, unsigned resident) { return memory < 1700 && resident > (memory < 900 ? 235 : 470); }

extern "C" int websix_memory_at_end(void)
{
    websix_device device;
    websix_device_info(&device);
    return device.memory_mb < 1700 && footprint_mb() > (device.memory_mb < 900 ? 265 : 600);
}

// 0 there is room, 1 the tabs nobody sees should go, 2 the page on screen should give back what it can. short of memory a 4S ends the apps that wait
// for calls and starts them again at once, that takes what was won: a tab that rests goes well before that
extern "C" int websix_memory_tight(void)
{
    static websix_device device;
    if (!device.memory_mb)
        websix_device_info(&device);
    unsigned left = available_mb(), small = device.memory_mb < 900;
    if (device.memory_mb >= 1700)
        return 0;
    if (near_app_limit(device.memory_mb, footprint_mb()))
        return 2;
    if (!left)
        return 0;
    // an app only has 760 mb of addresses, once they are used up the memory that is free does not help
    int room = websix_address_room();
    return !room || left < (small ? 60 : 170) ? 2 : room < 2 || left < (small ? 160 : 260) ? 1 : 0;
}

namespace JSC { void websixForgetScripts(VM&); }

// the page goes on meanwhile, only the end of the collection stops it for a moment. what the page before left in the caches would keep its scripts alive:
// tiktok.com still had 125 mb a minute after it was gone
static void collect_quietly()
{
    WebSixCoreThread::post([] {
        WebSixBytecodeCache::flush(0);
        MemoryCache::singleton().pruneDeadResourcesToSize(0);
        Ref vm = WebCore::commonVM();
        JSC::JSLockHolder lock(vm);
        JSC::websixForgetScripts(vm.get());
        websix_wasm_forget(vm.get());
        vm->heap.collectAsync(JSC::CollectionScope::Full);
    });
}

static void collect_async(unsigned before, bool only_idle = false)
{
    WebSixCoreThread::post([before, only_idle] {
        long long start = steady_ms();
        for (auto* core : live_cores()) {
            if (only_idle && (core->touch_open || core->second_open || start - core->last_input_ms.load() < 3000))
                return;
        }
        Ref vm = WebCore::commonVM();
        JSC::JSLockHolder lock(vm);
        if (!vm->heap.currentThreadIsDoingGCWork())
            vm->heap.collectNow(JSC::Sync, JSC::CollectionScope::Full);
        WTF::releaseFastMallocFreeMemory();
        std::fprintf(stderr, "webkit6: scripts swept in %lld ms, %u to %u MB\n", steady_ms() - start, before, held_mb());
    });
}

// the wrappers of a page only let go of it when they are swept, and what it held is garbage after that: collections that take their time do not get there.
// not while a finger is on the page
static void collect_thoroughly(unsigned before)
{
    collect_async(before, true);
    collect_quietly();
}

extern "C" int websix_watch_memory(void)
{
    // the interface thread is the only caller
    static long long last, measure, trim;
    static unsigned floor;
    static websix_device device;
    if (!device.memory_mb)
        websix_device_info(&device);
    unsigned memory = device.memory_mb, resident = footprint_mb(), now_mb = held_mb();
    long long now = steady_ms();
    if (!resident)
        return 0;
    // of 512 mb the system keeps more than a third for itself and the app is ended before it holds the half
    const unsigned crowded = memory < 900 ? memory * 2 / 5 : memory / 2, grown = memory < 900 ? 50 : 80;
    // what stayed after the last sweep is in use, only growth beyond it is worth another one
    static unsigned resident_floor;
    if (measure && now >= measure) {
        floor = now_mb;
        resident_floor = resident;
        measure = 0;
    }
    // measured while a page was still loading it was the peak, and all that a game left behind later stayed below it
    if (!measure) {
        floor = std::min(floor, now_mb);
        resident_floor = std::min(resident_floor, resident);
    }
    long long replaced = replaced_ms.load();
    // buffers nobody wrote to take addresses and no memory
    bool swept = false, holds = resident > memory / 8 || websix_address_room() < 2;
    // the tiles on screen stay, a warning of the system soon after may take them too. more often than every ten seconds a page that needs all of
    // it would do nothing else
    // when it stays like that there is nothing more to get, a new page or a lot more in use is worth another look
    static long long retry;
    bool close = near_app_limit(memory, resident), growing = close && !measure && resident > resident_floor + 20;
    bool due = now - last > (growing ? 2500 : 10000), tight = due && holds && websix_memory_tight() == 2;
    if (due && !tight)
        retry = 0;
    if (tight && (now >= retry || replaced || growing || now_mb > floor + grown)) {
        retry = now + 60000;
        last = now;
        measure = now + 3000;
        replaced_ms = 0;
        websix_sweep_memory_async();
        return 0;
    }
    if (now_mb > crowded && now_mb > floor + grown && now - last > 5000) {
        last = now;
        measure = now + 3000;
        replaced_ms = 0;
        return 1;
    }
    // the first moments after the change belong to the new page, unless both do not fit. what the page before had running lets go of it
    // a little later too
    static long long early, again;
    // workers and requests of the page before end in their own time, what they held is only free for a collection after that
    if (replaced)
        again = 0;
    if (again && now >= again) {
        again = 0;
        if (holds) {
            collect_thoroughly(now_mb);
            trim = now + 2500;
        }
    }
    if (replaced && now - replaced > 4000) {
        again = now + 6000;
        replaced_ms = 0;
        if (holds) {
            collect_quietly();
            trim = now + 2500;
        }
    }
    // a page that stays gives back what it does not use any more
    static long long given;
    if (!trim && now - given > 15000 && now - last > 5000 && holds && websix_memory_tight())
        trim = now;
    if (trim && now >= trim) {
        trim = 0;
        given = now;
        WebSixCoreThread::post([now_mb] {
            long long start = steady_ms();
            // the next fling makes the tiles far away again
            bool moving = false;
            for (auto* core : live_cores())
                moving = moving || start - core->last_input_ms.load() < 3000;
            if (!moving) {
                for (auto* core : live_cores())
                    core->raster->trimUnused();
            }
            WTF::releaseFastMallocFreeMemory();
            std::fprintf(stderr, "webkit6: free memory given back in %lld ms, %u to %u MB\n", steady_ms() - start, now_mb, held_mb());
        });
    }
    if (replaced && replaced != early && now - replaced > 400 && (now_mb > memory / 3 || websix_memory_tight())) {
        early = replaced;
        swept = true;
    } else if (now_mb > memory / 3 && now_mb > floor + 150 && now - last > 15000) {
        // the page is in use, it goes on during this one
        last = now;
        measure = now + 5000;
        trim = now + 2500;
        collect_quietly();
    }
    if (swept) {
        last = now;
        measure = now + 1500;
        collect_async(now_mb);
    }
    return 0;
}

// the thread stops running pages while the app is in the background, queued work such as a teardown still
// runs. the pages were hidden for a quiet run so the next foreground shows them again
static std::atomic<bool> pages_hidden_for_quiet { false };

extern "C" void websix_set_background_downloads(int enabled)
{
    if (!enabled) {
        WebSixCoreThread::setPaused(true);
        return;
    }
    pages_hidden_for_quiet = true;
    WebSixCoreThread::setQuiet(true);
    WebSixCoreThread::setPaused(false);
    WebSixCoreThread::post([] {
        for (auto* core : live_cores()) {
            if (core->suspended)
                continue;
            core->page->setIsVisible(false);
            core->page->setIsInWindow(false);
        }
    });
}

extern "C" void websix_set_background(int background)
{
    // the thread makes no passes in the background, so on return the last pass is as old as the absence and
    // the interface thread would ask "page does not respond" before the first pass of the resumed thread. the
    // clock starts again from the return
    if (!background && last_pass_ms.load())
        last_pass_ms = steady_ms();
    if (!background) {
        WebSixCoreThread::setQuiet(false);
        if (pages_hidden_for_quiet.exchange(false)) {
            WebSixCoreThread::post([] {
                for (auto* core : live_cores()) {
                    if (core->suspended)
                        continue;
                    core->page->setIsInWindow(true);
                    core->page->setIsVisible(true);
                    core->dirty = true;
                    core->rendering = true;
                }
            });
        }
    }
    WebSixCoreThread::setPaused(background != 0);
}

extern "C" int websix_set_site_data(const char* directory, char* error, size_t capacity)
{
    if (!error || !capacity)
        return 0;
    error[0] = 0;
    if (!directory || !*directory || access(directory, W_OK) != 0) {
        std::snprintf(error, capacity, "directory is not writable");
        return 0;
    }
    std::string base(directory);
    WebSixCookies::setStorePath(base + "/cookies.db");
    WebSixStorage::setFile((base + "/local-storage.txt").c_str());
    WebSixIDB::setDirectory(String::fromUTF8((base + "/IndexedDB").c_str()));
    WebSixSites::setFile(WEBSIX_SITE_NOTIFICATIONS, base + "/notifications.txt");
    WebSixSites::setFile(WEBSIX_SITE_GEOLOCATION, base + "/geolocation.txt");
    WebSixSites::setFile(WEBSIX_SITE_ADBLOCK_PAUSED, base + "/adblock-sites.txt");
    WebSixSites::setFile(WEBSIX_SITE_LARGE_SCRIPTS, base + "/script-sites.txt");
    return 1;
}

namespace WebCore {
void logWebSixNetwork();
}
extern "C" void websix_log_network(void)
{
    WebSixCoreThread::post([] { WebCore::logWebSixNetwork(); });
}

#if defined(__APPLE__)
// pages of the app that are its own (written, or packed away), by the tag the allocator gave them
static void log_memory_kinds()
{
    struct Kind { unsigned long long own { 0 }, reserved { 0 }; unsigned regions { 0 }; };
    static Kind kinds[256];
    for (auto& kind : kinds)
        kind = { };
    vm_address_t address = 0;
    vm_size_t size = 0;
    natural_t depth = 0;
    for (;;) {
        vm_region_submap_info_data_64_t info;
        mach_msg_type_number_t count = VM_REGION_SUBMAP_INFO_COUNT_64;
        if (vm_region_recurse_64(mach_task_self(), &address, &size, &depth, reinterpret_cast<vm_region_recurse_info_t>(&info), &count) != KERN_SUCCESS)
            break;
        if (info.is_submap) {
            ++depth;
            continue;
        }
        auto& kind = kinds[info.user_tag & 255];
        kind.own += static_cast<unsigned long long>(info.pages_dirtied + info.pages_swapped_out) * vm_page_size;
        kind.reserved += size;
        ++kind.regions;
        address += size;
    }
    for (unsigned tag = 0; tag < 256; ++tag) {
        if (kinds[tag].own >> 20)
            std::fprintf(stderr, "KIND %u: %llu MB of %llu MB, %u regions\n", tag, kinds[tag].own >> 20, kinds[tag].reserved >> 20, kinds[tag].regions);
    }
    // an app does not get all addresses there are, an allocation fails when they are gone even with memory to spare
    unsigned long long reserved = 0;
    for (auto& kind : kinds)
        reserved += kind.reserved;
    unsigned largest = 0;
    for (unsigned step = 2048; step; step /= 2) {
        size_t wanted = static_cast<size_t>(largest + step) << 20;
        void* probe = mmap(nullptr, wanted, PROT_NONE, MAP_PRIVATE | MAP_ANON, -1, 0);
        if (probe == MAP_FAILED)
            continue;
        munmap(probe, wanted);
        largest += step;
    }
    std::fprintf(stderr, "ADDRESSES %llu MB in use, largest free %u MB\n", reserved >> 20, largest);
}
#endif

#if defined(__APPLE__)
// what the allocator has out, by size of the pieces, and what its half empty pages keep beside that
extern "C" {
struct mi_heap_s;
struct WebSixHeapArea { void* blocks; size_t reserved, committed, used, block_size, full_block_size; void* internal; };
mi_heap_s* mi_heap_main(void);
bool mi_heap_visit_blocks(mi_heap_s*, bool, bool (*)(const mi_heap_s*, const WebSixHeapArea*, void*, size_t, void*), void*);
}
static void log_heap()
{
    static size_t used[40], committed[40], pieces[40];
    for (auto* list : { used, committed, pieces })
        std::fill(list, list + 40, 0);
    mi_heap_visit_blocks(mi_heap_main(), false, [](const mi_heap_s*, const WebSixHeapArea* area, void*, size_t, void*) {
        unsigned bucket = 0;
        while (bucket < 39 && (size_t(1) << bucket) < area->block_size)
            ++bucket;
        used[bucket] += area->used * area->full_block_size;
        committed[bucket] += area->committed;
        pieces[bucket] += area->used;
        return true;
    }, nullptr);
    for (unsigned bucket = 0; bucket < 40; ++bucket) {
        if (committed[bucket] >> 20)
            std::fprintf(stderr, "HEAP pieces up to %zu: %zu MB used of %zu MB, %zu pieces\n", size_t(1) << bucket, used[bucket] >> 20, committed[bucket] >> 20, pieces[bucket]);
    }
}
#endif

// what keeps what alive, for tools/heap_roots.py. WEBSIX_HEAP_DUMP names the file
static void dump_heap(const char* path)
{
    Ref vm = commonVM();
    JSC::JSLockHolder lock(vm);
    vm->heap.collectNow(JSC::Sync, JSC::CollectionScope::Full);
    JSC::DeferGCForAWhile deferred(vm);
    JSC::HeapSnapshotBuilder builder(vm->ensureHeapProfiler(), JSC::HeapSnapshotBuilder::SnapshotType::GCDebuggingSnapshot);
    builder.buildSnapshot();
    if (auto out = WTF::FilePrintStream::open(path, "w"))
        builder.dumpToStream(*out);
}

extern "C" void websix_log_memory(void)
{
    WebSixCoreThread::post([] {
        auto* vm = script_vm.load();
        if (!vm)
            return;
        // what a closed page leaves, before anything is cleared for it
        for (int round = 0; round < 2; ++round) {
            JSC::JSLockHolder lock(*vm);
            vm->heap.collectNow(JSC::Sync, JSC::CollectionScope::Full);
        }
        for (auto& document : Document::allDocuments()) {
            if (!document->page())
                std::fprintf(stderr, "CLOSED %s\n", protect(document)->url().string().left(110).utf8().data());
        }
        release_memory_on_core(false);
        for (auto& [key, value] : PerformanceLogging::memoryUsageStatistics(ShouldIncludeExpensiveComputations::Yes))
            std::fprintf(stderr, "HOLDS %s %zu\n", key.characters(), value);
        std::fprintf(stderr, "HOLDS cores %u\n", static_cast<unsigned>(live_cores().size()));
        for (auto& document : Document::allDocuments()) {
            Ref protectedDocument = document.get();
            std::fprintf(stderr, "DOCUMENT %s page %d parked %d refs %u nodes %u\n", protectedDocument->url().string().left(110).utf8().data(), !!protectedDocument->page(), protectedDocument->backForwardCacheState() != Document::NotInBackForwardCache, protectedDocument->refCount(), protectedDocument->referencingNodeCount());
        }
        auto cached = MemoryCache::singleton().getStatistics();
        std::fprintf(stderr, "CACHE pictures %lld in %d, scripts %lld in %d, styles %lld, fonts %lld\n", static_cast<long long>(cached.images.size), cached.images.count, static_cast<long long>(cached.scripts.size), cached.scripts.count, static_cast<long long>(cached.cssStyleSheets.size), static_cast<long long>(cached.fonts.size));
        if (auto* path = std::getenv("WEBSIX_HEAP_DUMP"))
            dump_heap(path);
        std::fprintf(stderr, "SKIA %zu\n", SkGraphics::GetResourceCacheTotalBytesUsed() + SkGraphics::GetFontCacheUsed());
#if defined(__APPLE__)
        log_heap();
        log_memory_kinds();
#endif
    });
}

extern "C" void websix_flush_site_data(void)
{
    WebSixCoreThread::call([] { WebSixStorage::flush(); });
}

// not waited for: a page can sit in an alert, and the thread that asks here is the one that answers it
extern "C" void websix_clear_site_data(void)
{
    WebSixCoreThread::post([] {
        WebSixCookies::clear();
        WebSixStorage::clear();
        WebSixIDB::clear();
        WebSixCacheStorage::clear();
        clearWebSixCredentials();
    });
}

extern "C" int websix_cookie_header(const char* url, char* out, size_t capacity)
{
    if (!out || !capacity)
        return -1;
    out[0] = 0;
    if (!url)
        return 0;
    CString header;
    WebSixCoreThread::call([&] { header = WebSixCookies::headerForURL(URL { String::fromUTF8(url) }).utf8(); });
    if (header.length() >= capacity)
        return -1;
    std::memcpy(out, header.data(), header.length() + 1);
    return static_cast<int>(header.length());
}

extern "C" void websix_set_private_session(int enabled)
{
    WebSixPrivateSession::set(enabled != 0);
    WebSixBytecodeCache::setPrivate(enabled != 0);
}

extern "C" int websix_private_session(void)
{
    return WebSixPrivateSession::active() ? 1 : 0;
}

extern "C" void websix_clear_private_session(void)
{
    WebSixCoreThread::post([] {
        WebSixCookies::clearPrivate();
        WebSixStorage::clearPrivate();
        WebSixIDB::clearPrivate();
        WebSixCacheStorage::clearPrivate();
        WebSixScriptLimits::forgetPrivate();
    });
}

extern "C" int websix_set_http_cache(const char* directory, size_t max_bytes, char* error, size_t capacity)
{
    if (!error || !capacity)
        return 0;
    error[0] = 0;
    if (!directory)
        return 0;
    return WebSixHttpCache::open(directory, max_bytes, error, capacity) ? 1 : 0;
}

extern "C" int websix_set_bytecode_cache(const char* directory, size_t max_bytes, char* error, size_t capacity)
{
    if (!error || !capacity)
        return 0;
    error[0] = 0;
    struct stat info;
    if (!directory || !*directory || lstat(directory, &info) || !S_ISDIR(info.st_mode) || info.st_uid != geteuid() || (info.st_mode & 077)) {
        std::snprintf(error, capacity, "directory must be private to the user");
        return 0;
    }
    if (!bytecode_cache_directory().empty()) {
        std::snprintf(error, capacity, "bytecode cache is already set");
        return 0;
    }
    bytecode_cache_directory() = directory;
    bytecode_cache_limit() = max_bytes;
    return 1;
}

extern "C" void websix_clear_bytecode_cache(void)
{
    WebSixCoreThread::post([] {
        // a file that is still being written would come back
        WebSixBytecodeCache::waitForWrites();
        WebSixBytecodeCache::clear();
    });
}

extern "C" void websix_flush_bytecode_cache(void)
{
    WebSixCoreThread::call([] { WebSixBytecodeCache::flush(0); });
    WebSixBytecodeCache::waitForWrites();
}

extern "C" void websix_bytecode_cache_statistics(unsigned long long* loaded, unsigned long long* stale, unsigned long long* stored, unsigned long long* bytes)
{
    auto statistics = WebSixBytecodeCache::statistics();
    if (loaded)
        *loaded = statistics.loaded;
    if (stale)
        *stale = statistics.stale;
    if (stored)
        *stored = statistics.stored;
    if (bytes)
        *bytes = statistics.bytes;
}

extern "C" void websix_clear_http_cache(void) { WebSixHttpCache::clear(); }
extern "C" void websix_flush_http_cache(void) { WebSixHttpCache::flush(); }


// the string getters hand out a copy the interface thread owns, valid until the next call of the same getter
extern "C" const char* websix_core_status(websix_core* core)
{
    if (!core)
        return "";
    pthread_mutex_lock(&core->lock);
    core->ui_status = core->shared.status;
    pthread_mutex_unlock(&core->lock);
    return core->ui_status.c_str();
}

extern "C" const char* websix_core_url(websix_core* core)
{
    if (!core)
        return "";
    pthread_mutex_lock(&core->lock);
    core->ui_url = core->shared.url;
    pthread_mutex_unlock(&core->lock);
    return core->ui_url.c_str();
}

extern "C" const char* websix_core_refused_address(websix_core* core)
{
    if (!core)
        return "";
    pthread_mutex_lock(&core->lock);
    core->ui_refused = core->shared.refused;
    pthread_mutex_unlock(&core->lock);
    return core->ui_refused.c_str();
}

extern "C" int websix_accept_certificate(const char* address)
{
    URL url { String::fromUTF8(address ? address : "") };
    return url.protocolIs("https"_s) && acceptSeenCertificate(url.hostAndPort());
}

extern "C" const char* websix_core_title(websix_core* core)
{
    if (!core)
        return "";
    pthread_mutex_lock(&core->lock);
    core->ui_title = core->shared.title;
    pthread_mutex_unlock(&core->lock);
    return core->ui_title.c_str();
}

#define WEBSIX_SHARED_GETTER(type, name, expression, fallback) \
    extern "C" type name(websix_core* core) \
    { \
        if (!core) \
            return fallback; \
        pthread_mutex_lock(&core->lock); \
        type result = expression; \
        pthread_mutex_unlock(&core->lock); \
        return result; \
    }

WEBSIX_SHARED_GETTER(int, websix_core_can_go_back, core->shared.can_go_back, 0)
WEBSIX_SHARED_GETTER(int, websix_core_can_go_forward, core->shared.can_go_forward, 0)
WEBSIX_SHARED_GETTER(float, websix_core_progress, core->shared.progress, 0)
WEBSIX_SHARED_GETTER(int, websix_core_is_secure, core->shared.secure, 0)
WEBSIX_SHARED_GETTER(websix_load_state, websix_core_state, core->shared.state, WEBSIX_LOAD_FAILED)
WEBSIX_SHARED_GETTER(int, websix_core_download_navigation, core->shared.download_navigation, 0)
WEBSIX_SHARED_GETTER(websix_page_error, websix_core_page_error, core->shared.page_error, WEBSIX_PAGE_ERROR_OTHER)

void core_download_event(websix_core& core, bool started)
{
    if (core.download_events.size() >= 32) {
        websix_log(WEBSIX_LOG_WARN, "download", "too many download events in one pass");
        core.download_events.pop_front();
    }
    core.download_events.push_back(started ? 1 : -1);
}

extern "C" int websix_core_take_download_event(websix_core* core, websix_load_state shown_state)
{
    if (!core)
        return 0;
    pthread_mutex_lock(&core->lock);
    int result = 0;
    if (core->shared.state == shown_state && !core->shared.download_events.empty()) {
        result = core->shared.download_events.front();
        core->shared.download_events.pop_front();
    }
    pthread_mutex_unlock(&core->lock);
    return result;
}

void websix_core_console(websix_core& core, const std::string& line)
{
    static const bool told = std::getenv("WEBSIX_CONSOLE");
    if (told)
        std::fprintf(stderr, "console: %s\n", line.c_str());
    pthread_mutex_lock(&core.lock);
    if (core.shared.console.size() >= 200)
        core.shared.console.pop_front();
    core.shared.console.push_back(line.size() > 400 ? line.substr(0, 400) : line);
    pthread_mutex_unlock(&core.lock);
}

extern "C" int websix_core_take_console(websix_core* core, char* line, size_t capacity)
{
    if (!core || !line || !capacity)
        return 0;
    pthread_mutex_lock(&core->lock);
    bool found = !core->shared.console.empty();
    if (found) {
        std::snprintf(line, capacity, "%s", core->shared.console.front().c_str());
        core->shared.console.pop_front();
    }
    pthread_mutex_unlock(&core->lock);
    return found ? 1 : 0;
}

extern "C" int websix_core_take_visit(websix_core* core, websix_record* visit)
{
    if (!core || !visit)
        return 0;
    pthread_mutex_lock(&core->lock);
    bool found = !core->shared.visits.empty();
    if (found) {
        *visit = core->shared.visits.front();
        core->shared.visits.pop_front();
    }
    pthread_mutex_unlock(&core->lock);
    return found ? 1 : 0;
}

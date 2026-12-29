#include "config.h"
#include "websix_core.h"
#include "WebSixCoreThread.h"
#include <cassert>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>
#include <wtf/RunLoop.h>

int main(int argc, char** argv)
{
    assert(argc == 3);
    websix_initialize_javascript();
    char error[256];
    auto* current = websix_core_create(argv[1], argv[2], error, sizeof(error));
    auto* retired = websix_core_create(argv[1], argv[2], error, sizeof(error));
    assert(current && retired);
    std::mutex lock;
    std::condition_variable changed;
    bool entered = false, resume = false, returned = false;
    WebSixCoreThread::post([&] {
        std::unique_lock guard(lock);
        entered = true;
        changed.notify_all();
        changed.wait(guard, [&] { return resume; });
    });
    {
        std::unique_lock guard(lock);
        changed.wait(guard, [&] { return entered; });
    }
    std::thread interface([&] {
        for (unsigned i = 0; i < 64; ++i)
            websix_release_memory_async();
        websix_core_destroy_async(retired);
        std::lock_guard guard(lock);
        returned = true;
        changed.notify_all();
    });
    bool responsive;
    {
        std::unique_lock guard(lock);
        responsive = changed.wait_for(guard, std::chrono::seconds(1), [&] { return returned; });
        // release the gate even when a synchronous regression would otherwise hang the test
        resume = true;
        changed.notify_all();
    }
    interface.join();
    WebSixCoreThread::call([] { });
    assert(responsive);
    // a later pressure event must run again after the first batch has finished
    websix_release_memory_async();
    WebSixCoreThread::call([] { });
    assert(websix_core_resize(current, 320, 400, 2));
    websix_core_destroy_async(current);
    WebSixCoreThread::call([] { });
    websix_core_destroy_async(nullptr);
    // timers that stop, the ones beside them go, then they start again. iana.org ended with that on a 4S
    WebSixCoreThread::call([] {
        std::vector<std::unique_ptr<RunLoop::Timer>> timers;
        for (unsigned i = 0; i < 64; ++i) {
            timers.push_back(std::unique_ptr<RunLoop::Timer>(new RunLoop::Timer(RunLoop::currentSingleton(), "test"_s, [] { })));
            timers.back()->startOneShot(Seconds(1000 + i * 37 % 64));
        }
        for (unsigned i = 0; i < 64; i += 2)
            timers[i]->stop();
        for (unsigned i = 1; i < 64; i += 2)
            timers[i] = nullptr;
        for (unsigned i = 0; i < 64; i += 2)
            timers[i]->startOneShot(1000_s);
    });
    std::puts("core memory: pressure and retirement return while the core is blocked, queued cleanup and later pressure complete");
}

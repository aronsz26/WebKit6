#ifndef WEBSIX_TLS_SLOT_H
#define WEBSIX_TLS_SLOT_H

#include <pthread.h>
#include <cstdlib>

// ios 5 has pthread keys but no native C++ thread-local storage
class WebSixThreadLocalSlot {
public:
    explicit WebSixThreadLocalSlot(void (*destroy)(void*) = nullptr)
    {
        if (pthread_key_create(&m_key, destroy))
            std::abort();
    }
    WebSixThreadLocalSlot(const WebSixThreadLocalSlot&) = delete;
    WebSixThreadLocalSlot& operator=(const WebSixThreadLocalSlot&) = delete;
    void* get() const { return pthread_getspecific(m_key); }
    void set(void* value)
    {
        if (pthread_setspecific(m_key, value))
            std::abort();
    }
private:
    // process-lifetime keys stay valid during worker-thread teardown
    pthread_key_t m_key;
};

#endif

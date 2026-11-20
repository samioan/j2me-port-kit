// See fiber.h.
#include "fiber.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace j2me::fiber {
namespace {
struct Start { Entry entry; void* arg; };
void CALLBACK trampoline(void* param) {
    Start s = *static_cast<Start*>(param);
    delete static_cast<Start*>(param);
    s.entry(s.arg);
}
} // namespace

void* convertThread() {
    void* f = ConvertThreadToFiber(nullptr);
    return f ? f : GetCurrentFiber();
}
void* create(std::size_t stackBytes, Entry entry, void* arg) {
    return CreateFiber(stackBytes, trampoline, new Start{entry, arg});
}
void* current() { return GetCurrentFiber(); }
void switchTo(void* fiber) { SwitchToFiber(fiber); }
} // namespace j2me::fiber

#else
#include <pthread.h>

#include <condition_variable>
#include <mutex>

namespace j2me::fiber {
namespace {
struct Fiber {
    std::condition_variable cv;
    bool running = false;
    Entry entry = nullptr;
    void* arg = nullptr;
};
std::mutex g_lock;
thread_local Fiber* t_current = nullptr;

void* threadMain(void* param) {
    Fiber* f = static_cast<Fiber*>(param);
    t_current = f;
    {
        std::unique_lock<std::mutex> lk(g_lock);
        f->cv.wait(lk, [f] { return f->running; });
    }
    f->entry(f->arg);
    return nullptr;
}
} // namespace

void* convertThread() {
    if (!t_current) {
        t_current = new Fiber();
        t_current->running = true;
    }
    return t_current;
}

void* create(std::size_t stackBytes, Entry entry, void* arg) {
    Fiber* f = new Fiber();
    f->entry = entry;
    f->arg = arg;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, stackBytes < 65536 ? 65536 : stackBytes);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    pthread_t thread;
    const int rc = pthread_create(&thread, &attr, threadMain, f);
    pthread_attr_destroy(&attr);
    if (rc != 0) {
        delete f;
        return nullptr;
    }
    return f;
}

void* current() { return t_current; }

void switchTo(void* target) {
    Fiber* self = t_current;
    Fiber* to = static_cast<Fiber*>(target);
    if (to == self || to == nullptr) return;
    std::unique_lock<std::mutex> lk(g_lock);
    self->running = false;
    to->running = true;
    to->cv.notify_one();
    self->cv.wait(lk, [self] { return self->running; });
}
} // namespace j2me::fiber
#endif

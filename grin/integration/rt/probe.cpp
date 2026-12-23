// Copyright 2026 Timothy Place
// Opt-in GNU ld instrumentation for the single-threaded system fixture.
#include "probe.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

#include <pthread.h>

namespace {
    enum class kind { allocation, release, lock };
    struct counters {
        unsigned calls;
        unsigned frames;
        unsigned allocation;
        unsigned release;
        unsigned lock;
        bool     active;
    };
    thread_local counters measured{};

    void note(kind operation) noexcept {
        if (!measured.active) {
            return;
        }
        switch (operation) {
        case kind::allocation:
            ++measured.allocation;
            break;
        case kind::release:
            ++measured.release;
            break;
        case kind::lock:
            ++measured.lock;
            break;
        }
    }

    // Deliberately invoke each forbidden class from the first measured interval.
    // Compile without built-ins and LTO. The runner checks exact interceptor counts.
    void control(const char* fault) noexcept {
        if (!fault) {
            return;
        }
        if (!std::strcmp(fault, "heap")) {
            auto* p = std::malloc(64);
            std::free(p);
        }
        else if (!std::strcmp(fault, "object")) {
            auto* p = ::operator new(64);
            ::operator delete(p);
        }
        else if (!std::strcmp(fault, "mutex")) {
            pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
            if (pthread_mutex_lock(&lock) || pthread_mutex_unlock(&lock) || pthread_mutex_destroy(&lock)) {
                std::abort();
            }
        }
        else {
            std::abort();
        }
    }
} // namespace

// The assembler labels let the source use ordinary names while the linker
// resolves __real_X to X and external references to X to __wrap_X.
#define PROBE(Name, Symbol, Category, Result, Params, Args)                                                            \
    extern "C" Result real_##Name Params __asm__("__real_" Symbol);                                                    \
    extern "C" Result watch_##Name Params __asm__("__wrap_" Symbol);                                                   \
    extern "C" Result watch_##Name Params {                                                                            \
        note(kind::Category);                                                                                          \
        return real_##Name Args;                                                                                       \
    }
PROBE(heap, "malloc", allocation, void*, (std::size_t n), (n))
PROBE(zeroed, "calloc", allocation, void*, (std::size_t n, std::size_t s), (n, s))
PROBE(resize, "realloc", allocation, void*, (void* p, std::size_t n), (p, n))
PROBE(aligned, "aligned_alloc", allocation, void*, (std::size_t a, std::size_t n), (a, n))
PROBE(posix, "posix_memalign", allocation, int, (void** p, std::size_t a, std::size_t n), (p, a, n))
PROBE(release, "free", release, void, (void* p), (p))
PROBE(object, "_Znwm", allocation, void*, (std::size_t n), (n))
PROBE(array, "_Znam", allocation, void*, (std::size_t n), (n))
PROBE(destroy, "_ZdlPv", release, void, (void* p), (p))
PROBE(destroy_array, "_ZdaPv", release, void, (void* p), (p))
PROBE(sized, "_ZdlPvm", release, void, (void* p, std::size_t n), (p, n))
PROBE(sized_array, "_ZdaPvm", release, void, (void* p, std::size_t n), (p, n))
PROBE(mutex, "pthread_mutex_lock", lock, int, (pthread_mutex_t * p), (p))
PROBE(attempt, "pthread_mutex_trylock", lock, int, (pthread_mutex_t * p), (p))
PROBE(timed, "pthread_mutex_timedlock", lock, int, (pthread_mutex_t * p, const timespec* t), (p, t))
PROBE(read, "pthread_rwlock_rdlock", lock, int, (pthread_rwlock_t * p), (p))
PROBE(write, "pthread_rwlock_wrlock", lock, int, (pthread_rwlock_t * p), (p))
PROBE(wait, "pthread_cond_wait", lock, int, (pthread_cond_t * c, pthread_mutex_t* p), (c, p))
#undef PROBE

namespace render_probe {
    interval::interval(unsigned frames) noexcept {
        if (measured.active) {
            std::abort();
        }
        const auto* fault = measured.calls ? nullptr : std::getenv("GRIN_RT_FAULT");
        ++measured.calls;
        measured.frames += frames;
        measured.active = true;
        control(fault);
    }
    interval::~interval() noexcept {
        measured.active = false;
    }
    int finish() noexcept {
        std::printf("render calls=%u frames=%u allocations=%u releases=%u locks=%u\n", measured.calls, measured.frames,
                    measured.allocation, measured.release, measured.lock);
        if (measured.active || measured.calls != 1758U || measured.frames != 16896U) {
            return 2;
        }
        return measured.allocation || measured.release || measured.lock ? 1 : 0;
    }
} // namespace render_probe

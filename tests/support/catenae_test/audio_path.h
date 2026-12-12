/// @file audio_path.h
/// @brief Calls made as the audio path makes them, checked by the realtime sanitizer when it is on.
//
// Copyright 2026 Timothy Place
//
// Under clang's realtime sanitizer (-fsanitize=realtime), on_audio_path(f) calls f from a
// function marked nonblocking, so the sanitizer stops the battery at any allocation, lock or
// blocking system call that f reaches, inside the library or below it. Elsewhere it is a call.

#ifndef CATENAE_TESTS_SUPPORT_CATENAE_TEST_AUDIO_PATH_H
#define CATENAE_TESTS_SUPPORT_CATENAE_TEST_AUDIO_PATH_H

#include <utility>

#if defined(__has_feature)
#if __has_feature(realtime_sanitizer)
#define CATENAE_TEST_NONBLOCKING [[clang::nonblocking]]
#endif
#endif
#ifndef CATENAE_TEST_NONBLOCKING
#define CATENAE_TEST_NONBLOCKING
#endif

namespace catenae_test {

    /// f(), as the audio path calls it.
    template <typename F>
    decltype(auto) on_audio_path(F&& f) noexcept CATENAE_TEST_NONBLOCKING {
        return std::forward<F>(f)();
    }

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_CATENAE_TEST_AUDIO_PATH_H

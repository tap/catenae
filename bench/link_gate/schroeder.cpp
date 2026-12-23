/// @file schroeder.cpp
/// @brief Link the float section's callback with a design supplied by the caller.
//
// Copyright 2026 Timothy Place
//
// The designer computes metadata in double outside the audio path. Keep only the
// callback in this image. A separate layout workload exercises it from a real design.

#include "catenae/schroeder_allpass.h"

namespace {

    using section = catenae::schroeder_allpass<float, 2, 32>;

    std::size_t process(const section& filter, section::state& state, catenae::span<float> samples) noexcept {
        section::workspace work{};
        return filter.run(state, work, samples, samples);
    }

} // namespace


int main() {
    // Keep the callback reachable through link-time garbage collection even on bare metal.
    auto* volatile callback = &process;
    return callback == nullptr ? 1 : 0;
}

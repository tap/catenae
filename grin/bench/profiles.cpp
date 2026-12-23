// Copyright 2026 Timothy Place
// Narrow direct oracles and the general implementation share one hosted harness.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <optional>

#include "grin/events.h"
#include "grin/interface.h"
#include "grin/lookup.h"
#include "grin/prepared.h"
namespace {
    using namespace grin;
    constexpr byte packet[] = {47, 103, 97, 105, 110, 0, 0, 0, 44, 102, 0, 0, 63, 128, 0, 0};
    constexpr byte path[]   = "/gain";
    constexpr byte tag[]    = "f";
    volatile word  sample   = 0x3f800000U;
#if PROFILE >= 4
    constexpr std::size_t count = PROFILE == 4 ? 16U : PROFILE == 5 ? 128U : PROFILE == 6 ? 512U : 4096U;
    byte                  names[count][16]{};
    descriptor            catalogue_data[count]{};
    std::size_t           destinations[count]{};
#if SORTED
    std::optional<lookup<count>> directory;
#endif
    void initialize() {
        for (std::size_t i = 0; i < count; ++i) {
            const auto n = std::snprintf(reinterpret_cast<char*>(names[i]), 16, "/p/%zu", i);
            if (n <= 0 || n >= 16) {
                std::abort();
            }
            catalogue_data[i] = {{names[i], static_cast<std::size_t>(n)}, {tag, 1}, operation::parameter};
        }
#if SORTED
        directory.emplace(catalogue_data);
#endif
    }
#endif
#if PROFILE == 5
    using timeline = window<word, 128, 0>;
    timeline plan{};
#endif
    word run() noexcept {
#if PROFILE < 0
        return sample;
#elif PROFILE <= 1
        const auto bits = PROFILE ? sample : 0x3f800000U;
        byte       data[16]{};
#if DIRECT
        std::memcpy(data, packet, 12);
        for (unsigned j = 0; j < 4; ++j) {
            data[12 + j] = static_cast<byte>(bits >> (24U - 8U * j));
        }
#else
        bytes encoded{};
        if (!prepared<path, 'f'>::write({data, 16}, bits, encoded)) {
            std::abort();
        }
#endif
        word sum = 0;
        for (auto c : data) {
            sum = 33U * sum + c;
        }
        return sum;
#elif PROFILE <= 3
        byte data[16]{};
        std::memcpy(data, packet, 16);
        data[11] = static_cast<byte>(sample & 1U);
#if DIRECT
        if (std::memcmp(data, packet, 12)) {
            return 0;
        }
        return (word{data[12]} << 24U) | (word{data[13]} << 16U) | (word{data[14]} << 8U) | data[15];
#else
        message m{};
        if (!decode({data, 16}, m)) {
            return 0;
        }
#if PROFILE == 2
        if (!equal(m.path, {path, 5}) || !equal(m.tags, {tag, 1})) {
            return 0;
        }
#endif
        arguments iter{m};
        argument  arg{};
        return iter.next(arg) ? static_cast<word>(arg.bits) : 0U;
#endif
#else
        const auto  target   = sample % count;
        const auto  selected = catalogue_data[target].path;
        std::size_t used     = 0;
#if DIRECT
        for (std::size_t i = 0; i < count; ++i) {
            const auto p = catalogue_data[i].path;
            if (p.size == selected.size && !std::memcmp(p.data, selected.data, p.size)) {
                destinations[used++] = i;
            }
        }
#else
        matches found{destinations, count, 0};
#if SORTED
        if (directory->find({selected, {tag, 1}, {}}, found) != resolution::ok) {
            std::abort();
        }
#else
        if (resolve(catalogue_data, count, {selected, {tag, 1}, {}}, found) != resolution::ok) {
            std::abort();
        }
#endif
        used = found.used;
#endif
        if (used != 1) {
            std::abort();
        }
        const auto result_word = static_cast<word>(destinations[0]);
#if PROFILE == 5
        plan.pending.used   = 0;
        plan.ordinary       = 0;
        plan.pending.frames = 128;
        for (word i = 0; i < 128; ++i) {
#if DIRECT
            plan.pending.entries[127U - i] = {127U - i, 0, result_word + i};
            ++plan.pending.used;
#else
            if (plan.commit({127U - i, 0}, 0, result_word + i) != timing::ok) {
                std::abort();
            }
#endif
        }
        word sum = 0;
        for (const auto& e : plan.pending.entries) {
            sum = sum * 33U + e.payload;
        }
        return sum;
#else
        return result_word;
#endif
#endif
    }
} // namespace
int main() {
    using clock      = std::chrono::steady_clock;
    const auto start = clock::now();
#if PROFILE >= 4
    initialize();
#endif
    const auto     ready    = clock::now();
    word           checksum = 1;
    constexpr word rounds   = PROFILE >= 4 ? 2048U : 100000U;
    for (word i = 0; i < rounds; ++i) {
        sample   = 0x3f800000U + i * 977U;
        checksum = checksum * 33U + run();
    }
    const auto finish  = clock::now();
    const auto init    = std::chrono::duration_cast<std::chrono::nanoseconds>(ready - start).count();
    const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(finish - ready).count();
    std::printf("%u,%lld,%lld,%u\n", checksum, static_cast<long long>(init), static_cast<long long>(elapsed), rounds);
}

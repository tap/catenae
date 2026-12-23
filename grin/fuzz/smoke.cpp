// Copyright 2026 Timothy Place
#include <cstdio>

#include "harness.h"

namespace {
    using namespace trial;
    template <std::size_t N>
    constexpr bytes span(const byte (&data)[N]) noexcept {
        return {data, N - 1};
    }
    constexpr byte message_seed[] = "/a\0\0,i\0\0\0\0\0\1";
    constexpr byte tagged[]       = "/a\0\0,[fTF]s\0\x7f\xc0\x01\x02hi\0\0";
    constexpr byte blob[]         = "/a\0\0,b\0\0\0\0\0\3abc\0";
    constexpr byte bundle_seed[]  = "#bundle\0\0\0\0\0\0\0\0\1\0\0\0\x0c/a\0\0,i\0\0\0\0\0\1";
    constexpr byte nested[] =
        "#bundle\0\0\0\0\0\0\0\0\1\0\0\0\x20#bundle\0\0\0\0\0\0\0\0\2\0\0\0\x0c/a\0\0,i\0\0\0\0\0\1";
    constexpr byte length[]   = "\0\0\0\x0c/a\0\0,i\0\0\0\0\0\1";
    constexpr byte slip[]     = "\xc0\x01\xdb\xdc\x03\x04\xc0\xdb\xde\xc0";
    constexpr byte wildcard[] = "/*/*", single[] = "/?", exact[] = "/grin/get", set[] = "/[!b]/gain",
                   list[]   = "/{a,b,a}/g?in";
    constexpr bytes seeds[] = {span(message_seed), span(tagged), span(blob), span(bundle_seed),
                               span(nested),       span(length), span(slip), span(wildcard),
                               span(single),       span(exact),  span(set),  span(list)};

    word next(word& state) noexcept {
        state ^= state << 13U;
        state ^= state >> 17U;
        state ^= state << 5U;
        return state;
    }
    void run(bytes input) {
        check(grin_fuzz_input(input.data, input.size) == 0);
    }
    void save(std::size_t i, bytes input) {
        char       name[48]{};
        const auto n = std::snprintf(name, sizeof name, "seed-%zu", i);
        check(n > 0 && static_cast<std::size_t>(n) < sizeof name);
        auto* output = std::fopen(name, "wbx");
        check(output && std::fwrite(input.data, 1, input.size, output) == input.size && !std::fclose(output));
    }
} // namespace
int main(int argc, char** argv) {
    using namespace trial;
    constexpr auto count = sizeof(seeds) / sizeof(seeds[0]);
    if (argc == 2 && !std::strcmp(argv[1], "--seeds")) {
        for (std::size_t i = 0; i < count; ++i) {
            save(i, seeds[i]);
        }
        return 0;
    }
    check(argc == 1);
    byte data[maximum]{};
    run({data, 0});
    run({data, maximum});
    for (const auto& input : seeds) {
        run(input);
        for (std::size_t n = 1; n < input.size; ++n) {
            run({input.data, n});
        }
    }
    word random = 0x4752494e;
    for (word i = 0; i < 40000; ++i) {
        const auto  seed = seeds[next(random) % count];
        std::size_t n    = seed.size;
        std::memcpy(data, seed.data, n);
        if (i % 5U == 0) {
            n = next(random) % (maximum + 1U);
            for (std::size_t j = 0; j < n; ++j) {
                data[j] = static_cast<byte>(next(random));
            }
        }
        else {
            const auto edits = 1U + next(random) % 4U;
            for (word j = 0; j < edits; ++j) {
                data[next(random) % n] ^= static_cast<byte>(1U << (next(random) % 8U));
            }
        }
        run({data, n});
    }
    return 0;
}

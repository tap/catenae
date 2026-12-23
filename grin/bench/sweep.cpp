// Copyright 2026 Timothy Place
// One axis per series. Each row measures a batch, including its result checks.
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "grin/control.h"
#include "grin/events.h"

namespace {
    using namespace grin;
    void require(bool ok) {
        if (!ok) {
            std::abort();
        }
    }
    template <class F>
    void measure(const char* axis, word n, word rounds, const F& run) {
        using clock    = std::chrono::steady_clock;
        word reference = 0;
        for (word repeat = 0; repeat < 6; ++repeat) {
            word       sum   = 1;
            const auto start = clock::now();
            for (word i = 0; i < rounds; ++i) {
                sum = sum * 33U + run(i);
            }
            const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(clock::now() - start).count();
            if (repeat == 0) {
                reference = sum;
            }
            else {
                require(sum == reference);
                std::printf("%s,%u,%u,%u,%lld,%u\n", axis, n, repeat, rounds, static_cast<long long>(elapsed), sum);
            }
        }
    }
    void wire(const char* axis, word n, word characters, word count, word depth, bool invalid) {
        byte text[900]{};
        std::memset(text, 'a', characters);
        constexpr byte path[] = "/a";
        argument       fields[32]{};
        for (word i = 0; i < count; ++i) {
            fields[i] = {'T', 0, {}};
        }
        fields[count] = {'s', 0, {text, characters}};
        byte            input[2][1024]{};
        level           levels[8]{};
        const workspace scratch{levels, 8};
        bytes           packet{};
        require(static_cast<bool>(encode({input[0], 1024}, {path, 2}, fields, count + 1U, packet)));
        for (word i = 0; i < depth; ++i) {
            bytes next{};
            require(static_cast<bool>(bundle({input[(i + 1U) % 2], 1024}, immediate, &packet, 1, scratch, next)));
            packet = next;
        }
        if (invalid) {
            input[depth % 2][packet.size - 1] = 'x';
        }
        measure(axis, n, 10000, [&](word) {
            const auto result = validate(packet, scratch);
            require(static_cast<bool>(result) != invalid);
            return static_cast<word>(result.code) + static_cast<word>(packet.size);
        });
    }
    void packets() {
        for (const auto n : {3U, 31U, 127U, 511U, 895U}) {
            wire("string_bytes", n, n, 0, 0, false);
            wire("bad_final_byte", n, n, 0, 0, true);
        }
        for (const auto n : {1U, 4U, 8U, 16U, 32U}) {
            wire("arguments", n, 3, n - 1U, 0, false);
        }
        for (const auto n : {0U, 1U, 2U, 4U, 8U}) {
            wire("bundle_depth", n, 3, 0, n, false);
        }
    }
    struct table {
        byte        names[4096][16]{};
        byte        tags[32][5]{};
        descriptor  nodes[4096]{};
        std::size_t indices[4096]{};
        parameter   metadata[4096]{};
        void        setup(word size, word hits, word diversity, bool irregular) {
            for (word i = 0; i < size; ++i) {
                const auto family = i < hits ? 'a' : 'b';
                const auto serial = irregular ? (i * 2654435761U) : i;
                const auto len = std::snprintf(reinterpret_cast<char*>(names[i]), 16, "/%c/%08x", family, serial);
                require(len == 11);
                const auto key = i % diversity;
                for (word j = 0; j < 5; ++j) {
                    tags[key][j] = (key & (1U << j)) ? 'i' : 'f';
                }
                nodes[i]    = {{names[i], 11}, {tags[key], 5}, operation::invoke};
                metadata[i] = {nodes[i].path, unit::linear, 0, 1, 0, range_policy::reject, true};
            }
            require(valid_space(nodes, size));
        }
        void literals(const char* axis, word n, word size, word diversity, bool irregular) {
            setup(size, size, diversity, irregular);
            measure(axis, n, 1U + 1048576U / size, [&](word i) {
                const auto  target = (i * 977U) % size;
                const auto& record = nodes[target];
                matches     out{indices, size, 0};
                require(resolve(nodes, size, {record.path, record.signature, {}}, out) == resolution::ok);
                require(out.used == 1 && indices[0] == target);
                return static_cast<word>(indices[0]);
            });
        }
        void fanout(word hits) {
            constexpr byte pattern[] = "/a/*";
            setup(512, hits, 1, false);
            measure("wildcard_hits", hits, 32, [&](word) {
                matches out{indices, 512, 0};
                require(resolve(nodes, 512, {{pattern, 4}, nodes[0].signature, {}}, out) == resolution::ok);
                require(out.used == hits);
                word sum = 0;
                for (word j = 0; j < hits; ++j) {
                    require(indices[j] == j);
                    sum = sum * 33U + static_cast<word>(indices[j]);
                }
                return sum;
            });
        }
        void contracts(word size, bool semantic) {
            setup(size, size, 1, false);
            auto copy = std::array<parameter, 4096>{};
            for (word i = 0; i < size; ++i) {
                copy[i] = metadata[i];
            }
            measure(semantic ? "compare_contract" : "compare_path", size, 1U + 65536U / size, [&](word turn) {
                const auto target     = turn % size;
                copy[target].writable = false;
                word ok               = 0;
                for (word i = 0; i < size; ++i) {
                    const bool same = semantic ? compare(metadata[i], copy[i]) == compatibility::compatible
                                               : equal(metadata[i].path, copy[i].path);
                    ok += same ? 1U : 0U;
                }
                copy[target].writable = true;
                require(ok == size - (semantic ? 1U : 0U));
                return ok;
            });
        }
    };
    void schedules(word n, bool reverse) {
        window<word, 128, 0> owner{};
        owner.pending.frames = 128;
        measure(reverse ? "descending_events" : "ascending_events", n, 1U + 65536U / n, [&](word seed) {
            owner.ordinary     = 0;
            owner.pending.used = 0;
            for (word i = 0; i < n; ++i) {
                const auto offset = reverse ? n - i - 1U : i;
                require(owner.commit({offset, 0}, 0, seed + offset) == timing::ok);
            }
            word sum = 0;
            for (word j = 0; j < n; ++j) {
                const auto& entry = owner.pending.entries[j];
                require(entry.offset == j && entry.payload == seed + j);
                sum = sum * 33U + entry.payload;
            }
            return sum;
        });
    }
} // namespace
int main() {
    std::puts("axis,n,repeat,rounds,elapsed_ns,checksum");
    packets();
    static table routes{};
    for (const auto n : {16U, 128U, 512U, 4096U}) {
        routes.literals("regular_methods", n, n, 1, false);
        routes.literals("irregular_methods", n, n, 1, true);
        routes.contracts(n, false);
        routes.contracts(n, true);
    }
    for (const auto n : {1U, 4U, 16U, 32U}) {
        routes.literals("signature_count", n, 512, n, false);
    }
    for (const auto n : {1U, 16U, 128U, 256U, 512U}) {
        routes.fanout(n);
    }
    for (const auto n : {1U, 8U, 32U, 64U, 128U}) {
        schedules(n, false);
        schedules(n, true);
    }
}

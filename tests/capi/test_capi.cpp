/// @file test_capi.cpp
/// @brief The C ABI's battery (PLAN.md section 7.5): its statuses, its capacities, its counts,
/// the checks at its edge, and that an entry is its chain, bit for bit.
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <limits>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/async.h"
#include "catenae/band_meter.h"
#include "catenae/bands.h"
#include "catenae/biquad.h"
#include "catenae/biquad_design.h"
#include "catenae/chain.h"
#include "catenae/config.h"
#include "catenae/crossover.h"
#include "catenae/expected.h"
#include "catenae/filter_bank.h"
#include "catenae/filter_bank_design.h"
#include "catenae/frame_clock.h"
#include "catenae/midi.h"
#include "catenae/namespace.h"
#include "catenae/narrow.h"
#include "catenae/play.h"
#include "catenae/queue.h"
#include "catenae/ramped_biquad.h"
#include "catenae/redesign.h"
#include "catenae/response.h"
#include "catenae/sample_format.h"
#include "catenae/svf.h"
#include "catenae/svf_design.h"
#include "catenae/tap.h"
#include "catenae_c.h"
#include "channel_strip.h"
#include "cuts.h"
#include "freeze.h"
#include "lfo_sweep.h"
#include "midi_voice.h"
#include "multitap_pattern.h"
#include "ring_modulator.h"
#include "slapback.h"
#include "tape_echo.h"
#include "test_signals.h"
#include "third_octaves.h"
#include "three_bands.h"

namespace {

#define CATENAE_C_TEST_STRINGIFY2(x) #x
#define CATENAE_C_TEST_STRINGIFY(x) CATENAE_C_TEST_STRINGIFY2(x)

    /// Storage of `size` bytes at `align`, or one byte past it.
    class storage {
      public:
        storage(std::size_t size, std::size_t align, bool misaligned = false)
        : m_bytes(size + align + 1) {
            auto at = reinterpret_cast<std::uintptr_t>(m_bytes.data());
            at      = (at + align - 1) / align * align + (misaligned ? 1u : 0u);
            m_at    = m_bytes.data() + (at - reinterpret_cast<std::uintptr_t>(m_bytes.data()));
        }

        void* get() noexcept {
            return m_at;
        }

      private:
        std::vector<unsigned char> m_bytes;
        unsigned char*             m_at = nullptr;
    };

    // @relation(CAT-CAPI-001, scope=function)
    TEST(capi, ItsStatusesPastOkBeginWithTheLibrarys) {
        EXPECT_EQ(CATENAE_C_OK, 0);
        EXPECT_EQ(CATENAE_C_INVALID_ARGUMENT, static_cast<int>(catenae::status::invalid_argument));
        EXPECT_EQ(CATENAE_C_OUT_OF_RANGE, static_cast<int>(catenae::status::out_of_range));
        EXPECT_EQ(CATENAE_C_UNSUPPORTED, static_cast<int>(catenae::status::unsupported));
        EXPECT_EQ(CATENAE_C_WRONG_SIZE, static_cast<int>(catenae::status::size_mismatch));
    }

    // @relation(CAT-CAPI-002, scope=function)
    TEST(capi, EveryEntryFitsItsManifestCapacities) {
        // The capacities are static_asserts where the definitions compile, on every leg that builds
        // them; here each is read back through its layout, and is whole 64-byte lines.
        catenae_c_layout        l{};
        catenae_c_design_layout d{};
#define CATENAE_C_TEST_CHAIN(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap, walign,       \
                             share)                                                                                    \
    catenae_c_##name##_layout(&l);                                                                                     \
    EXPECT_LE(l.configuration_size, std::size_t{ccap}) << #name;                                                       \
    EXPECT_LE(l.configuration_align, std::size_t{calign}) << #name;                                                    \
    EXPECT_LE(l.state_size, std::size_t{scap}) << #name;                                                               \
    EXPECT_LE(l.state_align, std::size_t{salign}) << #name;                                                            \
    EXPECT_LE(l.workspace_size, std::size_t{wcap}) << #name;                                                           \
    EXPECT_LE(l.workspace_align, std::size_t{walign}) << #name;                                                        \
    EXPECT_EQ(l.report_size, 0u) << #name;                                                                             \
    EXPECT_TRUE((ccap) % 64 == 0 && (scap) % 64 == 0 && (wcap) % 64 == 0) << #name;
#define CATENAE_C_TEST_JUNCTION(name, value_type, vpf, ccap, calign, scap, salign, rcap, ralign)                       \
    catenae_c_##name##_layout(&l);                                                                                     \
    EXPECT_LE(l.configuration_size, std::size_t{ccap}) << #name;                                                       \
    EXPECT_LE(l.state_size, std::size_t{scap}) << #name;                                                               \
    EXPECT_LE(l.report_size, std::size_t{rcap}) << #name;                                                              \
    EXPECT_EQ(l.workspace_size, 0u) << #name;
#define CATENAE_C_TEST_DESIGN(name, maker, tcap, talign, wcap, walign, params, args)                                   \
    catenae_c_##name##_##maker##_layout(&d);                                                                           \
    EXPECT_LE(d.table_size, std::size_t{tcap}) << #name;                                                               \
    EXPECT_LE(d.table_align, std::size_t{talign}) << #name;                                                            \
    EXPECT_LE(d.scratch_size, std::size_t{wcap}) << #name;
#define CATENAE_C_TEST_CONTROLLED(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap, walign,  \
                                  share, controls, control_args)                                                       \
    CATENAE_C_TEST_CHAIN(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap, walign, share)
#define CATENAE_C_TEST_KEYED(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap, walign,       \
                             share, key_type, key_vpf, inputs, input_args)                                             \
    CATENAE_C_TEST_CHAIN(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap, walign, share)
#define CATENAE_C_TEST_BACKED(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap, walign,      \
                              share, backings, backing_args)                                                           \
    CATENAE_C_TEST_CHAIN(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap, walign, share)
#define CATENAE_C_TEST_BACKED_CONTROLLED(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap,   \
                                         walign, share, backings, backing_args, controls, control_args)                \
    CATENAE_C_TEST_CHAIN(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap, walign, share)
#define CATENAE_C_TEST_PLAYED(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap, walign,      \
                              share, capacity, controls, control_args)                                                 \
    CATENAE_C_TEST_CHAIN(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap, walign, share)
        CATENAE_C_MANIFEST(CATENAE_C_TEST_CHAIN, CATENAE_C_TEST_JUNCTION, CATENAE_C_SKIP, CATENAE_C_TEST_DESIGN,
                           CATENAE_C_SKIP, CATENAE_C_SKIP, CATENAE_C_TEST_CONTROLLED, CATENAE_C_TEST_KEYED,
                           CATENAE_C_TEST_BACKED, CATENAE_C_TEST_BACKED_CONTROLLED, CATENAE_C_TEST_PLAYED,
                           CATENAE_C_SKIP)
#undef CATENAE_C_TEST_PLAYED
#undef CATENAE_C_TEST_BACKED_CONTROLLED
#undef CATENAE_C_TEST_BACKED
#undef CATENAE_C_TEST_KEYED
#undef CATENAE_C_TEST_CONTROLLED
#undef CATENAE_C_TEST_CHAIN
#undef CATENAE_C_TEST_JUNCTION
#undef CATENAE_C_TEST_DESIGN
    }

    /// The manifest's names for every function it exports, and the five of catenae_c.cpp.
    std::vector<std::string> manifest_names() {
        std::vector<std::string> v = {"catenae_c_build", "catenae_c_entries", "catenae_c_functions",
                                      "catenae_c_manifest", "catenae_c_set_flush_to_zero"};
#define CATENAE_C_NAMES_CHAIN(name, ...)                                                                               \
    for (const char* f : {"_layout", "_configuration_copy", "_init", "_outputs_for", "_process"}) {                    \
        v.push_back(std::string("catenae_c_" #name) + f);                                                              \
    }
#define CATENAE_C_NAMES_JUNCTION(name, ...)                                                                            \
    for (const char* f : {"_layout", "_configuration_copy", "_init", "_push", "_pull", "_report"}) {                   \
        v.push_back(std::string("catenae_c_" #name) + f);                                                              \
    }
#define CATENAE_C_NAMES_BACKED(name, ...)                                                                              \
    for (const char* f : {"_layout", "_configuration_copy", "_init", "_outputs_for", "_process", "_backing_sizes"}) {  \
        v.push_back(std::string("catenae_c_" #name) + f);                                                              \
    }
#define CATENAE_C_NAMES_PLAYED(name, ...)                                                                              \
    for (const char* f : {"_layout", "_configuration_copy", "_init", "_outputs_for", "_process", "_feed", "_push",     \
                          "_dropped", "_late"}) {                                                                      \
        v.push_back(std::string("catenae_c_" #name) + f);                                                              \
    }
#define CATENAE_C_NAMES_MAKER(name, maker, params, args) v.push_back("catenae_c_" #name "_" #maker);
#define CATENAE_C_NAMES_DESIGN(name, maker, ...)                                                                       \
    v.push_back("catenae_c_" #name "_" #maker);                                                                        \
    v.push_back("catenae_c_" #name "_" #maker "_layout");
#define CATENAE_C_NAMES_SETTER(name, parameter, value_type) v.push_back("catenae_c_" #name "_set_" #parameter);
#define CATENAE_C_NAMES_READER(name, reader, value_type, count) v.push_back("catenae_c_" #name "_" #reader);
#define CATENAE_C_NAMES_EVENT(name, event) v.push_back("catenae_c_" #name "_" #event);
        CATENAE_C_MANIFEST(CATENAE_C_NAMES_CHAIN, CATENAE_C_NAMES_JUNCTION, CATENAE_C_NAMES_MAKER,
                           CATENAE_C_NAMES_DESIGN, CATENAE_C_NAMES_SETTER, CATENAE_C_NAMES_READER,
                           CATENAE_C_NAMES_CHAIN, CATENAE_C_NAMES_CHAIN, CATENAE_C_NAMES_BACKED, CATENAE_C_NAMES_BACKED,
                           CATENAE_C_NAMES_PLAYED, CATENAE_C_NAMES_EVENT)
// catenae's own manifest has no event: the macro is named here, so it is not unused without one.
#if defined(CATENAE_C_NAMES_EVENT)
#endif
#undef CATENAE_C_NAMES_EVENT
#undef CATENAE_C_NAMES_PLAYED
#undef CATENAE_C_NAMES_BACKED
#undef CATENAE_C_NAMES_CHAIN
#undef CATENAE_C_NAMES_JUNCTION
#undef CATENAE_C_NAMES_MAKER
#undef CATENAE_C_NAMES_DESIGN
#undef CATENAE_C_NAMES_SETTER
#undef CATENAE_C_NAMES_READER
        std::sort(v.begin(), v.end());
        return v;
    }

    // @relation(CAT-CAPI-003, scope=function)
    TEST(capi, TheCountsAreTheManifests) {
        const std::vector<std::string> names = manifest_names();
        EXPECT_EQ(catenae_c_functions(), names.size());
        EXPECT_TRUE(std::adjacent_find(names.begin(), names.end()) == names.end()) << "a name twice";
        std::istringstream lines(catenae_c_manifest());
        std::string        line;
        std::size_t        entries = 0;
        std::size_t        rows    = 0;
        while (std::getline(lines, line)) {
            ++rows;
            entries += line.rfind("chain ", 0) == 0 || line.rfind("junction ", 0) == 0
                               || line.rfind("controlled ", 0) == 0 || line.rfind("keyed ", 0) == 0
                               || line.rfind("backed ", 0) == 0 || line.rfind("backed_controlled ", 0) == 0
                               || line.rfind("played ", 0) == 0
                           ? 1u
                           : 0u;
        }
        EXPECT_EQ(catenae_c_entries(), entries);
        EXPECT_GT(rows, entries);
    }

    // @relation(CAT-CAPI-003, scope=function)
    TEST(capi, TheExportListIsTheManifests) {
        // capi/exports.txt, the list capi.TheSharedTargetExportsTheManifest holds the library to.
        std::ifstream            file(CATENAE_C_EXPORTS_FILE);
        std::vector<std::string> listed;
        std::string              line;
        while (std::getline(file, line)) {
            if (!line.empty() && line[0] != '#') {
                listed.push_back(line);
            }
        }
        ASSERT_FALSE(listed.empty()) << CATENAE_C_EXPORTS_FILE;
        EXPECT_TRUE(std::is_sorted(listed.begin(), listed.end()));
        EXPECT_EQ(listed, manifest_names());
    }

    // @relation(CAT-CAPI-004, scope=function)
    TEST(capi, TheBuildNamesItsVersionLevelAndBackEnds) {
        const std::string build = catenae_c_build();
        EXPECT_EQ(build.rfind("catenae ", 0), 0u) << build;
        EXPECT_NE(build.find(CATENAE_C_TEST_STRINGIFY(CATENAE_CONFIGURATION)), std::string::npos) << build;
        EXPECT_NE(build.find(CATENAE_FLUSH_TO_ZERO ? " ftz=1" : " ftz=0"), std::string::npos) << build;
    }

    struct strip_memory {
        catenae_c_layout l{};
        storage          configuration;
        storage          state;
        storage          workspace;

        strip_memory()
        : configuration(0, 1)
        , state(0, 1)
        , workspace(0, 1) {
            catenae_c_strip_layout(&l);
            configuration = storage(l.configuration_size, l.configuration_align);
            state         = storage(l.state_size, l.state_align);
            workspace     = storage(l.workspace_size, l.workspace_align);
        }
    };

    // @relation(CAT-CAPI-005, scope=function)
    TEST(capi, StorageThatIsNotTheEntrysIsAStatus) {
        strip_memory m;
        const auto&  l = m.l;
        // Storage the copy is made into, and the state, at least their sizes, aligned; the
        // configuration a call is given exactly its size.
        EXPECT_EQ(catenae_c_strip_configuration_copy(m.configuration.get(), l.configuration_size - 1),
                  CATENAE_C_WRONG_SIZE);
        storage roomy(l.configuration_size + 64, l.configuration_align);
        ASSERT_EQ(catenae_c_strip_configuration_copy(roomy.get(), l.configuration_size + 64), CATENAE_C_OK);
        EXPECT_EQ(catenae_c_strip_init(roomy.get(), l.configuration_size + 64, m.state.get(), l.state_size),
                  CATENAE_C_WRONG_SIZE);
        EXPECT_EQ(catenae_c_strip_configuration_copy(nullptr, l.configuration_size), CATENAE_C_NULL);
        storage odd(l.configuration_size, l.configuration_align, true);
        if (l.configuration_align > 1) {
            EXPECT_EQ(catenae_c_strip_configuration_copy(odd.get(), l.configuration_size), CATENAE_C_MISALIGNED);
        }
        ASSERT_EQ(catenae_c_strip_configuration_copy(m.configuration.get(), l.configuration_size), CATENAE_C_OK);
        EXPECT_EQ(catenae_c_strip_init(m.configuration.get(), l.configuration_size, m.state.get(), l.state_size - 1),
                  CATENAE_C_WRONG_SIZE);
        storage larger(l.state_size + 64, l.state_align);
        EXPECT_EQ(catenae_c_strip_init(m.configuration.get(), l.configuration_size, larger.get(), l.state_size + 64),
                  CATENAE_C_OK);
        storage odd_state(l.state_size, l.state_align, true);
        EXPECT_EQ(catenae_c_strip_init(m.configuration.get(), l.configuration_size, odd_state.get(), l.state_size),
                  CATENAE_C_MISALIGNED);
        EXPECT_EQ(catenae_c_strip_init(m.configuration.get(), l.configuration_size, m.state.get(), l.state_size),
                  CATENAE_C_OK);
    }

    // @relation(CAT-CAPI-005, scope=function)
    TEST(capi, ACallersBuffersThatCannotBeRunAreAStatus) {
        strip_memory m;
        const auto&  l = m.l;
        ASSERT_EQ(catenae_c_strip_configuration_copy(m.configuration.get(), l.configuration_size), CATENAE_C_OK);
        ASSERT_EQ(catenae_c_strip_init(m.configuration.get(), l.configuration_size, m.state.get(), l.state_size),
                  CATENAE_C_OK);
        std::array<float, 2 * 64> in{};
        std::array<float, 2 * 64> out{};
        std::size_t               written = 99;
        const auto                run     = [&](const float* x, std::size_t nx, float* y, std::size_t ny) {
            return catenae_c_strip_process(m.configuration.get(), l.configuration_size, m.state.get(), l.state_size,
                                                              m.workspace.get(), l.workspace_size, x, nx, y, ny, &written);
        };
        EXPECT_EQ(run(in.data(), 3, out.data(), out.size()), CATENAE_C_NOT_WHOLE_FRAMES);
        EXPECT_EQ(run(in.data(), in.size(), out.data(), out.size() - 2), CATENAE_C_OUTPUT_TOO_SMALL);
        EXPECT_EQ(run(nullptr, in.size(), out.data(), out.size()), CATENAE_C_NULL);
        EXPECT_EQ(run(in.data(), in.size(), out.data(), out.size()), CATENAE_C_OK);
        EXPECT_EQ(written, out.size());
        std::size_t frames = 0;
        EXPECT_EQ(catenae_c_strip_outputs_for(m.configuration.get(), l.configuration_size, m.state.get(), l.state_size,
                                              64, &frames),
                  CATENAE_C_OK);
        EXPECT_EQ(frames, 64u);
    }

    /// The example's filter whose cutoff is a control, its storage the layout's.
    struct lfo_sweep_memory {
        catenae_c_layout         l{};
        std::unique_ptr<storage> configuration;
        std::unique_ptr<storage> state;
        std::unique_ptr<storage> workspace;

        lfo_sweep_memory() {
            catenae_c_lfo_sweep_layout(&l);
            configuration = std::make_unique<storage>(l.configuration_size, l.configuration_align);
            state         = std::make_unique<storage>(l.state_size, l.state_align);
            workspace     = std::make_unique<storage>(l.workspace_size, l.workspace_align);
        }

        catenae_c_status process(const float* in, std::size_t in_values, float* out, std::size_t out_values,
                                 std::size_t* written, const float* cutoff, std::size_t cutoff_values) {
            return catenae_c_lfo_sweep_process(configuration->get(), l.configuration_size, state->get(), l.state_size,
                                               workspace->get(), l.workspace_size, in, in_values, out, out_values,
                                               written, cutoff, cutoff_values);
        }
    };

    /// A chain whose stage takes a key, the example's ring modulator behind its low-pass or alone,
    /// its storage the layout's.
    struct keyed_memory {
        using layout_fn  = void (*)(catenae_c_layout*);
        using process_fn = catenae_c_status (*)(const void*, std::size_t, void*, std::size_t, void*, std::size_t,
                                                const float*, std::size_t, float*, std::size_t, std::size_t*,
                                                const float*, std::size_t);

        catenae_c_layout         l{};
        process_fn               run;
        std::unique_ptr<storage> configuration;
        std::unique_ptr<storage> state;
        std::unique_ptr<storage> workspace;

        keyed_memory(layout_fn layout, process_fn entry)
        : run(entry) {
            layout(&l);
            configuration = std::make_unique<storage>(l.configuration_size, l.configuration_align);
            state         = std::make_unique<storage>(l.state_size, l.state_align);
            workspace     = std::make_unique<storage>(l.workspace_size, l.workspace_align);
        }

        catenae_c_status process(const float* in, std::size_t in_values, float* out, std::size_t out_values,
                                 std::size_t* written, const float* key, std::size_t key_values) {
            return run(configuration->get(), l.configuration_size, state->get(), l.state_size, workspace->get(),
                       l.workspace_size, in, in_values, out, out_values, written, key, key_values);
        }
    };

    /// The thread flushing subnormals as the build states, and as it was again when the scope ends.
    struct flushing_as_built {
        int was = catenae_c_set_flush_to_zero(CATENAE_FLUSH_TO_ZERO ? 1 : 0);

        flushing_as_built()                                    = default;
        flushing_as_built(const flushing_as_built&)            = delete;
        flushing_as_built& operator=(const flushing_as_built&) = delete;

        ~flushing_as_built() {
            static_cast<void>(catenae_c_set_flush_to_zero(was));
        }
    };

    // A control whose count is not the call's frames is CATENAE_C_CONTROL_LENGTH, and a null
    // control with values CATENAE_C_NULL, before the chain is called: the C++ boundary's check of a
    // control's length is never reached from C.
    //
    // @relation(CAT-CAPI-001, CAT-CAPI-005, scope=function)
    TEST(capi, AControlThatIsNotTheCallsFramesIsAStatus) {
        // The filter checks the thread flushes subnormals as the build states, at the audit level.
        const flushing_as_built flushing;
        EXPECT_EQ(CATENAE_C_CONTROL_LENGTH, 10);
        lfo_sweep_memory m;
        const auto&      l = m.l;
        ASSERT_EQ(catenae_c_lfo_sweep_configuration_copy(m.configuration->get(), l.configuration_size), CATENAE_C_OK);
        ASSERT_EQ(catenae_c_lfo_sweep_init(m.configuration->get(), l.configuration_size, m.state->get(), l.state_size),
                  CATENAE_C_OK);
        std::array<float, 2 * 64> in{};
        std::array<float, 2 * 64> out{};
        std::array<float, 65>     cutoff{};
        cutoff.fill(0.1f);
        std::size_t written = 99;
        EXPECT_EQ(m.process(in.data(), in.size(), out.data(), out.size(), &written, cutoff.data(), 63),
                  CATENAE_C_CONTROL_LENGTH);
        EXPECT_EQ(m.process(in.data(), in.size(), out.data(), out.size(), &written, cutoff.data(), 65),
                  CATENAE_C_CONTROL_LENGTH);
        EXPECT_EQ(m.process(in.data(), in.size(), out.data(), out.size(), &written, nullptr, 64), CATENAE_C_NULL);
        EXPECT_EQ(written, 99u);
        EXPECT_EQ(m.process(in.data(), 0, out.data(), out.size(), &written, nullptr, 0), CATENAE_C_OK);
        EXPECT_EQ(written, 0u);
        EXPECT_EQ(m.process(in.data(), in.size(), out.data(), out.size(), &written, cutoff.data(), 64), CATENAE_C_OK);
        EXPECT_EQ(written, out.size());
    }

    // A controlled entry is the example's chain given the same control, bit for bit.
    //
    // @relation(CAT-CAPI-006, scope=function)
    TEST(capi, AControlledEntryIsItsChainBitForBit) {
        // The filter checks the thread flushes subnormals as the build states, at the audit level.
        const flushing_as_built flushing;
        lfo_sweep_memory        m;
        const auto&             l = m.l;
        ASSERT_EQ(catenae_c_lfo_sweep_configuration_copy(m.configuration->get(), l.configuration_size), CATENAE_C_OK);
        ASSERT_EQ(catenae_c_lfo_sweep_init(m.configuration->get(), l.configuration_size, m.state->get(), l.state_size),
                  CATENAE_C_OK);
        const auto lfo     = example::lfo;
        const auto filter  = catenae::chain(example::lfo_filter);
        auto       lfo_mem = std::make_unique<catenae::memory_of<decltype(lfo)>>();
        auto       mem     = std::make_unique<catenae::memory_of<decltype(filter)>>();
        lfo.reset(lfo_mem->state);
        filter.reset(mem->state);
        std::uint32_t seed = 9;
        for (int call = 0; call < 32; ++call) {
            std::vector<float> in(2 * 64);
            for (float& v : in) {
                seed = seed * 1664525u + 1013904223u;
                v    = static_cast<float>(seed >> 8) / 33554432.0f - 0.25f;
            }
            std::array<float, 64> clock{};
            std::array<float, 64> cutoff{};
            lfo.process(*lfo_mem, clock, cutoff);
            std::vector<float> want(in.size());
            std::vector<float> got(in.size());
            ASSERT_EQ(filter.process(*mem, in, want,
                                     catenae::control<example::lfo_filter_t, catenae::unit::frequency>(cutoff)),
                      64u);
            std::size_t written = 0;
            ASSERT_EQ(m.process(in.data(), in.size(), got.data(), got.size(), &written, cutoff.data(), cutoff.size()),
                      CATENAE_C_OK);
            ASSERT_EQ(written, got.size());
            ASSERT_EQ(std::memcmp(got.data(), want.data(), got.size() * sizeof(float)), 0) << call;
        }
    }

    // A key whose count is not the call's frames times its values a frame is CATENAE_C_KEY_LENGTH,
    // and a null key with values CATENAE_C_NULL, before the chain is called: the C++ boundary's
    // check of a key's length is never reached from C.
    //
    // @relation(CAT-CAPI-001, CAT-CAPI-005, scope=function)
    TEST(capi, AKeyThatIsNotTheCallsFramesIsAStatus) {
        const flushing_as_built flushing;
        EXPECT_EQ(CATENAE_C_KEY_LENGTH, 11);
        EXPECT_EQ(catenae_c_modulated_key_values_per_frame, 1);
        keyed_memory m(catenae_c_modulated_layout, catenae_c_modulated_process);
        const auto&  l = m.l;
        ASSERT_EQ(catenae_c_modulated_configuration_copy(m.configuration->get(), l.configuration_size), CATENAE_C_OK);
        ASSERT_EQ(catenae_c_modulated_init(m.configuration->get(), l.configuration_size, m.state->get(), l.state_size),
                  CATENAE_C_OK);
        std::array<float, 2 * 64> in{};
        std::array<float, 2 * 64> out{};
        std::array<float, 128>    key{};
        std::size_t               written = 99;
        EXPECT_EQ(m.process(in.data(), in.size(), out.data(), out.size(), &written, key.data(), 63),
                  CATENAE_C_KEY_LENGTH);
        EXPECT_EQ(m.process(in.data(), in.size(), out.data(), out.size(), &written, key.data(), 128),
                  CATENAE_C_KEY_LENGTH); // the input's values, not the key's
        EXPECT_EQ(m.process(in.data(), in.size(), out.data(), out.size(), &written, nullptr, 64), CATENAE_C_NULL);
        EXPECT_EQ(written, 99u);
        EXPECT_EQ(m.process(in.data(), 0, out.data(), out.size(), &written, nullptr, 0), CATENAE_C_OK);
        EXPECT_EQ(written, 0u);
        EXPECT_EQ(m.process(in.data(), in.size(), out.data(), out.size(), &written, key.data(), 64), CATENAE_C_OK);
        EXPECT_EQ(written, out.size());
    }

    // A keyed entry is the example's chain given the same key, bit for bit, behind the low-pass and
    // alone.
    //
    // @relation(CAT-CAPI-006, scope=function)
    TEST(capi, AKeyedEntryIsItsChainBitForBit) {
        const flushing_as_built flushing;
        keyed_memory            modulated(catenae_c_modulated_layout, catenae_c_modulated_process);
        keyed_memory            alone(catenae_c_modulator_alone_layout, catenae_c_modulator_alone_process);
        ASSERT_EQ(
            catenae_c_modulated_configuration_copy(modulated.configuration->get(), modulated.l.configuration_size),
            CATENAE_C_OK);
        ASSERT_EQ(catenae_c_modulated_init(modulated.configuration->get(), modulated.l.configuration_size,
                                           modulated.state->get(), modulated.l.state_size),
                  CATENAE_C_OK);
        ASSERT_EQ(catenae_c_modulator_alone_configuration_copy(alone.configuration->get(), alone.l.configuration_size),
                  CATENAE_C_OK);
        ASSERT_EQ(catenae_c_modulator_alone_init(alone.configuration->get(), alone.l.configuration_size,
                                                 alone.state->get(), alone.l.state_size),
                  CATENAE_C_OK);
        const auto with_low_pass = example::modulated;
        const auto bare          = catenae::chain(example::ring_t{});
        auto       with_memory   = std::make_unique<catenae::memory_of<decltype(with_low_pass)>>();
        auto       bare_memory   = std::make_unique<catenae::memory_of<decltype(bare)>>();
        with_low_pass.reset(with_memory->state);
        bare.reset(bare_memory->state);
        std::uint32_t seed = 21;
        for (int call = 0; call < 32; ++call) {
            std::vector<float> in(2 * 64);
            std::vector<float> key(64);
            for (float& v : in) {
                seed = seed * 1664525u + 1013904223u;
                v    = static_cast<float>(seed >> 8) / 33554432.0f - 0.25f;
            }
            for (float& v : key) {
                seed = seed * 1664525u + 1013904223u;
                v    = static_cast<float>(seed >> 8) / 16777216.0f - 0.5f;
            }
            std::vector<float> want(in.size());
            std::vector<float> want_bare(in.size());
            ASSERT_EQ(with_low_pass.process(*with_memory, in, want, catenae::key<example::ring_t>(key)), 64u);
            ASSERT_EQ(bare.process(*bare_memory, in, want_bare, catenae::key<example::ring_t>(key)), 64u);
            for (keyed_memory* m : {&modulated, &alone}) {
                std::vector<float> got(in.size());
                std::size_t        written = 0;
                ASSERT_EQ(m->process(in.data(), in.size(), got.data(), got.size(), &written, key.data(), key.size()),
                          CATENAE_C_OK);
                ASSERT_EQ(written, got.size());
                const std::vector<float>& expect = m == &modulated ? want : want_bare;
                ASSERT_EQ(std::memcmp(got.data(), expect.data(), got.size() * sizeof(float)), 0) << call;
            }
        }
    }

    /// The storage of the slapback's entry, and its line.
    struct slapback_memory {
        catenae_c_layout         l{};
        std::unique_ptr<storage> configuration;
        std::unique_ptr<storage> state;
        std::unique_ptr<storage> workspace;
        std::vector<float>       line;

        slapback_memory() {
            catenae_c_slapback_layout(&l);
            configuration = std::make_unique<storage>(l.configuration_size, l.configuration_align);
            state         = std::make_unique<storage>(l.state_size, l.state_align);
            workspace     = std::make_unique<storage>(l.workspace_size, l.workspace_align);
        }

        catenae_c_status init(float* values, std::size_t count) {
            return catenae_c_slapback_init(configuration->get(), l.configuration_size, state->get(), l.state_size,
                                           values, count);
        }

        catenae_c_status process(const float* in, std::size_t in_values, float* out, std::size_t out_values,
                                 std::size_t* written) {
            return catenae_c_slapback_process(configuration->get(), l.configuration_size, state->get(), l.state_size,
                                              workspace->get(), l.workspace_size, in, in_values, out, out_values,
                                              written);
        }
    };

    // A backing shorter than its configuration's size is CATENAE_C_BACKING_LENGTH, and a null one
    // with values CATENAE_C_NULL, before the chain is reset: the C++ boundary's check of a backing's
    // length is never reached from C. Its sizes are the configuration's, as many as its backings.
    //
    // @relation(CAT-CAPI-001, CAT-CAPI-005, CAT-CAPI-009, scope=function)
    TEST(capi, ABackingThatIsShortIsAStatus) {
        EXPECT_EQ(CATENAE_C_BACKING_LENGTH, 12);
        slapback_memory m;
        const auto&     l = m.l;
        ASSERT_EQ(catenae_c_slapback_configuration_copy(m.configuration->get(), l.configuration_size), CATENAE_C_OK);
        std::size_t sizes[2] = {0, 0};
        EXPECT_EQ(catenae_c_slapback_backing_sizes(m.configuration->get(), l.configuration_size, sizes, 2),
                  CATENAE_C_WRONG_SIZE);
        EXPECT_EQ(catenae_c_slapback_backing_sizes(m.configuration->get(), l.configuration_size, nullptr, 1),
                  CATENAE_C_NULL);
        ASSERT_EQ(catenae_c_slapback_backing_sizes(m.configuration->get(), l.configuration_size, sizes, 1),
                  CATENAE_C_OK);
        EXPECT_EQ(sizes[0], 2u * (96000u + 3u)); // two seconds of stereo at 48 kHz, and the read's reach
        std::vector<float> line(sizes[0]);
        EXPECT_EQ(m.init(line.data(), sizes[0] - 1), CATENAE_C_BACKING_LENGTH);
        EXPECT_EQ(m.init(nullptr, 0), CATENAE_C_BACKING_LENGTH);
        EXPECT_EQ(m.init(nullptr, sizes[0]), CATENAE_C_NULL);
        ASSERT_EQ(m.init(line.data(), sizes[0]), CATENAE_C_OK);
        std::array<float, 2 * 64> in{};
        std::array<float, 2 * 64> out{};
        std::size_t               written = 0;
        EXPECT_EQ(m.process(in.data(), in.size(), out.data(), out.size(), &written), CATENAE_C_OK);
        EXPECT_EQ(written, out.size());
        // A longer configuration asks a longer line: made at 96 kHz, the shipped line is short.
        ASSERT_EQ(catenae_c_slapback_make(m.configuration->get(), l.configuration_size, 96000.0, 90.0, 0.5),
                  CATENAE_C_OK);
        ASSERT_EQ(catenae_c_slapback_backing_sizes(m.configuration->get(), l.configuration_size, sizes, 1),
                  CATENAE_C_OK);
        EXPECT_EQ(sizes[0], 2u * (192000u + 3u));
        EXPECT_EQ(m.init(line.data(), line.size()), CATENAE_C_BACKING_LENGTH);
        EXPECT_EQ(catenae_c_slapback_make(m.configuration->get(), l.configuration_size, 48000.0, 2001.0, 0.5),
                  CATENAE_C_OUT_OF_RANGE); // past its two seconds
    }

    // A backed entry is the example's chain over a line of its own, bit for bit, through a change
    // of time and of the echo's level between calls; and one made from the example's numbers is the
    // example's.
    //
    // @relation(CAT-CAPI-006, CAT-CAPI-009, scope=function)
    TEST(capi, ABackedEntryIsItsChainBitForBit) {
        const flushing_as_built flushing;
        slapback_memory         shipped;
        slapback_memory         made;
        const auto&             l = shipped.l;
        ASSERT_EQ(catenae_c_slapback_configuration_copy(shipped.configuration->get(), l.configuration_size),
                  CATENAE_C_OK);
        ASSERT_EQ(catenae_c_slapback_make(made.configuration->get(), l.configuration_size, 48000.0, 90.0, 0.5),
                  CATENAE_C_OK);
        for (slapback_memory* m : {&shipped, &made}) {
            std::size_t size = 0;
            ASSERT_EQ(catenae_c_slapback_backing_sizes(m->configuration->get(), l.configuration_size, &size, 1),
                      CATENAE_C_OK);
            m->line.assign(size, 99.0f);
            ASSERT_EQ(m->init(m->line.data(), m->line.size()), CATENAE_C_OK);
        }
        auto               path = *example::slapback(48000.0, 90.0, 0.5f);
        auto               mem  = std::make_unique<catenae::memory_of<decltype(path)>>();
        std::vector<float> line(path.backing_sizes()[0]);
        path.reset(*mem, catenae::backing<example::slap_line_t>(line));
        std::uint32_t seed = 31;
        for (int call = 0; call < 160; ++call) {
            if (call == 40) { // 125 ms, 6000 frames, and the echo at a quarter
                path.stage<1>().arm<1>().set_design(*example::slap_design(48000.0, 125.0));
                auto sum      = path.stage<2>().design();
                sum.matrix[2] = 0.25f;
                sum.matrix[7] = 0.25f;
                path.stage<2>().set_design(sum);
                for (slapback_memory* m : {&shipped, &made}) {
                    ASSERT_EQ(catenae_c_slapback_set_time_frames(m->configuration->get(), l.configuration_size, 6000.0),
                              CATENAE_C_OK);
                    ASSERT_EQ(catenae_c_slapback_set_wet(m->configuration->get(), l.configuration_size, 0.25f),
                              CATENAE_C_OK);
                }
            }
            std::vector<float> in(2 * 64);
            for (float& v : in) {
                seed = seed * 1664525u + 1013904223u;
                v    = static_cast<float>(seed >> 8) / 33554432.0f - 0.25f;
            }
            std::vector<float> want(in.size());
            ASSERT_EQ(path.process(*mem, in, want), 64u);
            for (slapback_memory* m : {&shipped, &made}) {
                std::vector<float> got(in.size());
                std::size_t        written = 0;
                ASSERT_EQ(m->process(in.data(), in.size(), got.data(), got.size(), &written), CATENAE_C_OK);
                ASSERT_EQ(written, got.size());
                ASSERT_EQ(std::memcmp(got.data(), want.data(), got.size() * sizeof(float)), 0) << call;
            }
        }
    }

    // A delay line alone, made from frames, is its stage; a time it cannot read leaves its time as
    // it was, and one past its longest is its longest.
    //
    // @relation(CAT-CAPI-007, CAT-CAPI-009, scope=function)
    TEST(capi, ADelayLineMadeFromFramesIsItsStage) {
        catenae_c_layout l{};
        catenae_c_line_hermite_layout(&l);
        storage configuration(l.configuration_size, l.configuration_align);
        storage state(l.state_size, l.state_align);
        storage workspace(l.workspace_size, l.workspace_align);
        EXPECT_EQ(catenae_c_line_hermite_make(configuration.get(), l.configuration_size, 0.5, 64.0, 0.0),
                  CATENAE_C_OUT_OF_RANGE); // below Hermite's least, a frame
        EXPECT_EQ(catenae_c_line_hermite_make(configuration.get(), l.configuration_size, -1.0, 64.0, 0.0),
                  CATENAE_C_INVALID_ARGUMENT);
        EXPECT_EQ(catenae_c_line_truncated_make(configuration.get(), l.configuration_size, 10.5, 64.0, 0.0),
                  CATENAE_C_INVALID_ARGUMENT); // a fraction for a truncated read
        ASSERT_EQ(catenae_c_line_hermite_make(configuration.get(), l.configuration_size, 20.25, 64.0, 0.0),
                  CATENAE_C_OK);
        ASSERT_EQ(catenae_c_line_hermite_set_time_frames(configuration.get(), l.configuration_size, 0.25),
                  CATENAE_C_OK); // refused: the time stays 20.25
        std::size_t size = 0;
        ASSERT_EQ(catenae_c_line_hermite_backing_sizes(configuration.get(), l.configuration_size, &size, 1),
                  CATENAE_C_OK);
        EXPECT_EQ(size, 64u + 3u);
        std::vector<float> backing(size, 99.0f);
        ASSERT_EQ(catenae_c_line_hermite_init(configuration.get(), l.configuration_size, state.get(), l.state_size,
                                              backing.data(), backing.size()),
                  CATENAE_C_OK);
        using line_t             = catenae::delay_line<float, 1>;
        const auto         stage = *line_t::from_spec(catenae::delay_line_spec<float>{20, 0.25f, 64, 0});
        auto               c     = catenae::chain(stage);
        auto               mem   = std::make_unique<catenae::memory_of<decltype(c)>>();
        std::vector<float> line(c.backing_sizes()[0]);
        c.reset(*mem, catenae::backing<line_t>(line));
        std::uint32_t seed = 41;
        for (int call = 0; call < 8; ++call) {
            if (call == 4) {
                ASSERT_EQ(catenae_c_line_hermite_set_time_frames(configuration.get(), l.configuration_size, 1000.0),
                          CATENAE_C_OK); // its longest, 64
            }
            std::vector<float> in(64);
            for (float& v : in) {
                seed = seed * 1664525u + 1013904223u;
                v    = static_cast<float>(seed >> 8) / 33554432.0f - 0.25f;
            }
            std::vector<float> want(in.size());
            if (call == 4) {
                const auto at_longest = *line_t::from_spec(catenae::delay_line_spec<float>{64, 0.0f, 64, 0});
                c.stage<0>().set_design(at_longest.design());
            }
            ASSERT_EQ(c.process(*mem, in, want), 64u);
            std::vector<float> got(in.size());
            std::size_t        written = 0;
            ASSERT_EQ(catenae_c_line_hermite_process(configuration.get(), l.configuration_size, state.get(),
                                                     l.state_size, workspace.get(), l.workspace_size, in.data(),
                                                     in.size(), got.data(), got.size(), &written),
                      CATENAE_C_OK);
            ASSERT_EQ(std::memcmp(got.data(), want.data(), got.size() * sizeof(float)), 0) << call;
        }
    }

    /// The storage of an entry: its layout, configuration, state and workspace, and its line.
    struct entry_memory {
        catenae_c_layout         l{};
        std::unique_ptr<storage> configuration;
        std::unique_ptr<storage> state;
        std::unique_ptr<storage> workspace;
        std::vector<float>       line;

        explicit entry_memory(void (*layout)(catenae_c_layout*)) {
            layout(&l);
            configuration = std::make_unique<storage>(l.configuration_size, l.configuration_align);
            state         = std::make_unique<storage>(l.state_size, l.state_align);
            workspace     = std::make_unique<storage>(l.workspace_size, l.workspace_align);
        }
    };

    /// `n` values of noise on [-0.25, 0.25).
    std::vector<float> noise(std::size_t n, std::uint32_t& seed) {
        std::vector<float> v(n);
        for (float& x : v) {
            seed = seed * 1664525u + 1013904223u;
            x    = static_cast<float>(seed >> 8) / 33554432.0f - 0.25f;
        }
        return v;
    }

    // An entry that holds a backing and whose stage takes a control checks both: a short line is
    // CATENAE_C_BACKING_LENGTH at its init and a control whose count is not the call's frames
    // CATENAE_C_CONTROL_LENGTH at its call. Run with its LFO's entry making its time, the chorus is
    // the example's chain, bit for bit.
    //
    // @relation(CAT-CAPI-005, CAT-CAPI-010, scope=function)
    TEST(capi, ABackedControlledEntryIsItsChainBitForBit) {
        const flushing_as_built flushing;
        entry_memory            chorus(catenae_c_chorus_layout);
        entry_memory            lfo(catenae_c_chorus_lfo_layout);
        ASSERT_EQ(catenae_c_chorus_configuration_copy(chorus.configuration->get(), chorus.l.configuration_size),
                  CATENAE_C_OK);
        ASSERT_EQ(catenae_c_chorus_lfo_configuration_copy(lfo.configuration->get(), lfo.l.configuration_size),
                  CATENAE_C_OK);
        std::size_t size = 0;
        ASSERT_EQ(catenae_c_chorus_backing_sizes(chorus.configuration->get(), chorus.l.configuration_size, &size, 1),
                  CATENAE_C_OK);
        EXPECT_EQ(size, 2u * (1152u + 2u)); // its longest and Hermite's two frames of reach, stereo
        chorus.line.assign(size, 99.0f);
        EXPECT_EQ(catenae_c_chorus_init(chorus.configuration->get(), chorus.l.configuration_size, chorus.state->get(),
                                        chorus.l.state_size, chorus.line.data(), size - 1),
                  CATENAE_C_BACKING_LENGTH);
        ASSERT_EQ(catenae_c_chorus_init(chorus.configuration->get(), chorus.l.configuration_size, chorus.state->get(),
                                        chorus.l.state_size, chorus.line.data(), size),
                  CATENAE_C_OK);
        ASSERT_EQ(catenae_c_chorus_lfo_init(lfo.configuration->get(), lfo.l.configuration_size, lfo.state->get(),
                                            lfo.l.state_size),
                  CATENAE_C_OK);

        const auto         path    = catenae::chain(*example::chorus());
        auto               mem     = std::make_unique<catenae::memory_of<decltype(path)>>();
        auto               lfo_mem = std::make_unique<catenae::memory_of<decltype(example::chorus_lfo)>>();
        std::vector<float> line(path.backing_sizes()[0]);
        path.reset(*mem, catenae::backing<example::chorus_t>(line));
        example::chorus_lfo.reset(*lfo_mem);
        std::uint32_t seed = 53;
        for (int call = 0; call < 64; ++call) {
            const std::vector<float> clock(64);
            std::vector<float>       time(64);
            std::vector<float>       want_time(64);
            std::size_t              written = 0;
            ASSERT_EQ(catenae_c_chorus_lfo_process(lfo.configuration->get(), lfo.l.configuration_size, lfo.state->get(),
                                                   lfo.l.state_size, lfo.workspace->get(), lfo.l.workspace_size,
                                                   clock.data(), clock.size(), time.data(), time.size(), &written),
                      CATENAE_C_OK);
            ASSERT_EQ(example::chorus_lfo.process(*lfo_mem, clock, want_time), 64u);
            ASSERT_EQ(std::memcmp(time.data(), want_time.data(), time.size() * sizeof(float)), 0) << call;

            const std::vector<float> in = noise(2 * 64, seed);
            std::vector<float>       want(in.size());
            std::vector<float>       got(in.size());
            ASSERT_EQ(
                path.process(*mem, in, want, catenae::control<example::chorus_t, catenae::unit::frames>(want_time)),
                64u);
            if (call == 0) {
                EXPECT_EQ(catenae_c_chorus_process(chorus.configuration->get(), chorus.l.configuration_size,
                                                   chorus.state->get(), chorus.l.state_size, chorus.workspace->get(),
                                                   chorus.l.workspace_size, in.data(), in.size(), got.data(),
                                                   got.size(), &written, time.data(), time.size() - 1),
                          CATENAE_C_CONTROL_LENGTH);
            }
            ASSERT_EQ(catenae_c_chorus_process(chorus.configuration->get(), chorus.l.configuration_size,
                                               chorus.state->get(), chorus.l.state_size, chorus.workspace->get(),
                                               chorus.l.workspace_size, in.data(), in.size(), got.data(), got.size(),
                                               &written, time.data(), time.size()),
                      CATENAE_C_OK);
            ASSERT_EQ(written, got.size());
            ASSERT_EQ(std::memcmp(got.data(), want.data(), got.size() * sizeof(float)), 0) << call;
        }
    }

    // The echo is the example's chain over a line of its own, bit for bit, through a turn of its
    // knob between calls, and one made from the example's numbers is the example's; a time past its
    // two seconds is refused, and so is a knob turned past them, which leaves the time as it was.
    //
    // @relation(CAT-CAPI-006, CAT-CAPI-009, scope=function)
    TEST(capi, TheTapeEchoIsItsChainBitForBit) {
        const flushing_as_built flushing;
        entry_memory            shipped(catenae_c_tape_echo_layout);
        entry_memory            made(catenae_c_tape_echo_layout);
        const auto&             l = shipped.l;
        ASSERT_EQ(catenae_c_tape_echo_configuration_copy(shipped.configuration->get(), l.configuration_size),
                  CATENAE_C_OK);
        EXPECT_EQ(catenae_c_tape_echo_make(made.configuration->get(), l.configuration_size, 2001.0, 0.5, 0.5),
                  CATENAE_C_OUT_OF_RANGE);
        EXPECT_EQ(catenae_c_tape_echo_make(made.configuration->get(), l.configuration_size, 375.0, 1.0, 0.5),
                  CATENAE_C_INVALID_ARGUMENT); // a feedback of 1
        ASSERT_EQ(catenae_c_tape_echo_make(made.configuration->get(), l.configuration_size, 375.0, 0.5, 0.5),
                  CATENAE_C_OK);
        for (entry_memory* m : {&shipped, &made}) {
            std::size_t size = 0;
            ASSERT_EQ(catenae_c_tape_echo_backing_sizes(m->configuration->get(), l.configuration_size, &size, 1),
                      CATENAE_C_OK);
            EXPECT_EQ(size, 2u * (96000u + 2u));
            m->line.assign(size, 99.0f);
            ASSERT_EQ(catenae_c_tape_echo_init(m->configuration->get(), l.configuration_size, m->state->get(),
                                               l.state_size, m->line.data(), m->line.size()),
                      CATENAE_C_OK);
        }
        auto               path = *example::tape_echo(375.0, 0.5f, 0.5f);
        auto               mem  = std::make_unique<catenae::memory_of<decltype(path)>>();
        std::vector<float> line(path.backing_sizes()[0]);
        path.reset(*mem, catenae::backing<example::tape_echo_t>(line));
        std::uint32_t seed = 59;
        for (int call = 0; call < 400; ++call) {
            if (call == 100) { // the knob to 125 ms, glided to over half a second
                catenae::apply_design<example::tape_echo_t>(path, *example::tape_design(125.0, 0.5f, 0.5f));
                for (entry_memory* m : {&shipped, &made}) {
                    ASSERT_EQ(catenae_c_tape_echo_set_time_ms(m->configuration->get(), l.configuration_size, 125.0),
                              CATENAE_C_OK);
                    ASSERT_EQ(catenae_c_tape_echo_set_time_ms(m->configuration->get(), l.configuration_size, 2500.0),
                              CATENAE_C_OK); // refused: the time stays 125 ms
                }
            }
            const std::vector<float> in = noise(2 * 64, seed);
            std::vector<float>       want(in.size());
            ASSERT_EQ(path.process(*mem, in, want), 64u);
            for (entry_memory* m : {&shipped, &made}) {
                std::vector<float> got(in.size());
                std::size_t        written = 0;
                ASSERT_EQ(catenae_c_tape_echo_process(m->configuration->get(), l.configuration_size, m->state->get(),
                                                      l.state_size, m->workspace->get(), l.workspace_size, in.data(),
                                                      in.size(), got.data(), got.size(), &written),
                          CATENAE_C_OK);
                ASSERT_EQ(written, got.size());
                ASSERT_EQ(std::memcmp(got.data(), want.data(), got.size() * sizeof(float)), 0) << call;
            }
        }
    }

    // The freeze is the example's stage over a line of its own, bit for bit, passed through,
    // frozen at a speed, its loop shortened and played backward, and passed through again; one made
    // from the example's numbers is the example's, and a loop of no frames is refused.
    //
    // @relation(CAT-CAPI-006, CAT-CAPI-009, scope=function)
    TEST(capi, TheFreezeIsItsChainBitForBit) {
        entry_memory shipped(catenae_c_freeze_layout);
        entry_memory made(catenae_c_freeze_layout);
        const auto&  l = shipped.l;
        ASSERT_EQ(catenae_c_freeze_configuration_copy(shipped.configuration->get(), l.configuration_size),
                  CATENAE_C_OK);
        EXPECT_EQ(catenae_c_freeze_make(made.configuration->get(), l.configuration_size, 48000.0, 0.0, 1.0),
                  CATENAE_C_INVALID_ARGUMENT);
        ASSERT_EQ(catenae_c_freeze_make(made.configuration->get(), l.configuration_size, 48000.0, 12000.0, 1.0),
                  CATENAE_C_OK);
        for (entry_memory* m : {&shipped, &made}) {
            std::size_t size = 0;
            ASSERT_EQ(catenae_c_freeze_backing_sizes(m->configuration->get(), l.configuration_size, &size, 1),
                      CATENAE_C_OK);
            EXPECT_EQ(size, 2u * (48000u + 4u));
            m->line.assign(size, 99.0f);
            ASSERT_EQ(catenae_c_freeze_init(m->configuration->get(), l.configuration_size, m->state->get(),
                                            l.state_size, m->line.data(), m->line.size()),
                      CATENAE_C_OK);
        }
        auto               path = catenae::chain(example::freeze_t{example::freeze_design{}});
        auto               mem  = std::make_unique<catenae::memory_of<decltype(path)>>();
        std::vector<float> line(path.backing_sizes()[0]);
        path.reset(*mem, catenae::backing<example::freeze_t>(line));
        std::uint32_t seed = 61;
        for (int call = 0; call < 600; ++call) {
            example::freeze_design design = path.stage<example::freeze_t>().design();
            bool                   moved  = true;
            if (call == 200) { // frozen at 0.75
                design.frozen = true;
                design.speed  = 0.75f;
            }
            else if (call == 300) { // a loop of 1,000 frames, backward
                design.loop_frames = 1000;
                design.speed       = -1.0f;
            }
            else if (call == 400) { // passed through again
                design.frozen = false;
            }
            else {
                moved = false;
            }
            if (moved) {
                catenae::apply_design<example::freeze_t>(path, design);
                for (entry_memory* m : {&shipped, &made}) {
                    void* const c = m->configuration->get();
                    ASSERT_EQ(catenae_c_freeze_set_frozen(c, l.configuration_size, design.frozen ? 1u : 0u),
                              CATENAE_C_OK);
                    ASSERT_EQ(catenae_c_freeze_set_loop_frames(c, l.configuration_size, design.loop_frames),
                              CATENAE_C_OK);
                    ASSERT_EQ(catenae_c_freeze_set_speed(c, l.configuration_size, static_cast<double>(design.speed)),
                              CATENAE_C_OK);
                }
            }
            const std::vector<float> in = noise(2 * 64, seed);
            std::vector<float>       want(in.size());
            ASSERT_EQ(path.process(*mem, in, want), 64u);
            for (entry_memory* m : {&shipped, &made}) {
                std::vector<float> got(in.size());
                std::size_t        written = 0;
                ASSERT_EQ(catenae_c_freeze_process(m->configuration->get(), l.configuration_size, m->state->get(),
                                                   l.state_size, m->workspace->get(), l.workspace_size, in.data(),
                                                   in.size(), got.data(), got.size(), &written),
                          CATENAE_C_OK);
                ASSERT_EQ(written, got.size());
                ASSERT_EQ(std::memcmp(got.data(), want.data(), got.size() * sizeof(float)), 0) << call;
            }
        }
    }

    // The pattern is the example's chain over a line of its own, bit for bit, through a new tempo
    // between calls, its taps gliding; one made from the example's numbers is the example's, a tempo
    // below 60 is refused, and so is a new one below it, which leaves the tempo as it was.
    //
    // @relation(CAT-CAPI-006, CAT-CAPI-009, scope=function)
    TEST(capi, ThePatternIsItsChainBitForBit) {
        entry_memory shipped(catenae_c_pattern_layout);
        entry_memory made(catenae_c_pattern_layout);
        const auto&  l = shipped.l;
        ASSERT_EQ(catenae_c_pattern_configuration_copy(shipped.configuration->get(), l.configuration_size),
                  CATENAE_C_OK);
        EXPECT_EQ(catenae_c_pattern_make(made.configuration->get(), l.configuration_size, 48000.0, 59.0),
                  CATENAE_C_INVALID_ARGUMENT);
        ASSERT_EQ(catenae_c_pattern_make(made.configuration->get(), l.configuration_size, 48000.0, 120.0),
                  CATENAE_C_OK);
        for (entry_memory* m : {&shipped, &made}) {
            std::size_t size = 0;
            ASSERT_EQ(catenae_c_pattern_backing_sizes(m->configuration->get(), l.configuration_size, &size, 1),
                      CATENAE_C_OK);
            EXPECT_EQ(size, 96000u + 63u + 3u);
            m->line.assign(size, 99.0f);
            ASSERT_EQ(catenae_c_pattern_init(m->configuration->get(), l.configuration_size, m->state->get(),
                                             l.state_size, m->line.data(), m->line.size()),
                      CATENAE_C_OK);
        }
        auto               path = *example::multitap_pattern(48000.0, 120.0);
        auto               mem  = std::make_unique<catenae::memory_of<decltype(path)>>();
        std::vector<float> line(path.backing_sizes()[0]);
        path.reset(*mem, catenae::backing<example::pattern_taps_t>(line));
        std::uint32_t seed = 67;
        for (int call = 0; call < 1500; ++call) {
            if (call == 1000) { // to 97 beats a minute, each tap gliding there
                catenae::apply_design<example::pattern_taps_t>(path, *example::pattern_design(48000.0, 97.0));
                for (entry_memory* m : {&shipped, &made}) {
                    ASSERT_EQ(catenae_c_pattern_set_bpm(m->configuration->get(), l.configuration_size, 97.0),
                              CATENAE_C_OK);
                    ASSERT_EQ(catenae_c_pattern_set_bpm(m->configuration->get(), l.configuration_size, 30.0),
                              CATENAE_C_OK); // refused: the tempo stays 97
                }
            }
            const std::vector<float> in = noise(64, seed);
            std::vector<float>       want(2 * 64);
            ASSERT_EQ(path.process(*mem, in, want), 64u);
            for (entry_memory* m : {&shipped, &made}) {
                std::vector<float> got(want.size());
                std::size_t        written = 0;
                ASSERT_EQ(catenae_c_pattern_process(m->configuration->get(), l.configuration_size, m->state->get(),
                                                    l.state_size, m->workspace->get(), l.workspace_size, in.data(),
                                                    in.size(), got.data(), got.size(), &written),
                          CATENAE_C_OK);
                ASSERT_EQ(written, got.size());
                ASSERT_EQ(std::memcmp(got.data(), want.data(), got.size() * sizeof(float)), 0) << call;
            }
        }
    }

    // The bus in three bands is the example's, bit for bit, where a host moves its crossovers, its
    // levels and its dry share between calls and the state runs on; a pair of crossovers that do not
    // ascend, one above the designer's range, and a number in any place that is not finite, or that is
    // finite in double and not in float, are refused and change nothing.
    //
    // @relation(CAT-CAPI-006, scope=function)
    TEST(capi, TheThreeBandsAreTheirChainBitForBit) {
        const flushing_as_built flushing;
        entry_memory            bus(catenae_c_three_bands_layout);
        const auto&             l = bus.l;
        // The crossovers, the levels and the dry share.
        using numbers   = std::array<double, 6>;
        const auto make = [&bus, &l](const numbers& n) {
            return catenae_c_three_bands_make(bus.configuration->get(), l.configuration_size, n[0], n[1], n[2], n[3],
                                              n[4], n[5], 64u);
        };
        ASSERT_EQ(catenae_c_three_bands_configuration_copy(bus.configuration->get(), l.configuration_size),
                  CATENAE_C_OK);
        ASSERT_EQ(
            catenae_c_three_bands_init(bus.configuration->get(), l.configuration_size, bus.state->get(), l.state_size),
            CATENAE_C_OK);
        auto chain = example::three_bands;
        auto mem   = std::make_unique<catenae::memory_of<decltype(chain)>>();
        chain.reset(mem->state);
        std::uint32_t seed = 71;
        for (int call = 0; call < 100; ++call) {
            if (call == 20) {
                ASSERT_TRUE(example::set_crossovers(chain, 200.0f, 3000.0f, 64));
                example::set_level(example::band<example::low>(chain), 0.5f);
                example::set_level(example::band<example::mid>(chain), 0.75f);
                example::set_level(example::band<example::high>(chain), 1.25f);
                example::set_dry(example::band<example::low>(chain), 0.25f);
                example::set_dry(example::band<example::mid>(chain), 0.25f);
                example::set_dry(example::band<example::high>(chain), 0.25f);
                // The corners as the example divides them, in float.
                ASSERT_EQ(make({{static_cast<double>(200.0f / 48000.0f), static_cast<double>(3000.0f / 48000.0f), 0.5,
                                 0.75, 1.25, 0.25}}),
                          CATENAE_C_OK);
            }
            if (call == 60) {
                EXPECT_EQ(make({{0.1, 0.05, 1.0, 1.0, 1.0, 0.0}}), CATENAE_C_INVALID_ARGUMENT);
                EXPECT_EQ(make({{0.1, 0.495, 1.0, 1.0, 1.0, 0.0}}), CATENAE_C_OUT_OF_RANGE);
                constexpr double infinity = std::numeric_limits<double>::infinity();
                for (const double v : {std::numeric_limits<double>::quiet_NaN(), infinity, -infinity, 1e39, -1e39}) {
                    for (std::size_t place = 0; place < 6; ++place) {
                        numbers n = {{0.1, 0.2, 1.0, 1.0, 1.0, 0.0}};
                        n[place]  = v;
                        EXPECT_NE(make(n), CATENAE_C_OK) << v << " in place " << place;
                        if (place >= 2) {
                            EXPECT_EQ(make(n), CATENAE_C_INVALID_ARGUMENT) << v << " in place " << place;
                        }
                    }
                }
            }
            const std::vector<float> in = noise(2 * 64, seed);
            std::vector<float>       want(in.size());
            std::vector<float>       got(in.size());
            std::size_t              written = 0;
            ASSERT_EQ(chain.process(*mem, in, want), 64u);
            ASSERT_EQ(catenae_c_three_bands_process(bus.configuration->get(), l.configuration_size, bus.state->get(),
                                                    l.state_size, bus.workspace->get(), l.workspace_size, in.data(),
                                                    in.size(), got.data(), got.size(), &written),
                      CATENAE_C_OK);
            ASSERT_EQ(written, got.size());
            ASSERT_EQ(std::memcmp(got.data(), want.data(), got.size() * sizeof(float)), 0) << call;
        }
    }

    // The bus of a q31 programme is the example's, bit for bit, where a host moves its crossovers and its
    // levels between calls and the state runs on; and what its designer refuses, a level that is not
    // finite and one that Q4.27 does not hold change nothing.
    //
    // @relation(CAT-CAPI-006, scope=function)
    TEST(capi, TheThreeBandsOfAQ31ProgrammeAreTheirChainBitForBit) {
        const flushing_as_built flushing;
        entry_memory            bus(catenae_c_three_bands_q31_layout);
        const auto&             l = bus.l;
        // The crossovers and the levels.
        using numbers   = std::array<double, 5>;
        const auto make = [&bus, &l](const numbers& n) {
            return catenae_c_three_bands_q31_make(bus.configuration->get(), l.configuration_size, n[0], n[1], n[2],
                                                  n[3], n[4], 64u);
        };
        ASSERT_EQ(catenae_c_three_bands_q31_configuration_copy(bus.configuration->get(), l.configuration_size),
                  CATENAE_C_OK);
        ASSERT_EQ(catenae_c_three_bands_q31_init(bus.configuration->get(), l.configuration_size, bus.state->get(),
                                                 l.state_size),
                  CATENAE_C_OK);
        auto chain = example::three_bands_q31;
        auto mem   = std::make_unique<catenae::memory_of<decltype(chain)>>();
        chain.reset(mem->state);
        std::uint32_t seed = 71;
        for (int call = 0; call < 100; ++call) {
            if (call == 20) {
                ASSERT_TRUE(example::set_crossovers(chain, 200.0f, 3000.0f, 64));
                example::set_level<example::low>(chain, 67108864);   // 0.5, 2^27 being 1
                example::set_level<example::mid>(chain, 100663296);  // 0.75
                example::set_level<example::high>(chain, 167772160); // 1.25
                // The corners as the example divides them, in float.
                ASSERT_EQ(make({{static_cast<double>(200.0f / 48000.0f), static_cast<double>(3000.0f / 48000.0f), 0.5,
                                 0.75, 1.25}}),
                          CATENAE_C_OK);
            }
            if (call == 60) {
                EXPECT_EQ(make({{0.1, 0.05, 1.0, 1.0, 1.0}}), CATENAE_C_INVALID_ARGUMENT);
                EXPECT_EQ(make({{0.1, 0.495, 1.0, 1.0, 1.0}}), CATENAE_C_OUT_OF_RANGE);
                constexpr double infinity = std::numeric_limits<double>::infinity();
                for (std::size_t place = 2; place < 5; ++place) {
                    numbers n = {{0.1, 0.2, 1.0, 1.0, 1.0}};
                    for (const double v : {std::numeric_limits<double>::quiet_NaN(), infinity, -infinity}) {
                        n[place] = v;
                        EXPECT_EQ(make(n), CATENAE_C_INVALID_ARGUMENT) << v << " in place " << place;
                    }
                    for (const double v : {16.0, -16.0, 1e39}) {
                        n[place] = v;
                        EXPECT_EQ(make(n), CATENAE_C_OUT_OF_RANGE) << v << " in place " << place;
                    }
                }
            }
            const std::vector<float>  samples = noise(2 * 64, seed);
            std::vector<std::int32_t> in(samples.size());
            std::transform(samples.begin(), samples.end(), in.begin(), [](float v) {
                return catenae::round_sat<std::int32_t>(static_cast<double>(v) * 2147483648.0); // q31's
            });
            std::vector<std::int32_t> want(in.size());
            std::vector<std::int32_t> got(in.size());
            std::size_t               written = 0;
            ASSERT_EQ(chain.process(*mem, in, want), 64u);
            ASSERT_EQ(catenae_c_three_bands_q31_process(bus.configuration->get(), l.configuration_size,
                                                        bus.state->get(), l.state_size, bus.workspace->get(),
                                                        l.workspace_size, in.data(), in.size(), got.data(), got.size(),
                                                        &written),
                      CATENAE_C_OK);
            ASSERT_EQ(written, got.size());
            ASSERT_EQ(got, want) << call;
        }
    }

    /// The functions of a row that is a crossover alone, its input and output of type V.
    template <typename V>
    struct split_row {
        void (*layout)(catenae_c_layout*);
        catenae_c_status (*copy)(void*, std::size_t);
        catenae_c_status (*init)(const void*, std::size_t, void*, std::size_t);
        catenae_c_status (*process)(const void*, std::size_t, void*, std::size_t, void*, std::size_t, const V*,
                                    std::size_t, V*, std::size_t, std::size_t*);
    };

    /// A float sample as V's: itself, or in Q4.27 its nearest word.
    template <typename V>
    V sample_as(float v) {
        if constexpr (std::is_same<V, std::int32_t>::value) {
            return catenae::round_sat<std::int32_t>(static_cast<double>(v) * 134217728.0); // 2^27 is 1
        }
        else {
            return static_cast<V>(v);
        }
    }

    /// Runs a row beside the chain that is `first`, the crossover the row ships, in calls of 37
    /// frames, and gives both a new design between two of them: `next` the chain, `make` the row.
    template <typename X, typename V, typename Make>
    void expect_its_crossover(const split_row<V>& row, const X& first, const X& next, const Make& make) {
        entry_memory m(row.layout);
        const auto&  l = m.l;
        ASSERT_EQ(row.copy(m.configuration->get(), l.configuration_size), CATENAE_C_OK);
        ASSERT_EQ(row.init(m.configuration->get(), l.configuration_size, m.state->get(), l.state_size), CATENAE_C_OK);
        auto                                chain = catenae::chain(first);
        catenae::memory_of<decltype(chain)> mem{};
        chain.reset(mem.state);
        std::uint32_t         seed   = 73;
        constexpr std::size_t frames = 37; // the sizes in sight, for GCC's null-dereference analysis
        for (int call = 0; call < 100; ++call) {
            if (call == 40) {
                catenae::apply_design<X>(chain, next.design());
                ASSERT_EQ(make(m.configuration->get(), l.configuration_size, 0.025, 0.1875), CATENAE_C_OK);
                EXPECT_EQ(make(m.configuration->get(), l.configuration_size, 0.1, 0.05), CATENAE_C_INVALID_ARGUMENT);
            }
            const std::vector<float> samples = noise(frames, seed);
            std::vector<V>           in(frames);
            std::transform(samples.begin(), samples.end(), in.begin(), sample_as<V>);
            std::vector<V> want(3 * frames);
            std::vector<V> got(3 * frames);
            std::size_t    written = 0;
            ASSERT_EQ(chain.process(mem, in, want), frames);
            ASSERT_EQ(row.process(m.configuration->get(), l.configuration_size, m.state->get(), l.state_size,
                                  m.workspace->get(), l.workspace_size, in.data(), in.size(), got.data(), got.size(),
                                  &written),
                      CATENAE_C_OK);
            ASSERT_EQ(written, got.size());
            ASSERT_EQ(std::memcmp(got.data(), want.data(), got.size() * sizeof(V)), 0) << call;
        }
    }

    // Each crossover alone is the one its name says, its order, its type and its form, bit for bit,
    // over the example's corners and through a new pair between two calls: over its ramp's frames in the
    // form that ramps, from the next frame in the form that steps.
    //
    // @relation(CAT-CAPI-006, scope=function)
    TEST(capi, EachSplitIsItsCrossoverBitForBit) {
        const flushing_as_built flushing;
        constexpr double        lower = 250.0 / 48000.0;
        constexpr double        upper = 4000.0 / 48000.0;
        using lr2                     = catenae::crossover<float, 1, 3, 2>;
        using bw3                     = catenae::crossover<float, 1, 3, 3>;
        using lr4                     = catenae::crossover<float, 1, 3, 4>;
        using lr8                     = catenae::crossover<float, 1, 3, 8>;
        using lr16                    = catenae::crossover<float, 1, 3, 16>;
        using lr4_f64                 = catenae::crossover<double, 1, 3, 4>;
        using steps                   = catenae::crossover<float, 1, 3, 4, catenae::redesign::steps>;
        constexpr catenae::crossover_spec<float, 3> first{{static_cast<float>(lower), static_cast<float>(upper)}};
        constexpr catenae::crossover_spec<float, 3> next{{0.025f, 0.1875f}};
        expect_its_crossover<lr2, float>({catenae_c_split_lr2_layout, catenae_c_split_lr2_configuration_copy,
                                          catenae_c_split_lr2_init, catenae_c_split_lr2_process},
                                         *lr2::from_spec(first, 480), *lr2::from_spec(next, 100),
                                         [](void* c, std::size_t size, double lo, double hi) {
                                             return catenae_c_split_lr2_make(c, size, lo, hi, 100u);
                                         });
        expect_its_crossover<bw3, float>({catenae_c_split_bw3_layout, catenae_c_split_bw3_configuration_copy,
                                          catenae_c_split_bw3_init, catenae_c_split_bw3_process},
                                         *bw3::from_spec(first, 480), *bw3::from_spec(next, 100),
                                         [](void* c, std::size_t size, double lo, double hi) {
                                             return catenae_c_split_bw3_make(c, size, lo, hi, 100u);
                                         });
        expect_its_crossover<lr4, float>({catenae_c_split_lr4_layout, catenae_c_split_lr4_configuration_copy,
                                          catenae_c_split_lr4_init, catenae_c_split_lr4_process},
                                         *lr4::from_spec(first, 480), *lr4::from_spec(next, 100),
                                         [](void* c, std::size_t size, double lo, double hi) {
                                             return catenae_c_split_lr4_make(c, size, lo, hi, 100u);
                                         });
        expect_its_crossover<lr8, float>({catenae_c_split_lr8_layout, catenae_c_split_lr8_configuration_copy,
                                          catenae_c_split_lr8_init, catenae_c_split_lr8_process},
                                         *lr8::from_spec(first, 480), *lr8::from_spec(next, 100),
                                         [](void* c, std::size_t size, double lo, double hi) {
                                             return catenae_c_split_lr8_make(c, size, lo, hi, 100u);
                                         });
        expect_its_crossover<lr16, float>({catenae_c_split_lr16_layout, catenae_c_split_lr16_configuration_copy,
                                           catenae_c_split_lr16_init, catenae_c_split_lr16_process},
                                          *lr16::from_spec(first, 480), *lr16::from_spec(next, 100),
                                          [](void* c, std::size_t size, double lo, double hi) {
                                              return catenae_c_split_lr16_make(c, size, lo, hi, 100u);
                                          });
        expect_its_crossover<lr4_f64, double>(
            {catenae_c_split_lr4_f64_layout, catenae_c_split_lr4_f64_configuration_copy, catenae_c_split_lr4_f64_init,
             catenae_c_split_lr4_f64_process},
            *lr4_f64::from_spec({{lower, upper}}, 480), *lr4_f64::from_spec({{0.025, 0.1875}}, 100),
            [](void* c, std::size_t size, double lo, double hi) {
                return catenae_c_split_lr4_f64_make(c, size, lo, hi, 100u);
            });
        expect_its_crossover<steps, float>({catenae_c_split_steps_layout, catenae_c_split_steps_configuration_copy,
                                            catenae_c_split_steps_init, catenae_c_split_steps_process},
                                           *steps::from_spec(first), *steps::from_spec(next),
                                           [](void* c, std::size_t size, double lo, double hi) {
                                               return catenae_c_split_steps_make(c, size, lo, hi);
                                           });
        using lr4_q4_27   = catenae::crossover<catenae::q4_27, 1, 3, 4>;
        using steps_q4_27 = catenae::crossover<catenae::q4_27, 1, 3, 4, catenae::redesign::steps>;
        constexpr catenae::crossover_spec<catenae::q4_27, 3> first_fixed{first.frequency};
        constexpr catenae::crossover_spec<catenae::q4_27, 3> next_fixed{next.frequency};
        expect_its_crossover<lr4_q4_27, std::int32_t>(
            {catenae_c_split_lr4_q4_27_layout, catenae_c_split_lr4_q4_27_configuration_copy,
             catenae_c_split_lr4_q4_27_init, catenae_c_split_lr4_q4_27_process},
            *lr4_q4_27::from_spec(first_fixed, 480), *lr4_q4_27::from_spec(next_fixed, 100),
            [](void* c, std::size_t size, double lo, double hi) {
                return catenae_c_split_lr4_q4_27_make(c, size, lo, hi, 100u);
            });
        expect_its_crossover<steps_q4_27, std::int32_t>(
            {catenae_c_split_steps_q4_27_layout, catenae_c_split_steps_q4_27_configuration_copy,
             catenae_c_split_steps_q4_27_init, catenae_c_split_steps_q4_27_process},
            *steps_q4_27::from_spec(first_fixed), *steps_q4_27::from_spec(next_fixed),
            [](void* c, std::size_t size, double lo, double hi) {
                return catenae_c_split_steps_q4_27_make(c, size, lo, hi);
            });
    }

    /// A cut's row, a value in and one out: its functions, and its maker and its reading where it has them.
    template <typename V>
    struct cut_row {
        void (*layout)(catenae_c_layout*);
        catenae_c_status (*copy)(void*, std::size_t);
        catenae_c_status (*init)(const void*, std::size_t, void*, std::size_t);
        catenae_c_status (*process)(const void*, std::size_t, void*, std::size_t, void*, std::size_t, const V*,
                                    std::size_t, V*, std::size_t, std::size_t*);
        catenae_c_status (*reading)(const void*, std::size_t, const void*, std::size_t, double*, std::size_t);
    };

    /// A float sample as V's: itself, or in q15 and q31 its nearest word.
    template <typename V>
    V full_scale_as(float v) {
        if constexpr (std::is_integral<V>::value) {
            return catenae::round_sat<V>(static_cast<double>(v) * -static_cast<double>(std::numeric_limits<V>::min()));
        }
        else {
            return static_cast<V>(v);
        }
    }

    /// Runs a row beside `first`, which `make` sets it to before its reset, and gives both `next` between two
    /// calls of 37 frames; then compares the row's reading with what `response` and `delay` say of `next`.
    template <typename V, typename Chain, typename First, typename Next, typename Read>
    void expect_its_cut(const cut_row<V>& row, const Chain& first, const Chain& next, const First& make_first,
                        const Next& make_next, const Read& read) {
        entry_memory m(row.layout);
        const auto&  l = m.l;
        ASSERT_EQ(row.copy(m.configuration->get(), l.configuration_size), CATENAE_C_OK);
        ASSERT_EQ(make_first(m.configuration->get(), l.configuration_size), CATENAE_C_OK);
        ASSERT_EQ(row.init(m.configuration->get(), l.configuration_size, m.state->get(), l.state_size), CATENAE_C_OK);
        Chain                     chain = first;
        catenae::memory_of<Chain> mem{};
        chain.reset(mem.state);
        std::uint32_t         seed   = 79;
        constexpr std::size_t frames = 37;
        for (int call = 0; call < 100; ++call) {
            if (call == 40) {
                chain = next; // the state runs on
                ASSERT_EQ(make_next(m.configuration->get(), l.configuration_size), CATENAE_C_OK);
            }
            const std::vector<float> samples = noise(frames, seed);
            std::vector<V>           in(frames);
            std::transform(samples.begin(), samples.end(), in.begin(), full_scale_as<V>);
            std::vector<V> want(frames);
            std::vector<V> got(frames);
            std::size_t    written = 0;
            ASSERT_EQ(chain.process(mem, in, want), frames);
            ASSERT_EQ(row.process(m.configuration->get(), l.configuration_size, m.state->get(), l.state_size,
                                  m.workspace->get(), l.workspace_size, in.data(), in.size(), got.data(), got.size(),
                                  &written),
                      CATENAE_C_OK);
            ASSERT_EQ(written, frames);
            ASSERT_EQ(std::memcmp(got.data(), want.data(), got.size() * sizeof(V)), 0) << call;
        }
        if (row.reading != nullptr) {
            std::vector<double> reading(900);
            ASSERT_EQ(row.reading(m.configuration->get(), l.configuration_size, m.state->get(), l.state_size,
                                  reading.data(), reading.size()),
                      CATENAE_C_OK);
            EXPECT_EQ(reading.front(), 0.5);
            for (std::size_t k = 0; k < reading.size(); k += 4) {
                const auto [h, delay] = read(chain, reading[k]);
                EXPECT_EQ(reading[k + 1], h.re) << reading[k];
                EXPECT_EQ(reading[k + 2], h.im) << reading[k];
                EXPECT_EQ(reading[k + 3], delay) << reading[k];
            }
        }
    }

    /// The reading of a chain of one cut.
    struct one_cut {
        template <typename Chain>
        auto operator()(const Chain& chain, double f) const {
            const auto& design = catenae::stage<0>(chain).design();
            return std::pair(catenae::response_at(design, f), catenae::group_delay_at(design, f));
        }
    };

    /// The reading of the example's two cuts, in series.
    struct both_cuts {
        template <typename Chain>
        auto operator()(const Chain& chain, double f) const {
            const auto& low  = catenae::stage<example::low_cut>(chain).design();
            const auto& high = catenae::stage<example::high_cut>(chain).design();
            return std::pair(catenae::in_series(catenae::response_at(low, f), catenae::response_at(high, f)),
                             catenae::group_delay_at(low, f) + catenae::group_delay_at(high, f));
        }
    };

/// A row's functions by its name, with its reading.
#define CATENAE_C_TEST_CUT(name)                                                                                       \
    {                                                                                                                  \
        catenae_c_##name##_layout, catenae_c_##name##_configuration_copy, catenae_c_##name##_init,                     \
            catenae_c_##name##_process, catenae_c_##name##_reading                                                     \
    }

    /// The direct form's row in S: a low cut of order 3 going to a high cut of the type's order.
    template <typename S, typename V, std::size_t Order = 16, typename Make>
    void expect_biquad_cut(const cut_row<V>& row, const Make& make) {
        using stage    = catenae::ramped_butterworth<S, 1, Order>;
        const auto cut = [](catenae::butterworth_response response, double cutoff, std::uint32_t order) {
            return catenae::chain(
                stage(*catenae::butterworth_design<S, Order>::from_spec({cutoff, response, order}), 100));
        };
        expect_its_cut<V>(
            row, cut(catenae::butterworth_response::highpass, 0.02, 3),
            cut(catenae::butterworth_response::lowpass, 0.2, static_cast<std::uint32_t>(Order)),
            [&make](void* c, std::size_t size) { return make(c, size, 1, 3u, 0.02, 100u); },
            [&make](void* c, std::size_t size) {
                EXPECT_EQ(make(c, size, 2, 3u, 0.02, 100u), CATENAE_C_INVALID_ARGUMENT);
                EXPECT_EQ(make(c, size, 1, static_cast<unsigned>(Order) + 1u, 0.02, 100u), CATENAE_C_OUT_OF_RANGE);
                EXPECT_EQ(make(c, size, 1, 3u, 0.5, 100u), CATENAE_C_OUT_OF_RANGE);
                return make(c, size, 0, static_cast<unsigned>(Order), 0.2, 100u);
            },
            one_cut{});
    }

    /// The state-variable filter's in S: the same low cut going to a high cut of twice its sections' order.
    template <typename S, typename V, std::size_t Sections = 4, typename Make>
    void expect_svf_cut(const cut_row<V>& row, const Make& make) {
        using stage    = catenae::svf<S, 1, Sections>;
        using real     = typename catenae::svf_spec<S>::real;
        const auto cut = [](catenae::svf_response response, double frequency, std::uint32_t order) {
            return catenae::chain(*stage::from_spec(catenae::svf_spec<S>{}
                                                        .with_response(response)
                                                        .with_frequency(static_cast<real>(frequency))
                                                        .with_order(order)
                                                        .with_ramp_frames(100)));
        };
        expect_its_cut<V>(
            row, cut(catenae::svf_response::highpass, 0.02, 3),
            cut(catenae::svf_response::lowpass, 0.2, static_cast<std::uint32_t>(2 * Sections)),
            [&make](void* c, std::size_t size) { return make(c, size, 1, 3u, 0.02, 100u); },
            [&make](void* c, std::size_t size) {
                EXPECT_EQ(make(c, size, 2, 3u, 0.02, 100u), CATENAE_C_INVALID_ARGUMENT);
                EXPECT_EQ(make(c, size, 1, static_cast<unsigned>(2 * Sections) + 1u, 0.02, 100u),
                          CATENAE_C_OUT_OF_RANGE);
                EXPECT_EQ(make(c, size, 1, 3u, 0.5, 100u), CATENAE_C_OUT_OF_RANGE);
                return make(c, size, 0, static_cast<unsigned>(2 * Sections), 0.2, 100u);
            },
            one_cut{});
    }

    // Each cut alone is its stage, bit for bit, in each family and each format, through a new order and a
    // new response between two calls; its reading is its design's; and a response, an order and a corner its
    // designer refuses change nothing.
    //
    // @relation(CAT-CAPI-006, scope=function)
    TEST(capi, EachCutIsItsStageBitForBit) {
        const flushing_as_built flushing;
        expect_biquad_cut<float, float>(CATENAE_C_TEST_CUT(cut_biquad), catenae_c_cut_biquad_make);
        expect_biquad_cut<double, double>(CATENAE_C_TEST_CUT(cut_biquad_f64), catenae_c_cut_biquad_f64_make);
        expect_biquad_cut<catenae::q31, std::int32_t>(CATENAE_C_TEST_CUT(cut_biquad_q31),
                                                      catenae_c_cut_biquad_q31_make);
        expect_biquad_cut<catenae::q15, std::int16_t>(CATENAE_C_TEST_CUT(cut_biquad_q15),
                                                      catenae_c_cut_biquad_q15_make);
        expect_svf_cut<float, float>(CATENAE_C_TEST_CUT(cut_svf), catenae_c_cut_svf_make);
        expect_svf_cut<double, double>(CATENAE_C_TEST_CUT(cut_svf_f64), catenae_c_cut_svf_f64_make);
        expect_svf_cut<catenae::q31, std::int32_t>(CATENAE_C_TEST_CUT(cut_svf_q31), catenae_c_cut_svf_q31_make);
        expect_svf_cut<catenae::q15, std::int16_t>(CATENAE_C_TEST_CUT(cut_svf_q15), catenae_c_cut_svf_q15_make);

        expect_biquad_cut<catenae::q31, std::int32_t, 4>(
            {catenae_c_cut_biquad_two_q31_layout, catenae_c_cut_biquad_two_q31_configuration_copy,
             catenae_c_cut_biquad_two_q31_init, catenae_c_cut_biquad_two_q31_process, nullptr},
            catenae_c_cut_biquad_two_q31_make);
        expect_biquad_cut<catenae::q15, std::int16_t, 4>(
            {catenae_c_cut_biquad_two_q15_layout, catenae_c_cut_biquad_two_q15_configuration_copy,
             catenae_c_cut_biquad_two_q15_init, catenae_c_cut_biquad_two_q15_process, nullptr},
            catenae_c_cut_biquad_two_q15_make);
        expect_svf_cut<catenae::q31, std::int32_t, 2>(
            {catenae_c_cut_svf_two_q31_layout, catenae_c_cut_svf_two_q31_configuration_copy,
             catenae_c_cut_svf_two_q31_init, catenae_c_cut_svf_two_q31_process, nullptr},
            catenae_c_cut_svf_two_q31_make);
        expect_svf_cut<catenae::q15, std::int16_t, 2>(
            {catenae_c_cut_svf_two_q15_layout, catenae_c_cut_svf_two_q15_configuration_copy,
             catenae_c_cut_svf_two_q15_init, catenae_c_cut_svf_two_q15_process, nullptr},
            catenae_c_cut_svf_two_q15_make);

        const auto steps = [](catenae::butterworth_response response, double cutoff, std::uint32_t order) {
            return catenae::chain(catenae::butterworth<float, 1, 16>(
                *catenae::butterworth_design<float, 16>::from_spec({cutoff, response, order})));
        };
        expect_its_cut<float>(
            {catenae_c_cut_biquad_steps_layout, catenae_c_cut_biquad_steps_configuration_copy,
             catenae_c_cut_biquad_steps_init, catenae_c_cut_biquad_steps_process, nullptr},
            steps(catenae::butterworth_response::highpass, 0.02, 3),
            steps(catenae::butterworth_response::lowpass, 0.2, 16),
            [](void* c, std::size_t size) { return catenae_c_cut_biquad_steps_make(c, size, 1, 3u, 0.02); },
            [](void* c, std::size_t size) { return catenae_c_cut_biquad_steps_make(c, size, 0, 16u, 0.2); }, one_cut{});
    }

    /// The example's channel in a family: the cuts it starts with, and another slope for each.
    template <typename Family, typename Make>
    void expect_its_channel(const cut_row<float>& row, const Make& make) {
        using example::slope;
        const auto first = example::make_cuts<Family>({100.0f, slope::db_24}, {8000.0f, slope::db_12}, 48000.0f);
        auto       next  = first;
        ASSERT_TRUE(next);
        ASSERT_TRUE((example::set_cut<Family, example::low_cut>(*next, {80.0f, slope::db_18}, 48000.0f)));
        ASSERT_TRUE((example::set_cut<Family, example::high_cut>(*next, {5000.0f, slope::db_48}, 48000.0f)));
        expect_its_cut<float>(
            row, *first, *next, [](void*, std::size_t) { return CATENAE_C_OK; }, // the row ships the first
            [&make](void* c, std::size_t size) {
                EXPECT_EQ(make(c, size, 80.0, 0u, 5000.0, 8u), CATENAE_C_OUT_OF_RANGE);
                EXPECT_EQ(make(c, size, 80.0, 3u, 5000.0, 9u), CATENAE_C_OUT_OF_RANGE);
                EXPECT_EQ(make(c, size, 80.0, 3u, 24000.0, 8u), CATENAE_C_OUT_OF_RANGE);
                return make(c, size, 80.0, 3u, 5000.0, 8u);
            },
            both_cuts{});
    }

    // The channel's cuts are the example's in each family, bit for bit, where a host chooses another corner
    // and another slope for each between two calls; its reading is the two designs' in series.
    //
    // @relation(CAT-CAPI-006, scope=function)
    TEST(capi, TheChannelsCutsAreTheExamplesBitForBit) {
        const flushing_as_built flushing;
        expect_its_channel<example::in_biquad>(CATENAE_C_TEST_CUT(cuts_in_biquad), catenae_c_cuts_in_biquad_make);
        expect_its_channel<example::in_svf>(CATENAE_C_TEST_CUT(cuts_in_svf), catenae_c_cuts_in_svf_make);
    }

#undef CATENAE_C_TEST_CUT

    /// An analyzer's or a bank's row: its functions, `Values` floats a frame out.
    struct bands_row {
        void (*layout)(catenae_c_layout*);
        void (*table_layout)(catenae_c_design_layout*);
        catenae_c_status (*copy)(void*, std::size_t);
        catenae_c_status (*init)(const void*, std::size_t, void*, std::size_t);
        catenae_c_status (*process)(const void*, std::size_t, void*, std::size_t, void*, std::size_t, const float*,
                                    std::size_t, float*, std::size_t, std::size_t*);
        catenae_c_status (*mean_squares)(const void*, std::size_t, const void*, std::size_t, float*, std::size_t);
    };

    /// A row from the configuration it ships, beside the chain it is.
    template <typename Chain>
    class bands_rig {
      public:
        bands_rig(const bands_row& row, const Chain& chain)
        : m_row(row)
        , m_entry(row.layout)
        , m_chain(chain)
        , m_mem(std::make_unique<catenae::memory_of<Chain>>()) {
            catenae_c_design_layout d{};
            row.table_layout(&d);
            m_table      = std::make_unique<storage>(d.table_size, d.table_align);
            m_table_size = d.table_size;
            EXPECT_EQ(row.copy(m_entry.configuration->get(), m_entry.l.configuration_size), CATENAE_C_OK);
            EXPECT_EQ(row.init(m_entry.configuration->get(), m_entry.l.configuration_size, m_entry.state->get(),
                               m_entry.l.state_size),
                      CATENAE_C_OK);
            m_chain.reset(m_mem->state);
        }

        Chain& chain() {
            return m_chain;
        }

        void* configuration() {
            return m_entry.configuration->get();
        }

        std::size_t size() const {
            return m_entry.l.configuration_size;
        }

        void* table() {
            return m_table->get();
        }

        std::size_t table_size() const {
            return m_table_size;
        }

        /// `calls` calls of 48 frames of noise through both: the same bits out and, where the row reads
        /// them, the same mean squares, which it leaves in `levels`.
        void run(int calls) {
            constexpr std::size_t in_values  = Chain::input_port::channels;
            constexpr std::size_t out_values = Chain::output_port::channels;
            for (int call = 0; call < calls; ++call) {
                const std::vector<float> in = noise(48 * in_values, m_seed);
                std::vector<float>       want(48 * out_values);
                std::vector<float>       got(want.size());
                std::size_t              written = 0;
                ASSERT_EQ(m_chain.process(*m_mem, in, want), 48u);
                ASSERT_EQ(m_row.process(configuration(), size(), m_entry.state->get(), m_entry.l.state_size,
                                        m_entry.workspace->get(), m_entry.l.workspace_size, in.data(), in.size(),
                                        got.data(), got.size(), &written),
                          CATENAE_C_OK);
                ASSERT_EQ(written, got.size());
                ASSERT_EQ(std::memcmp(got.data(), want.data(), got.size() * sizeof(float)), 0) << call;
                if (m_row.mean_squares != nullptr) {
                    ASSERT_EQ(m_row.mean_squares(configuration(), size(), m_entry.state->get(), m_entry.l.state_size,
                                                 levels.data(), levels.size()),
                              CATENAE_C_OK);
                }
            }
        }

        const typename Chain::state& state() const {
            return m_mem->state;
        }

        const void* c_state() const {
            return m_entry.state->get();
        }

        std::size_t state_size() const {
            return m_entry.l.state_size;
        }

        std::array<float, 62> levels{}; ///< the row's mean squares after the last call

      private:
        bands_row                                  m_row;
        entry_memory                               m_entry;
        Chain                                      m_chain;
        std::unique_ptr<catenae::memory_of<Chain>> m_mem;
        std::unique_ptr<storage>                   m_table;
        std::size_t                                m_table_size = 0;
        std::uint32_t                              m_seed       = 83;
    };

    // The analyzer is the example's, bit for bit, its levels read, as a host changes its weighting and
    // then its rate between calls and the state runs on; a rate its last band does not fit, a time
    // constant that is none and a table too short are refused, and a refusal changes nothing.
    //
    // @relation(CAT-CAPI-005, CAT-CAPI-006, CAT-CAPI-007, scope=function)
    TEST(capi, TheAnalyzerIsItsChainBitForBit) {
        const flushing_as_built flushing;
        using meter = example::third_octaves_t;
        bands_rig<example::analyzer_t> row({catenae_c_third_octaves_layout, catenae_c_third_octaves_make_layout,
                                            catenae_c_third_octaves_configuration_copy, catenae_c_third_octaves_init,
                                            catenae_c_third_octaves_process, catenae_c_third_octaves_mean_squares},
                                           example::analyzer);
        const auto                     the_levels_are_the_meters = [&row]() {
            const auto& stage = row.chain().stage<meter>();
            const auto& want  = stage.result(example::analyzer_t::stage_state<meter>(row.state()));
            EXPECT_EQ(std::memcmp(row.levels.data(), want.data(), sizeof want), 0);
            std::array<float, 62> db{};
            ASSERT_EQ(catenae_c_third_octaves_levels_db(row.configuration(), row.size(), row.c_state(),
                                                                            row.state_size(), db.data(), db.size()),
                                          CATENAE_C_OK);
            for (std::size_t i = 0; i < db.size(); ++i) {
                EXPECT_GT(want[i], 0.0f) << i;
                EXPECT_FLOAT_EQ(db[i], meter::decibels(want[i])) << i;
            }
        };
        const auto make = [&row](double rate, double frames) {
            return catenae_c_third_octaves_make(row.table(), row.table_size(), nullptr, 0, row.configuration(),
                                                row.size(), rate, frames);
        };
        row.run(30);
        the_levels_are_the_meters();

        // S, and time constants that are refused, which leave it.
        const auto slow = meter::design_type::coefficient_of(48000.0f);
        ASSERT_TRUE(slow.has_value());
        example::set_weighting(row.chain(), *slow);
        constexpr double nan = std::numeric_limits<double>::quiet_NaN();
        for (const double frames : {48000.0, 0.0, -1.0, 0.5, 2e6, 1e39, nan}) {
            ASSERT_EQ(catenae_c_third_octaves_set_time_constant_frames(row.configuration(), row.size(), frames),
                      CATENAE_C_OK);
        }
        row.run(30);
        the_levels_are_the_meters();

        // Another rate, after what is refused.
        EXPECT_EQ(make(32000.0, 4000.0), CATENAE_C_OUT_OF_RANGE);
        for (const double rate : {0.0, nan, 1e39}) {
            EXPECT_NE(make(rate, 6000.0), CATENAE_C_OK) << rate;
        }
        EXPECT_EQ(make(44100.0, 0.0), CATENAE_C_INVALID_ARGUMENT);
        EXPECT_EQ(make(44100.0, 1e39), CATENAE_C_INVALID_ARGUMENT);
        EXPECT_EQ(make(44100.0, 2e6), CATENAE_C_OUT_OF_RANGE);
        EXPECT_EQ(catenae_c_third_octaves_make(row.table(), row.table_size() - 1, nullptr, 0, row.configuration(),
                                               row.size(), 44100.0, 5512.5),
                  CATENAE_C_WRONG_SIZE);
        row.run(30);
        the_levels_are_the_meters();
        example::band_words words{};
        const auto          made = example::analyzer_at(44100.0f, words);
        ASSERT_TRUE(made.has_value());
        row.chain() = *made;
        ASSERT_EQ(make(44100.0, 5512.5), CATENAE_C_OK);
        EXPECT_EQ(std::memcmp(row.table(), words.data(), sizeof words), 0);
        row.run(30);
        the_levels_are_the_meters();
    }

    // The analyzer of one section a band is its meter, and each bank alone the filter bank of its count
    // of sections, bit for bit, at 48 kHz and made again at 44.1.
    //
    // @relation(CAT-CAPI-006, CAT-CAPI-007, scope=function)
    TEST(capi, EachBankOfThirdOctavesIsItsStageBitForBit) {
        const flushing_as_built flushing;
        using meter         = catenae::band_meter<float, 2, 31, 1>;
        using single        = catenae::filter_bank<float, 1, 31, 1>;
        using triple        = catenae::filter_bank<float, 1, 31, 3>;
        const auto bands_at = [](float rate) {
            return catenae::filter_bank_spec<float, 31>{}.with_bands(
                *catenae::at_rate<float>(example::third_octave_centres, rate));
        };
        std::array<catenae::band_section<float>, 31>     rows{};
        std::array<catenae::band_section<float>, 31>     rows_44{};
        std::array<catenae::band_section<float>, 31 * 3> three_44{};

        const auto chain_of = [&bands_at](float rate, float frames, auto& table) {
            return catenae::chain(catenae::tap{*meter::from_spec({bands_at(rate), frames}, table)});
        };
        auto                          analyzer = chain_of(48000.0f, 6000.0f, rows);
        bands_rig<decltype(analyzer)> levels(
            {catenae_c_third_octaves_one_section_layout, catenae_c_third_octaves_one_section_make_layout,
             catenae_c_third_octaves_one_section_configuration_copy, catenae_c_third_octaves_one_section_init,
             catenae_c_third_octaves_one_section_process, catenae_c_third_octaves_one_section_mean_squares},
            analyzer);
        const auto the_levels_are_the_meters = [&levels]() {
            using chain_t = decltype(analyzer);
            const auto& want =
                levels.chain().template stage<meter>().result(chain_t::template stage_state<meter>(levels.state()));
            EXPECT_GT(want[61], 0.0f);
            EXPECT_EQ(std::memcmp(levels.levels.data(), want.data(), sizeof want), 0);
        };
        levels.run(30);
        the_levels_are_the_meters();
        levels.chain() = chain_of(44100.0f, 800.0f, rows_44);
        ASSERT_EQ(catenae_c_third_octaves_one_section_make(levels.table(), levels.table_size(), nullptr, 0,
                                                           levels.configuration(), levels.size(), 44100.0, 800.0),
                  CATENAE_C_OK);
        levels.run(30);
        the_levels_are_the_meters();

        bands_rig<catenae::chain<single>> one(
            {catenae_c_third_octave_bank_one_section_layout, catenae_c_third_octave_bank_one_section_make_layout,
             catenae_c_third_octave_bank_one_section_configuration_copy, catenae_c_third_octave_bank_one_section_init,
             catenae_c_third_octave_bank_one_section_process, nullptr},
            catenae::chain(*single::from_spec(bands_at(48000.0f), rows)));
        one.run(10);
        one.chain() = catenae::chain(*single::from_spec(bands_at(44100.0f), rows_44));
        ASSERT_EQ(catenae_c_third_octave_bank_one_section_make(one.table(), one.table_size(), nullptr, 0,
                                                               one.configuration(), one.size(), 44100.0),
                  CATENAE_C_OK);
        one.run(10);

        bands_rig<catenae::chain<triple>> three(
            {catenae_c_third_octave_bank_layout, catenae_c_third_octave_bank_make_layout,
             catenae_c_third_octave_bank_configuration_copy, catenae_c_third_octave_bank_init,
             catenae_c_third_octave_bank_process, nullptr},
            catenae::chain(triple{example::third_octaves_design}));
        three.run(10);
        three.chain() = catenae::chain(*triple::from_spec(bands_at(44100.0f), three_44));
        EXPECT_EQ(catenae_c_third_octave_bank_make(three.table(), three.table_size(), nullptr, 0, three.configuration(),
                                                   three.size(), 32000.0),
                  CATENAE_C_OUT_OF_RANGE);
        ASSERT_EQ(catenae_c_third_octave_bank_make(three.table(), three.table_size(), nullptr, 0, three.configuration(),
                                                   three.size(), 44100.0),
                  CATENAE_C_OK);
        three.run(10);
    }

    /// What a played entry's handler is handed: the packet's first word and the frame within the
    /// call, and the configuration whose level a Note On opens.
    struct played_log {
        void*                                              configuration = nullptr;
        std::size_t                                        size          = 0;
        std::vector<std::pair<std::uint32_t, std::size_t>> heard;
    };

    /// A Note On's level, its velocity's 16 bits over 65536; a Note Off's, zero; else none.
    bool level_of(std::uint32_t w0, std::uint32_t w1, float& level) {
        const std::uint32_t status = (w0 >> 20) & 0xfu;
        if ((w0 >> 28) != 4u || (status != 0x9u && status != 0x8u)) {
            return false;
        }
        level = status == 0x9u ? static_cast<float>(w1 >> 16) / 65536.0f : 0.0f;
        return true;
    }

    void played_handler(void* user, const std::uint32_t words[4], std::size_t frame) {
        auto* log = static_cast<played_log*>(user);
        log->heard.emplace_back(words[0], frame);
        float level = 0.0f;
        if (level_of(words[0], words[1], level)) {
            static_cast<void>(catenae_c_midi_voice_set_level(log->configuration, log->size, level));
        }
    }

    // A played entry refuses what play refuses: a clock it cannot make, a call longer than the
    // clock's latency, and no handler; a producer's bytes or packet absent are NULL.
    //
    // @relation(CAT-CAPI-011, scope=function)
    TEST(capi, APlayedCallLongerThanItsClocksLatencyIsAStatus) {
        const flushing_as_built flushing;
        entry_memory            voice(catenae_c_midi_voice_layout);
        const auto&             l = voice.l;
        void*                   c = voice.configuration->get();
        void*                   s = voice.state->get();
        ASSERT_EQ(catenae_c_midi_voice_configuration_copy(c, l.configuration_size), CATENAE_C_OK);
        EXPECT_EQ(catenae_c_midi_voice_init(c, l.configuration_size, s, l.state_size, 1, 0, 64),
                  CATENAE_C_INVALID_ARGUMENT);
        // The clock refuses a latency of 2^31 frames or more, and takes the largest below it.
        EXPECT_EQ(catenae_c_midi_voice_init(c, l.configuration_size, s, l.state_size, 1, 1, 0x80000000u),
                  CATENAE_C_INVALID_ARGUMENT);
        EXPECT_EQ(catenae_c_midi_voice_init(c, l.configuration_size, s, l.state_size, 1, 1, 0x7FFFFFFFu), CATENAE_C_OK);
        ASSERT_EQ(catenae_c_midi_voice_init(c, l.configuration_size, s, l.state_size, 1, 1, 64), CATENAE_C_OK);
        const std::vector<float> silence(2 * 65);
        std::vector<float>       frequency(65, 0.02f);
        std::vector<float>       cutoff(65, 0.1f);
        std::vector<float>       out(2 * 65);
        std::size_t              written = 0;
        played_log               log{c, l.configuration_size, {}};
        EXPECT_EQ(catenae_c_midi_voice_process(c, l.configuration_size, s, l.state_size, voice.workspace->get(),
                                               l.workspace_size, silence.data(), 2 * 65, out.data(), out.size(),
                                               &written, 0, &played_handler, &log, frequency.data(), 65, cutoff.data(),
                                               65),
                  CATENAE_C_CALL_ABOVE_LATENCY);
        EXPECT_EQ(catenae_c_midi_voice_process(c, l.configuration_size, s, l.state_size, voice.workspace->get(),
                                               l.workspace_size, silence.data(), 2 * 64, out.data(), out.size(),
                                               &written, 0, nullptr, &log, frequency.data(), 64, cutoff.data(), 64),
                  CATENAE_C_NULL);
        EXPECT_EQ(catenae_c_midi_voice_process(c, l.configuration_size, s, l.state_size, voice.workspace->get(),
                                               l.workspace_size, silence.data(), 2 * 64, out.data(), out.size(),
                                               &written, 0, &played_handler, &log, frequency.data(), 64, cutoff.data(),
                                               64),
                  CATENAE_C_OK);
        EXPECT_EQ(written, out.size() - 2);
        EXPECT_EQ(catenae_c_midi_voice_feed(c, l.configuration_size, s, l.state_size, nullptr, 1, 0), CATENAE_C_NULL);
        EXPECT_EQ(catenae_c_midi_voice_push(c, l.configuration_size, s, l.state_size, nullptr, 0), CATENAE_C_NULL);
        std::uint32_t count = 1;
        EXPECT_EQ(catenae_c_midi_voice_dropped(s, l.state_size, nullptr), CATENAE_C_NULL);
        ASSERT_EQ(catenae_c_midi_voice_dropped(s, l.state_size, &count), CATENAE_C_OK);
        EXPECT_EQ(count, 0u);
        EXPECT_TRUE(log.heard.empty());
    }

    // The voice played from the example's phrase through the C ABI is the voice played by `play`
    // from a queue of its own, bit for bit: the same packets at the same frames, each Note On
    // opening the level through the section's setter as the C++ handler opens it through the
    // chain's, none dropped and none late. A packet pushed whole is translated where it is MIDI
    // 1.0's and heard where it is due.
    //
    // @relation(CAT-CAPI-006, CAT-CAPI-011, scope=function)
    TEST(capi, APlayedEntryIsItsChainPlayedBitForBit) {
        const flushing_as_built flushing;
        entry_memory            voice(catenae_c_midi_voice_layout);
        const auto&             l = voice.l;
        void*                   c = voice.configuration->get();
        void*                   s = voice.state->get();
        ASSERT_EQ(catenae_c_midi_voice_configuration_copy(c, l.configuration_size), CATENAE_C_OK);
        ASSERT_EQ(catenae_c_midi_voice_init(c, l.configuration_size, s, l.state_size, 1000, 1, 64), CATENAE_C_OK);
        played_log log{c, l.configuration_size, {}};

        auto path = example::midi_voice;
        auto mem  = std::make_unique<catenae::memory_of<example::midi_voice_t>>();
        path.reset(mem->state);
        const catenae::frame_clock                         clock{example::midi_clock};
        catenae::frame_clock_state                         clock_state{};
        catenae::midi_queue<64>::state                     queue{};
        catenae::byte_parser_state                         parser{};
        catenae::translator_state                          translator{};
        catenae::sources<64>                               src{&clock, &clock_state, {&queue}, 0u};
        std::vector<std::pair<std::uint32_t, std::size_t>> heard;
        const auto                                         push = [&](const catenae::packet& p, std::uint32_t ticks) {
            catenae::translator{}.feed(translator, p, [&](const catenae::packet& q) {
                static_cast<void>(
                    catenae::midi_queue<64>{}.push(queue, catenae::stamped{q, clock.stamp(clock_state, ticks)}));
            });
        };
        const auto handle = [&](const catenae::packet& p, std::size_t frame) {
            heard.emplace_back(p.words[0], frame);
            float level = 0.0f;
            if (level_of(p.words[0], p.words[1], level)) {
                catenae::apply_design<example::midi_level>(path, catenae::gain_design<float>{level, 96});
            }
        };

        // A Note On of A5 pushed whole at frame 640, a MIDI 1.0 packet the entry translates.
        const std::array<std::uint32_t, 4> pushed{0x20907860u, 0u, 0u, 0u};
        const std::uint32_t                pushed_at = 640;
        const std::vector<float>           silence(2 * 64);
        const std::vector<float>           frequency(64, 440.0f / 24000.0f);
        const std::vector<float>           cutoff(64, 0.1f);
        std::size_t                        next = 0;
        for (std::uint32_t call = 0; call < 940; ++call) {
            const std::uint32_t first = call * 64u;
            while (next < example::midi_phrase.size() && example::midi_phrase[next].frame < first) {
                const example::midi_byte& b = example::midi_phrase[next++];
                ASSERT_EQ(
                    catenae_c_midi_voice_feed(c, l.configuration_size, s, l.state_size, &b.value, 1, b.frame * 1000u),
                    CATENAE_C_OK);
                catenae::byte_parser{}.feed(parser, b.value,
                                            [&](const catenae::packet& p) { push(p, b.frame * 1000u); });
            }
            if (first == pushed_at + 64u) {
                ASSERT_EQ(catenae_c_midi_voice_push(c, l.configuration_size, s, l.state_size, pushed.data(),
                                                    pushed_at * 1000u),
                          CATENAE_C_OK);
                push(catenae::packet{pushed}, pushed_at * 1000u);
            }
            std::vector<float> got(2 * 64);
            std::vector<float> want(2 * 64);
            std::size_t        written = 0;
            ASSERT_EQ(catenae_c_midi_voice_process(c, l.configuration_size, s, l.state_size, voice.workspace->get(),
                                                   l.workspace_size, silence.data(), silence.size(), got.data(),
                                                   got.size(), &written, first * 1000u, &played_handler, &log,
                                                   frequency.data(), frequency.size(), cutoff.data(), cutoff.size()),
                      CATENAE_C_OK)
                << call;
            ASSERT_EQ(written, got.size()) << call;
            ASSERT_EQ(catenae::play(path, *mem, silence, want, src, first * 1000u, handle,
                                    catenae::control<example::midi_carrier, catenae::unit::frequency>(frequency),
                                    catenae::control<example::lfo_filter_t, catenae::unit::frequency>(cutoff)),
                      64u);
            ASSERT_EQ(std::memcmp(got.data(), want.data(), got.size() * sizeof(float)), 0) << call;
        }
        EXPECT_EQ(log.heard, heard);
        EXPECT_EQ(heard.size(), 23u);         // the phrase's 22 and the one pushed
        EXPECT_EQ(heard.front().second, 48u); // the controller's last byte at frame 432, heard 64 frames on
        std::uint32_t count = 1;
        ASSERT_EQ(catenae_c_midi_voice_dropped(s, l.state_size, &count), CATENAE_C_OK);
        EXPECT_EQ(count, 0u);
        count = 1;
        ASSERT_EQ(catenae_c_midi_voice_late(s, l.state_size, &count), CATENAE_C_OK);
        EXPECT_EQ(count, 0u);
        EXPECT_EQ(src.late, 0u);
    }

    /// The played voice's row over its storage, each call shortened to what a test varies.
    struct played_voice {
        entry_memory m{catenae_c_midi_voice_layout};

        played_voice() {
            EXPECT_EQ(catenae_c_midi_voice_configuration_copy(c(), csize()), CATENAE_C_OK);
        }

        void* c() noexcept {
            return m.configuration->get();
        }

        void* s() noexcept {
            return m.state->get();
        }

        void* w() noexcept {
            return m.workspace->get();
        }

        std::size_t csize() const noexcept {
            return m.l.configuration_size;
        }

        std::size_t ssize() const noexcept {
            return m.l.state_size;
        }

        std::size_t wsize() const noexcept {
            return m.l.workspace_size;
        }

        catenae_c_status init(std::uint32_t numerator, std::uint32_t denominator, std::uint32_t latency) {
            return catenae_c_midi_voice_init(c(), csize(), s(), ssize(), numerator, denominator, latency);
        }

        catenae_c_status feed(const std::vector<std::uint8_t>& bytes, std::uint32_t ticks) {
            return catenae_c_midi_voice_feed(c(), csize(), s(), ssize(), bytes.data(), bytes.size(), ticks);
        }

        catenae_c_status push(std::uint32_t word, std::uint32_t ticks) {
            return push_words(std::array<std::uint32_t, 4>{word, 0u, 0u, 0u}, ticks);
        }

        /// A packet pushed by its four words.
        catenae_c_status push_words(const std::array<std::uint32_t, 4>& words, std::uint32_t ticks) {
            return catenae_c_midi_voice_push(c(), csize(), s(), ssize(), words.data(), ticks);
        }

        catenae_c_status process(const float* in, std::size_t in_values, float* out, std::size_t out_values,
                                 std::size_t* written, std::uint32_t ticks, catenae_c_handler handler, void* user,
                                 const float* frequency, std::size_t frequency_values, const float* cutoff,
                                 std::size_t cutoff_values) {
            return catenae_c_midi_voice_process(c(), csize(), s(), ssize(), w(), wsize(), in, in_values, out,
                                                out_values, written, ticks, handler, user, frequency, frequency_values,
                                                cutoff, cutoff_values);
        }

        /// A count the row reads, or all ones where the read is refused.
        std::uint32_t dropped() {
            std::uint32_t n = 0xFFFFFFFFu;
            EXPECT_EQ(catenae_c_midi_voice_dropped(s(), ssize(), &n), CATENAE_C_OK);
            return n;
        }

        std::uint32_t late() {
            std::uint32_t n = 0xFFFFFFFFu;
            EXPECT_EQ(catenae_c_midi_voice_late(s(), ssize(), &n), CATENAE_C_OK);
            return n;
        }
    };

    /// A packet a handler was handed: the call it came in, its frame within the call, and its first
    /// word.
    using heard_packet = std::tuple<std::uint32_t, std::size_t, std::uint32_t>;

    /// A packet's four words.
    using packet_words = std::array<std::uint32_t, 4>;

    /// What a row's handler keeps: the row, whose level a note sets and whose late count it reads
    /// as it runs, the call under way, and each packet it was handed, with its four words beside.
    struct voice_ear {
        played_voice*              row  = nullptr;
        std::uint32_t              call = 0;
        std::vector<heard_packet>  heard;
        std::vector<std::uint32_t> late_inside; ///< the row's late count, read at each packet
        std::vector<packet_words>  words;       ///< each packet's four words, in `heard`'s order
    };

    void ear_handler(void* user, const std::uint32_t words[4], std::size_t frame) {
        auto* ear = static_cast<voice_ear*>(user);
        ear->heard.emplace_back(ear->call, frame, words[0]);
        ear->words.push_back(packet_words{words[0], words[1], words[2], words[3]});
        ear->late_inside.push_back(ear->row->late());
        float level = 0.0f;
        if (level_of(words[0], words[1], level)) {
            static_cast<void>(catenae_c_midi_voice_set_level(ear->row->c(), ear->row->csize(), level));
        }
    }

    /// A call of `frames` frames of silence at the reading `ticks`, the controls constant: its
    /// status, and its output where `out` is given.
    catenae_c_status silent_call(played_voice& row, voice_ear& ear, std::size_t frames, std::uint32_t ticks,
                                 std::vector<float>* out = nullptr) {
        const std::vector<float> silence(2 * frames);
        const std::vector<float> frequency(frames, 440.0f / 24000.0f);
        const std::vector<float> cutoff(frames, 0.1f);
        std::vector<float>       mine(2 * frames);
        std::vector<float>&      y       = out != nullptr ? *out : mine;
        std::size_t              written = 0;
        y.assign(2 * frames, 0.0f);
        const catenae_c_status status =
            row.process(silence.data(), silence.size(), y.data(), y.size(), &written, ticks, &ear_handler, &ear,
                        frequency.data(), frequency.size(), cutoff.data(), cutoff.size());
        if (status == CATENAE_C_OK) {
            EXPECT_EQ(written, y.size());
        }
        ++ear.call;
        return status;
    }

    /// The MIDI 2.0 Note On or Note Off the translation makes of a MIDI 1.0 one's first word: the
    /// type 4, the group, status, channel and note kept (M2-104-UM, D.3.1).
    constexpr std::uint32_t translated_note(std::uint32_t word) noexcept {
        return (word & 0x0FFFFF00u) | 0x40000000u;
    }

    // The two counts are read as what happened, not as 0. Seventy Note Ons pushed into the voice's
    // queue of 64 leave 64 and drop six, counted at once and by no call. The 64 are due a latency
    // after their stamp and are not late. A packet stamped three buffers ago is applied where the
    // call stands and counted late, once, when its call returns: read inside the handler the count
    // does not yet hold the call's own. A call with no late packet leaves the count, and a packet
    // on time leaves it too; the dropped count moves with neither.
    //
    // @relation(CAT-CAPI-011, scope=function)
    TEST(capi, APlayedEntryCountsWhatItDropsAndWhatItAppliesLate) {
        const flushing_as_built flushing;
        played_voice            row;
        voice_ear               ear{&row, 0, {}, {}, {}};
        // A counter of one tick a frame, so a reading is a frame; calls of 64 frames, the latency.
        ASSERT_EQ(row.init(1, 1, 64), CATENAE_C_OK);
        EXPECT_EQ(row.dropped(), 0u);
        EXPECT_EQ(row.late(), 0u);
        const std::uint32_t pushed   = 70;
        const std::uint32_t capacity = 64; // the manifest's row
        for (std::uint32_t i = 0; i < pushed; ++i) {
            ASSERT_EQ(row.push(0x20900064u | (i << 8), 0), CATENAE_C_OK); // Note On, note i
        }
        EXPECT_EQ(row.dropped(), pushed - capacity);
        EXPECT_EQ(row.late(), 0u);
        // Stamped 0 before any buffer, they are due at frame 64: none in the first call, all at the
        // second's first frame, the 64 kept in order and the last six gone.
        ASSERT_EQ(silent_call(row, ear, 64, 0), CATENAE_C_OK);
        EXPECT_TRUE(ear.heard.empty());
        ASSERT_EQ(silent_call(row, ear, 64, 64), CATENAE_C_OK);
        ASSERT_EQ(ear.heard.size(), capacity);
        for (std::uint32_t i = 0; i < capacity; ++i) {
            EXPECT_EQ(ear.heard[i], heard_packet(1u, 0u, translated_note(0x20900064u | (i << 8)))) << i;
        }
        EXPECT_EQ(row.dropped(), 6u);
        EXPECT_EQ(row.late(), 0u);
        for (std::uint32_t call = 2; call < 5; ++call) {
            ASSERT_EQ(silent_call(row, ear, 64, call * 64u), CATENAE_C_OK);
        }
        // The latest buffer began at 256. A reading of 64 is frame 64, due at 128, which the call
        // that begins at 320 has passed: applied at its frame 0, late.
        ASSERT_EQ(row.push(0x20904050u, 64), CATENAE_C_OK);
        EXPECT_EQ(row.late(), 0u);
        ASSERT_EQ(silent_call(row, ear, 64, 320), CATENAE_C_OK);
        ASSERT_EQ(ear.heard.size(), capacity + 1u);
        EXPECT_EQ(ear.heard.back(), heard_packet(5u, 0u, translated_note(0x20904050u)));
        EXPECT_EQ(ear.late_inside.back(), 0u); // not yet the call's own
        EXPECT_EQ(row.late(), 1u);
        EXPECT_EQ(row.dropped(), 6u);
        // A call with nothing due leaves both, and a second late packet adds one.
        ASSERT_EQ(silent_call(row, ear, 64, 384), CATENAE_C_OK);
        EXPECT_EQ(row.late(), 1u);
        ASSERT_EQ(row.push(0x20904150u, 64), CATENAE_C_OK);
        ASSERT_EQ(silent_call(row, ear, 64, 448), CATENAE_C_OK);
        ASSERT_EQ(ear.heard.size(), capacity + 2u);
        EXPECT_EQ(ear.heard.back(), heard_packet(7u, 0u, translated_note(0x20904150u)));
        EXPECT_EQ(ear.late_inside.back(), 1u);
        EXPECT_EQ(row.late(), 2u);
        // A packet read at 458, ten frames into the buffer that began at 448, is due at 522: frame
        // 10 of the call that begins at 512, on time.
        ASSERT_EQ(row.push(0x20904250u, 458), CATENAE_C_OK);
        ASSERT_EQ(silent_call(row, ear, 64, 512), CATENAE_C_OK);
        ASSERT_EQ(ear.heard.size(), capacity + 3u);
        EXPECT_EQ(ear.heard.back(), heard_packet(8u, 10u, translated_note(0x20904250u)));
        EXPECT_EQ(row.late(), 2u);
        EXPECT_EQ(row.dropped(), 6u);
    }

    // What `_push` queues: a MIDI 1.0 channel voice message translated, a packet of another type as
    // it is, and nothing, with a status of 0, for what the translation holds (a bank select) and
    // for a type 2 packet that is no channel voice message, whose status is below Note Off's. A
    // packet is its four words: `_push` queues each and the handler is handed each, which a packet
    // of 128 bits and one of type 4 show, their four words all different. The Note On's four
    // words are the translation's, and M2-104-UM's by hand.
    //
    // @relation(CAT-CAPI-011, scope=function)
    TEST(capi, APlayedEntryQueuesNothingForAPacketThatIsNoMessage) {
        const flushing_as_built flushing;
        played_voice            row;
        voice_ear               ear{&row, 0, {}, {}, {}};
        ASSERT_EQ(row.init(1, 1, 64), CATENAE_C_OK);
        EXPECT_EQ(row.push(0x20103C64u, 0), CATENAE_C_OK); // type 2, a status of 1: no message
        EXPECT_EQ(row.push(0x20703C64u, 0), CATENAE_C_OK); // a status of 7
        EXPECT_EQ(row.push(0x20F03C64u, 0), CATENAE_C_OK); // a status of 15
        EXPECT_EQ(row.push(0x20B00005u, 0), CATENAE_C_OK); // bank select, held for a program change
        ASSERT_EQ(silent_call(row, ear, 64, 0), CATENAE_C_OK);
        ASSERT_EQ(silent_call(row, ear, 64, 64), CATENAE_C_OK);
        EXPECT_TRUE(ear.heard.empty());
        EXPECT_EQ(row.dropped(), 0u);
        const packet_words data{0x50010203u, 0x04050607u, 0x08090A0Bu, 0x0C0D0E0Fu};   // type 5, 128 bits
        const packet_words voiced{0x40913E00u, 0xC0000000u, 0x11111111u, 0x22222222u}; // type 4 already
        EXPECT_EQ(row.push(0x10F80000u, 128), CATENAE_C_OK);  // type 1, a timing clock: as it is
        EXPECT_EQ(row.push_words(data, 128), CATENAE_C_OK);   // its four words as they are
        EXPECT_EQ(row.push_words(voiced, 128), CATENAE_C_OK); // and these
        EXPECT_EQ(row.push(0x20903C64u, 128), CATENAE_C_OK);  // type 2, a Note On: translated
        ASSERT_EQ(silent_call(row, ear, 64, 128), CATENAE_C_OK);
        ASSERT_EQ(silent_call(row, ear, 64, 192), CATENAE_C_OK);
        const std::vector<heard_packet> want{heard_packet(3u, 0u, 0x10F80000u), heard_packet(3u, 0u, data[0]),
                                             heard_packet(3u, 0u, voiced[0]),
                                             heard_packet(3u, 0u, translated_note(0x20903C64u))};
        EXPECT_EQ(ear.heard, want);
        // The Note On of velocity 100 by hand (M2-104-UM, D.3.1): type 4 with the group, status,
        // channel and note kept, then the velocity in 16 bits over an attribute of 0. Seven bits
        // are scaled to 16 as M2-115-U scales them: 100 << 9 is 0xC800, and a value above the
        // centre has its low six bits, 36, repeated below, 36 << 3 and then 36 >> 3, so the
        // velocity is 0xC800 | 0x0120 | 0x0004. The library's translation gives the same words.
        const packet_words        note_on{0x40903C00u, 0xC9240000u, 0u, 0u};
        catenae::translator_state fresh{};
        catenae::packet           translated{};
        ASSERT_TRUE(catenae::translator{}.translate(fresh, catenae::packet{{0x20903C64u, 0u, 0u, 0u}}, translated));
        EXPECT_EQ(translated.words, note_on);
        const std::vector<packet_words> whole{packet_words{0x10F80000u, 0u, 0u, 0u}, data, voiced, note_on};
        EXPECT_EQ(ear.words, whole);
        EXPECT_EQ(row.late(), 0u);
    }

    /// The voice played in C++ beside a row: the chain and its memory, the clock, the queue, the
    /// parser and the translation, each its own and each made fresh by `start`, which is what an
    /// init is to make of the row's.
    struct voice_twin {
        example::midi_voice_t                                      path = example::midi_voice;
        std::unique_ptr<catenae::memory_of<example::midi_voice_t>> mem;
        catenae::frame_clock                                       clock{example::midi_clock};
        catenae::frame_clock_state                                 clock_state{};
        catenae::midi_queue<64>::state                             queue{};
        catenae::byte_parser_state                                 parser{};
        catenae::translator_state                                  translator{};
        std::uint32_t                                              late = 0;
        std::uint32_t                                              call = 0;
        std::vector<heard_packet>                                  heard;

        void start(std::uint32_t numerator, std::uint32_t denominator, std::uint32_t latency) {
            mem = std::make_unique<catenae::memory_of<example::midi_voice_t>>();
            path.reset(mem->state);
            clock = catenae::frame_clock{
                catenae::frame_clock_design::from_spec(catenae::frame_clock_spec{numerator, denominator, latency})
                    .value()};
            clock_state = catenae::frame_clock_state{};
            queue       = catenae::midi_queue<64>::state{};
            parser      = catenae::byte_parser_state{};
            translator  = catenae::translator_state{};
            late        = 0;
        }

        void push(const catenae::packet& p, std::uint32_t ticks) {
            catenae::translator{}.feed(translator, p, [&](const catenae::packet& q) {
                static_cast<void>(
                    catenae::midi_queue<64>{}.push(queue, catenae::stamped{q, clock.stamp(clock_state, ticks)}));
            });
        }

        void feed(const std::vector<std::uint8_t>& bytes, std::uint32_t ticks) {
            for (const std::uint8_t byte : bytes) {
                catenae::byte_parser{}.feed(parser, byte, [&](const catenae::packet& p) { push(p, ticks); });
            }
        }

        std::uint32_t dropped() {
            return catenae::midi_queue<64>{}.dropped(queue);
        }

        /// A call of `frames` frames of silence at the reading `ticks`, the controls constant, a
        /// note setting the level as the row's handler sets it.
        void silent_call(std::size_t frames, std::uint32_t ticks, std::vector<float>& out) {
            const std::vector<float> silence(2 * frames);
            const std::vector<float> frequency(frames, 440.0f / 24000.0f);
            const std::vector<float> cutoff(frames, 0.1f);
            out.assign(2 * frames, 0.0f);
            catenae::sources<64> src{&clock, &clock_state, {&queue}, 0u};
            const auto           handle = [&](const catenae::packet& p, std::size_t frame) {
                heard.emplace_back(call, frame, p.words[0]);
                float level = 0.0f;
                if (level_of(p.words[0], p.words[1], level)) {
                    catenae::apply_design<example::midi_level>(path, catenae::gain_design<float>{level, 96});
                }
            };
            EXPECT_EQ(catenae::play(path, *mem, silence, out, src, ticks, handle,
                                    catenae::control<example::midi_carrier, catenae::unit::frequency>(frequency),
                                    catenae::control<example::lfo_filter_t, catenae::unit::frequency>(cutoff)),
                      frames);
            late += src.late;
            ++call;
        }
    };

    /// A row and its twin given the same bytes, packets and calls, and the first call, if any,
    /// whose outputs were not the same bits.
    struct voice_pair {
        played_voice row;
        voice_ear    ear{&row, 0, {}, {}, {}};
        voice_twin   twin;
        long         first_difference = -1;
        bool         sounded          = false;

        void feed(const std::vector<std::uint8_t>& bytes, std::uint32_t ticks) {
            EXPECT_EQ(row.feed(bytes, ticks), CATENAE_C_OK);
            twin.feed(bytes, ticks);
        }

        void push(std::uint32_t word, std::uint32_t ticks) {
            EXPECT_EQ(row.push(word, ticks), CATENAE_C_OK);
            twin.push(catenae::packet{{word, 0u, 0u, 0u}}, ticks);
        }

        void call(std::size_t frames, std::uint32_t ticks) {
            std::vector<float> got;
            std::vector<float> want;
            const long         index = static_cast<long>(ear.call);
            EXPECT_EQ(silent_call(row, ear, frames, ticks, &got), CATENAE_C_OK) << index;
            twin.silent_call(frames, ticks, want);
            if (first_difference < 0 && std::memcmp(got.data(), want.data(), got.size() * sizeof(float)) != 0) {
                first_difference = index;
            }
            for (const float v : want) {
                sounded = sounded || std::fabs(v) > 0.0f;
            }
        }
    };

    // An init of a row that has been used resets every part of its state, and one whose spec is
    // refused resets none. The row is used until each part is away from rest: a note sounding, a
    // packet applied late, two dropped, three queued, an RPN selected with its value's first byte
    // held, a Note On two bytes in, six buffers published. An init with a denominator of 0 is
    // refused and the row goes on as its twin does, which was given no init. An init with another
    // clock then leaves the row a twin made fresh: both counts 0, the queued packets gone, a lone
    // data byte and a lone CC 38 making nothing, the new clock's latency and ticks, and the chain's
    // output from rest, bit for bit.
    //
    // @relation(CAT-CAPI-011, scope=function)
    TEST(capi, AnInitOfAPlayedEntryResetsEveryPartOfItsState) {
        const flushing_as_built flushing;
        voice_pair              v;
        // A counter of 1000 ticks a frame and calls of 64 frames, the latency.
        ASSERT_EQ(v.row.init(1000, 1, 64), CATENAE_C_OK);
        v.twin.start(1000, 1, 64);
        v.call(64, 0);
        v.feed({0x90, 0x39, 0x64}, 10000); // a Note On read at frame 10, due at frame 74
        for (std::uint32_t call = 1; call < 4; ++call) {
            v.call(64, call * 64000u);
        }
        v.push(0x20904050u, 20000); // read at frame 20 and pushed after frame 255: late
        v.call(64, 256000);
        EXPECT_EQ(v.row.late(), 1u);
        // 66 at frame 300, due at 364, into a queue of 64: two dropped, 64 waiting.
        for (std::uint32_t i = 0; i < 66; ++i) {
            v.push(0x20900050u | (i << 8), 300000);
        }
        EXPECT_EQ(v.row.dropped(), 2u);
        // RPN 0 selected and its value's first byte held, then a Note On's status and note.
        v.feed({0xB0, 0x65, 0x00, 0x64, 0x00, 0x06, 0x02, 0x90, 0x3C}, 300000);
        EXPECT_EQ(v.row.dropped(), 2u);

        // A spec that is refused: the row as it was.
        EXPECT_EQ(v.row.init(1000, 0, 64), CATENAE_C_INVALID_ARGUMENT);
        EXPECT_EQ(v.row.init(0, 1, 64), CATENAE_C_INVALID_ARGUMENT);
        EXPECT_EQ(v.row.init(1000, 1, 0), CATENAE_C_INVALID_ARGUMENT);
        EXPECT_EQ(v.row.late(), 1u);
        EXPECT_EQ(v.row.dropped(), 2u);
        v.feed({0x40}, 301000); // the Note On's velocity: a packet, into the full queue
        EXPECT_EQ(v.row.dropped(), 3u);
        v.feed({0xB0, 0x26, 0x05}, 301000); // CC 38: the RPN whole, a packet, into the full queue
        EXPECT_EQ(v.row.dropped(), 4u);
        v.call(64, 320000); // the 64 at frame 44, the clock's latency still 64
        ASSERT_EQ(v.ear.heard.size(), 66u);
        EXPECT_EQ(v.ear.heard[0], heard_packet(1u, 10u, translated_note(0x20903964u)));
        EXPECT_EQ(v.ear.heard[1], heard_packet(4u, 0u, translated_note(0x20904050u)));
        EXPECT_EQ(v.ear.heard[2], heard_packet(5u, 44u, translated_note(0x20900050u)));
        EXPECT_EQ(v.ear.heard[65], heard_packet(5u, 44u, translated_note(0x20903F50u)));
        EXPECT_EQ(v.ear.heard, v.twin.heard);
        EXPECT_EQ(v.row.late(), 1u);
        EXPECT_EQ(v.twin.late, 1u);
        EXPECT_EQ(v.twin.dropped(), 4u);
        EXPECT_EQ(v.first_difference, -1);
        EXPECT_TRUE(v.sounded);

        // Away from rest again: three queued, due at frame 464, and a Note On two bytes in.
        for (std::uint32_t i = 0; i < 3; ++i) {
            v.push(0x20903050u | (i << 8), 400000);
        }
        v.feed({0x90, 0x3C}, 400000);

        // An init with a counter of one tick a frame and a latency of 32: the row a twin made fresh.
        ASSERT_EQ(v.row.init(1, 1, 32), CATENAE_C_OK);
        v.twin.start(1, 1, 32);
        const std::size_t before = v.ear.heard.size();
        EXPECT_EQ(v.row.late(), 0u);
        EXPECT_EQ(v.row.dropped(), 0u);
        {
            // The new clock's latency: a call of 64 frames is above it.
            voice_ear none{&v.row, 0, {}, {}, {}};
            EXPECT_EQ(silent_call(v.row, none, 64, 0), CATENAE_C_CALL_ABOVE_LATENCY);
            EXPECT_TRUE(none.heard.empty());
        }
        v.feed({0x40}, 3);             // a data byte with no status before it: nothing
        v.feed({0xB0, 0x26, 0x07}, 3); // CC 38 with no parameter selected: nothing
        v.feed({0x90, 0x45, 0x70}, 5); // a Note On before any buffer: stamped 0, due at frame 32
        for (std::uint32_t call = 0; call < 20; ++call) {
            v.call(32, call * 32u); // past frame 464, where a queue left as it was would be heard
        }
        ASSERT_EQ(v.ear.heard.size(), before + 1u);
        EXPECT_EQ(v.ear.heard.back(), heard_packet(7u, 0u, translated_note(0x20904570u)));
        EXPECT_EQ(v.ear.heard, v.twin.heard);
        EXPECT_EQ(v.row.late(), 0u);
        EXPECT_EQ(v.row.dropped(), 0u);
        EXPECT_EQ(v.first_difference, -1);
    }

    // The row's own checks, each a status and each leaving `written`, the handler and the clock
    // alone: storage that is absent, short, long where a configuration is exact, or misaligned, at
    // every function; a null buffer, count, handler, bytes or words; values that are not whole
    // frames; each control's pointer and count; the output's room; and last the clock's latency.
    // Where two faults meet, the earlier check's status is returned.
    //
    // @relation(CAT-CAPI-005, CAT-CAPI-011, scope=function)
    TEST(capi, APlayedEntrysWrongStorageAndBuffersAreEachAStatus) {
        const flushing_as_built flushing;
        played_voice            row;
        voice_ear               ear{&row, 0, {}, {}, {}};
        const auto&             l = row.m.l;
        void* const             c = row.c();
        void* const             s = row.s();
        void* const             w = row.w();
        ASSERT_EQ(row.init(1, 1, 64), CATENAE_C_OK);
        storage odd_c(l.configuration_size, l.configuration_align, true);
        storage odd_s(l.state_size, l.state_align, true);
        storage odd_w(l.workspace_size, l.workspace_align, true);
        ASSERT_GT(l.configuration_align, 1u);
        ASSERT_GT(l.state_align, 1u);
        ASSERT_GT(l.workspace_align, 1u);
        std::memcpy(odd_c.get(), c, l.configuration_size);

        const std::vector<float> in(2 * 66);
        const std::vector<float> frequency(66, 0.02f);
        const std::vector<float> cutoff(66, 0.1f);
        std::vector<float>       out(2 * 66);
        std::size_t              written = 99;
        std::size_t              frames  = 99;
        std::uint32_t            count   = 99;
        const std::uint8_t       note[3] = {0x90, 0x3C, 0x64};
        const std::uint32_t      word[4] = {0x20903C64u, 0u, 0u, 0u};

        // The storage, at each function: the configuration exactly its size, the state at least.
        const auto init = [&](const void* cp, std::size_t cn, void* sp, std::size_t sn) {
            return catenae_c_midi_voice_init(cp, cn, sp, sn, 1, 0, 64); // a spec refused, were it reached
        };
        const auto outputs = [&](const void* cp, std::size_t cn, void* sp, std::size_t sn) {
            return catenae_c_midi_voice_outputs_for(cp, cn, sp, sn, 64, &frames);
        };
        const auto process = [&](const void* cp, std::size_t cn, void* sp, std::size_t sn) {
            return catenae_c_midi_voice_process(cp, cn, sp, sn, w, l.workspace_size, in.data(), 128, out.data(), 128,
                                                &written, 0, &ear_handler, &ear, frequency.data(), 64, cutoff.data(),
                                                64);
        };
        const auto feed = [&](const void* cp, std::size_t cn, void* sp, std::size_t sn) {
            return catenae_c_midi_voice_feed(cp, cn, sp, sn, note, 3, 0);
        };
        const auto push = [&](const void* cp, std::size_t cn, void* sp, std::size_t sn) {
            return catenae_c_midi_voice_push(cp, cn, sp, sn, word, 0);
        };
        const auto storage_faults = [&](const char* name, const auto& entry) {
            EXPECT_EQ(entry(c, l.configuration_size - 1, s, l.state_size), CATENAE_C_WRONG_SIZE) << name;
            EXPECT_EQ(entry(c, l.configuration_size + 64, s, l.state_size), CATENAE_C_WRONG_SIZE) << name;
            EXPECT_EQ(entry(odd_c.get(), l.configuration_size, s, l.state_size), CATENAE_C_MISALIGNED) << name;
            EXPECT_EQ(entry(c, l.configuration_size, s, l.state_size - 1), CATENAE_C_WRONG_SIZE) << name;
            EXPECT_EQ(entry(c, l.configuration_size, odd_s.get(), l.state_size), CATENAE_C_MISALIGNED) << name;
            EXPECT_EQ(entry(nullptr, l.configuration_size, s, l.state_size), CATENAE_C_NULL) << name;
            EXPECT_EQ(entry(c, l.configuration_size, nullptr, l.state_size), CATENAE_C_NULL) << name;
            // The configuration before the state.
            EXPECT_EQ(entry(nullptr, l.configuration_size, s, l.state_size - 1), CATENAE_C_NULL) << name;
        };
        storage_faults("init", init);
        storage_faults("outputs_for", outputs);
        storage_faults("process", process);
        storage_faults("feed", feed);
        storage_faults("push", push);
        for (const auto read : {&catenae_c_midi_voice_dropped, &catenae_c_midi_voice_late}) {
            EXPECT_EQ(read(s, l.state_size - 1, &count), CATENAE_C_WRONG_SIZE);
            EXPECT_EQ(read(odd_s.get(), l.state_size, &count), CATENAE_C_MISALIGNED);
            EXPECT_EQ(read(s, l.state_size, nullptr), CATENAE_C_NULL);
            EXPECT_EQ(read(nullptr, l.state_size, &count), CATENAE_C_NULL);
        }
        EXPECT_EQ(count, 99u);
        EXPECT_EQ(frames, 99u);
        // A producer's bytes absent with a count, and its words absent; no bytes are none to parse.
        EXPECT_EQ(catenae_c_midi_voice_feed(c, l.configuration_size, s, l.state_size, nullptr, 3, 0), CATENAE_C_NULL);
        EXPECT_EQ(catenae_c_midi_voice_feed(c, l.configuration_size, s, l.state_size, nullptr, 0, 0), CATENAE_C_OK);
        EXPECT_EQ(catenae_c_midi_voice_push(c, l.configuration_size, s, l.state_size, nullptr, 0), CATENAE_C_NULL);
        EXPECT_EQ(catenae_c_midi_voice_outputs_for(c, l.configuration_size, s, l.state_size, 64, nullptr),
                  CATENAE_C_NULL);

        // The call: its workspace, input, output, count, handler and two controls, each control a
        // pointer and its count.
        const auto call = [&](void* wp, std::size_t wsize, const float* xp, std::size_t xn, float* yp, std::size_t yn,
                              std::size_t* wr, catenae_c_handler h, const float* fp, std::size_t fn, const float* qp,
                              std::size_t qn) {
            return catenae_c_midi_voice_process(c, l.configuration_size, s, l.state_size, wp, wsize, xp, xn, yp, yn, wr,
                                                0, h, &ear, fp, fn, qp, qn);
        };
        const float* const x  = in.data();
        float* const       y  = out.data();
        const float* const f  = frequency.data();
        const float* const q  = cutoff.data();
        const std::size_t  wn = l.workspace_size;
        // The workspace, after the configuration and the state and before the buffers.
        EXPECT_EQ(call(w, wn - 1, x, 128, y, 128, &written, &ear_handler, f, 64, q, 64), CATENAE_C_WRONG_SIZE);
        EXPECT_EQ(call(odd_w.get(), wn, x, 128, y, 128, &written, &ear_handler, f, 64, q, 64), CATENAE_C_MISALIGNED);
        EXPECT_EQ(call(nullptr, wn, x, 128, y, 128, &written, &ear_handler, f, 64, q, 64), CATENAE_C_NULL);
        EXPECT_EQ(call(w, wn - 1, nullptr, 127, y, 128, &written, &ear_handler, f, 64, q, 64), CATENAE_C_WRONG_SIZE);
        // A wrong configuration or state is named before a wrong workspace, whichever fault each has.
        const auto stored = [&](const void* cp, std::size_t cn, void* sp, std::size_t sn, void* wp, std::size_t wsize) {
            return catenae_c_midi_voice_process(cp, cn, sp, sn, wp, wsize, x, 128, y, 128, &written, 0, &ear_handler,
                                                &ear, f, 64, q, 64);
        };
        EXPECT_EQ(stored(nullptr, l.configuration_size, s, l.state_size, w, wn - 1), CATENAE_C_NULL);
        EXPECT_EQ(stored(c, l.configuration_size - 1, s, l.state_size, nullptr, wn), CATENAE_C_WRONG_SIZE);
        EXPECT_EQ(stored(c, l.configuration_size, s, l.state_size - 1, nullptr, wn), CATENAE_C_WRONG_SIZE);
        EXPECT_EQ(stored(c, l.configuration_size, nullptr, l.state_size, w, wn - 1), CATENAE_C_NULL);
        // A null buffer with values, a null count and a null handler, before the frames are counted.
        EXPECT_EQ(call(w, wn, nullptr, 127, y, 128, &written, &ear_handler, f, 64, q, 64), CATENAE_C_NULL);
        EXPECT_EQ(call(w, wn, x, 127, nullptr, 128, &written, &ear_handler, f, 64, q, 64), CATENAE_C_NULL);
        EXPECT_EQ(call(w, wn, x, 127, y, 128, nullptr, &ear_handler, f, 64, q, 64), CATENAE_C_NULL);
        EXPECT_EQ(call(w, wn, nullptr, 128, y, 128, &written, &ear_handler, f, 64, q, 64), CATENAE_C_NULL);
        EXPECT_EQ(call(w, wn, x, 128, nullptr, 128, &written, &ear_handler, f, 64, q, 64), CATENAE_C_NULL);
        EXPECT_EQ(call(w, wn, x, 128, y, 128, nullptr, &ear_handler, f, 64, q, 64), CATENAE_C_NULL);
        EXPECT_EQ(call(w, wn, x, 128, y, 128, &written, nullptr, f, 64, q, 64), CATENAE_C_NULL);
        EXPECT_EQ(call(w, wn, x, 127, y, 128, &written, nullptr, f, 64, q, 64), CATENAE_C_NULL);
        EXPECT_EQ(call(w, wn, x, 130, y, 130, &written, nullptr, f, 65, q, 65), CATENAE_C_NULL);
        // Values that are not whole frames, before the controls: 127 values are 63 frames and one
        // value, whatever the controls' counts.
        EXPECT_EQ(call(w, wn, x, 127, y, 128, &written, &ear_handler, f, 64, q, 64), CATENAE_C_NOT_WHOLE_FRAMES);
        EXPECT_EQ(call(w, wn, x, 127, y, 128, &written, &ear_handler, f, 63, q, 63), CATENAE_C_NOT_WHOLE_FRAMES);
        EXPECT_EQ(call(w, wn, x, 131, y, 132, &written, &ear_handler, f, 65, q, 65), CATENAE_C_NOT_WHOLE_FRAMES);
        // Each control, the first before the second, a null pointer before its count, and both
        // before the output's room.
        EXPECT_EQ(call(w, wn, x, 128, y, 126, &written, &ear_handler, f, 63, q, 64), CATENAE_C_CONTROL_LENGTH);
        EXPECT_EQ(call(w, wn, x, 128, y, 126, &written, &ear_handler, f, 64, q, 63), CATENAE_C_CONTROL_LENGTH);
        EXPECT_EQ(call(w, wn, x, 128, y, 128, &written, &ear_handler, f, 63, q, 64), CATENAE_C_CONTROL_LENGTH);
        EXPECT_EQ(call(w, wn, x, 128, y, 128, &written, &ear_handler, f, 65, q, 64), CATENAE_C_CONTROL_LENGTH);
        EXPECT_EQ(call(w, wn, x, 128, y, 128, &written, &ear_handler, f, 64, q, 63), CATENAE_C_CONTROL_LENGTH);
        EXPECT_EQ(call(w, wn, x, 128, y, 128, &written, &ear_handler, f, 64, q, 65), CATENAE_C_CONTROL_LENGTH);
        EXPECT_EQ(call(w, wn, x, 128, y, 128, &written, &ear_handler, nullptr, 64, q, 64), CATENAE_C_NULL);
        EXPECT_EQ(call(w, wn, x, 128, y, 128, &written, &ear_handler, f, 64, nullptr, 64), CATENAE_C_NULL);
        EXPECT_EQ(call(w, wn, x, 128, y, 128, &written, &ear_handler, nullptr, 0, q, 64), CATENAE_C_CONTROL_LENGTH);
        EXPECT_EQ(call(w, wn, x, 128, y, 128, &written, &ear_handler, f, 63, nullptr, 64), CATENAE_C_CONTROL_LENGTH);
        // The output's room, before the latency.
        EXPECT_EQ(call(w, wn, x, 130, y, 128, &written, &ear_handler, f, 65, q, 65), CATENAE_C_OUTPUT_TOO_SMALL);
        EXPECT_EQ(call(w, wn, x, 128, y, 126, &written, &ear_handler, f, 64, q, 64), CATENAE_C_OUTPUT_TOO_SMALL);
        EXPECT_EQ(call(w, wn, x, 128, nullptr, 0, &written, &ear_handler, f, 64, q, 64), CATENAE_C_OUTPUT_TOO_SMALL);
        // The latency, 64 frames, last: 65 frames with everything else right, and with a control
        // of the latency's count, which is the control's fault.
        EXPECT_EQ(call(w, wn, x, 130, y, 130, &written, &ear_handler, f, 65, q, 65), CATENAE_C_CALL_ABOVE_LATENCY);
        EXPECT_EQ(call(w, wn, x, 132, y, 132, &written, &ear_handler, f, 66, q, 66), CATENAE_C_CALL_ABOVE_LATENCY);
        EXPECT_EQ(call(w, wn, x, 130, y, 130, &written, &ear_handler, f, 64, q, 65), CATENAE_C_CONTROL_LENGTH);
        EXPECT_EQ(call(w, wn, x, 130, y, 130, &written, &ear_handler, f, 65, q, 64), CATENAE_C_CONTROL_LENGTH);
        EXPECT_EQ(written, 99u);
        EXPECT_TRUE(ear.heard.empty());

        // No call above published a buffer or took a packet: a packet read at 7 is stamped 0, as
        // before any buffer, and falls due at frame 64, the second call's first.
        EXPECT_EQ(row.dropped(), 0u);
        ASSERT_EQ(row.push(0x20903C64u, 7), CATENAE_C_OK);
        // A call of no frames takes no buffers, and one of the latency's frames is not above it.
        EXPECT_EQ(call(w, wn, nullptr, 0, nullptr, 0, &written, &ear_handler, nullptr, 0, nullptr, 0), CATENAE_C_OK);
        EXPECT_EQ(written, 0u);
        written = 99;
        EXPECT_EQ(call(w, wn, x, 128, y, 128, &written, &ear_handler, f, 64, q, 64), CATENAE_C_OK);
        EXPECT_EQ(written, 128u);
        EXPECT_TRUE(ear.heard.empty());
        ear.call = 1;
        EXPECT_EQ(catenae_c_midi_voice_process(c, l.configuration_size, s, l.state_size, w, wn, x, 128, y, 128,
                                               &written, 64, &ear_handler, &ear, f, 64, q, 64),
                  CATENAE_C_OK);
        const std::vector<heard_packet> want{heard_packet(1u, 0u, translated_note(0x20903C64u))};
        EXPECT_EQ(ear.heard, want);
        EXPECT_EQ(row.late(), 0u);
    }

    /// What a handler that writes the controls holds between packets, and the call's controls: the
    /// carrier's frequency from the note and the bend, the cutoff from controller 74, each a
    /// fraction of Nyquist made with no rounding that could differ between two callers.
    struct written_controls {
        float                 note   = 0.01f;
        float                 bend   = 0.0f;
        float                 bright = 0.05f;
        std::array<float, 64> frequency{};
        std::array<float, 64> cutoff{};

        /// The controls from `frame` to the call's end, from what is held.
        void from(std::size_t frame) noexcept {
            for (std::size_t i = frame; i < frequency.size(); ++i) {
                frequency[i] = note + bend;
                cutoff[i]    = bright;
            }
        }

        /// A MIDI 2.0 channel voice message's part in what is held.
        void hold(std::uint32_t w0, std::uint32_t w1) noexcept {
            if ((w0 >> 28) != 4u) {
                return;
            }
            const std::uint32_t status = (w0 >> 20) & 0xFu;
            const std::uint32_t index  = (w0 >> 8) & 0x7Fu;
            const float         value  = static_cast<float>(w1 >> 8) * (1.0f / 16777216.0f); // on [0, 1), exact
            if (status == 0x9u) {
                note = 0.004f + static_cast<float>(index) * (1.0f / 4096.0f);
            }
            else if (status == 0xEu) {
                bend = (value - 0.5f) * (1.0f / 256.0f);
            }
            else if (status == 0xBu && index == 74u) {
                bright = 0.005f + value * 0.25f;
            }
        }
    };

    /// A row's handler that writes the controls: the configuration whose level a note sets, what is
    /// held, the controls the call was given, and each packet's first word and frame.
    struct writing_ear {
        void*                                              configuration = nullptr;
        std::size_t                                        size          = 0;
        written_controls                                   held;
        std::vector<std::pair<std::uint32_t, std::size_t>> heard;
    };

    void writing_handler(void* user, const std::uint32_t words[4], std::size_t frame) {
        auto* ear = static_cast<writing_ear*>(user);
        ear->heard.emplace_back(words[0], frame);
        float level = 0.0f;
        if (level_of(words[0], words[1], level)) {
            static_cast<void>(catenae_c_midi_voice_set_level(ear->configuration, ear->size, level));
        }
        ear->held.hold(words[0], words[1]);
        ear->held.from(frame);
    }

    // A handler may write a control's values from its frame on, and the chain reads what it wrote:
    // the row reads each control as the chain reaches it, not as the call enters. The example's
    // phrase is played through the row with a C handler that sets the level and writes both
    // controls from each packet's frame to the call's end, and by `play` in C++ with a handler that
    // does the same over arrays of its own: the same packets at the same frames and the same
    // output, bit for bit, in every call, with packets at a call's first frame and inside calls.
    //
    // @relation(CAT-CAPI-006, CAT-CAPI-011, scope=function)
    TEST(capi, APlayedEntrysHandlerWritesAControlFromItsFrameOn) {
        const flushing_as_built flushing;
        played_voice            row;
        ASSERT_EQ(row.init(1000, 1, 64), CATENAE_C_OK);
        writing_ear ear{row.c(), row.csize(), {}, {}};
        voice_twin  twin;
        twin.start(1000, 1, 64);
        written_controls                                   twin_held;
        std::vector<std::pair<std::uint32_t, std::size_t>> twin_heard;
        const auto                                         handle = [&](const catenae::packet& p, std::size_t frame) {
            twin_heard.emplace_back(p.words[0], frame);
            float level = 0.0f;
            if (level_of(p.words[0], p.words[1], level)) {
                catenae::apply_design<example::midi_level>(twin.path, catenae::gain_design<float>{level, 96});
            }
            twin_held.hold(p.words[0], p.words[1]);
            twin_held.from(frame);
        };
        const std::vector<float> silence(2 * 64);
        std::size_t              next             = 0;
        long                     first_difference = -1;
        std::size_t              sounding_changes = 0; // calls in which a control changed inside the call, sounding
        for (std::uint32_t call = 0; call < 940; ++call) {
            const std::uint32_t first = call * 64u;
            while (next < example::midi_phrase.size() && example::midi_phrase[next].frame < first) {
                const example::midi_byte& b = example::midi_phrase[next++];
                ASSERT_EQ(row.feed({b.value}, b.frame * 1000u), CATENAE_C_OK);
                twin.feed({b.value}, b.frame * 1000u);
            }
            ear.held.from(0);
            twin_held.from(0);
            std::vector<float> got(2 * 64);
            std::vector<float> want(2 * 64);
            std::size_t        written = 0;
            ASSERT_EQ(row.process(silence.data(), silence.size(), got.data(), got.size(), &written, first * 1000u,
                                  &writing_handler, &ear, ear.held.frequency.data(), 64, ear.held.cutoff.data(), 64),
                      CATENAE_C_OK)
                << call;
            ASSERT_EQ(written, got.size()) << call;
            catenae::sources<64> src{&twin.clock, &twin.clock_state, {&twin.queue}, 0u};
            ASSERT_EQ(catenae::play(twin.path, *twin.mem, silence, want, src, first * 1000u, handle,
                                    catenae::control<example::midi_carrier, catenae::unit::frequency>(
                                        catenae::span<const float>(twin_held.frequency)),
                                    catenae::control<example::lfo_filter_t, catenae::unit::frequency>(
                                        catenae::span<const float>(twin_held.cutoff))),
                      64u);
            EXPECT_EQ(src.late, 0u) << call;
            if (first_difference < 0 && std::memcmp(got.data(), want.data(), got.size() * sizeof(float)) != 0) {
                first_difference = static_cast<long>(call);
            }
            const bool changed = std::fabs(twin_held.frequency.front() - twin_held.frequency.back()) > 0.0f
                                 || std::fabs(twin_held.cutoff.front() - twin_held.cutoff.back()) > 0.0f;
            const bool sounds = std::any_of(want.begin(), want.end(), [](float v) { return std::fabs(v) > 0.0f; });
            sounding_changes += changed && sounds ? 1u : 0u;
        }
        EXPECT_EQ(first_difference, -1);
        EXPECT_EQ(ear.heard, twin_heard);
        EXPECT_EQ(ear.heard.size(), 22u); // the phrase's messages
        // Of the 22, the two whose last byte's frame is a multiple of 64 (2432 and 36032) fall on a
        // call's first frame, and 20 inside a call.
        EXPECT_EQ(std::count_if(ear.heard.begin(), ear.heard.end(), [](const auto& h) { return h.second == 0u; }), 2);
        EXPECT_EQ(std::count_if(ear.heard.begin(), ear.heard.end(), [](const auto& h) { return h.second != 0u; }), 20);
        EXPECT_GE(sounding_changes, 10u);
        EXPECT_EQ(std::memcmp(ear.held.frequency.data(), twin_held.frequency.data(), sizeof twin_held.frequency), 0);
        EXPECT_EQ(std::memcmp(ear.held.cutoff.data(), twin_held.cutoff.data(), sizeof twin_held.cutoff), 0);
        EXPECT_EQ(row.late(), 0u);
        EXPECT_EQ(row.dropped(), 0u);
    }

    // @relation(CAT-CAPI-006, scope=function)
    TEST(capi, AnEntryIsItsChainBitForBit) {
        strip_memory m;
        const auto&  l = m.l;
        ASSERT_EQ(catenae_c_strip_configuration_copy(m.configuration.get(), l.configuration_size), CATENAE_C_OK);
        ASSERT_EQ(catenae_c_strip_set_level(m.configuration.get(), l.configuration_size, 0.25f), CATENAE_C_OK);
        ASSERT_EQ(catenae_c_strip_init(m.configuration.get(), l.configuration_size, m.state.get(), l.state_size),
                  CATENAE_C_OK);
        auto chain = example::channel_strip;
        chain.stage<0>().set_design(chain.stage<0>().design().with_level(0.25f));
        static catenae::memory_of<example::channel_strip_t> s_memory{};
        chain.reset(s_memory.state);
        std::uint32_t seed = 7;
        for (int call = 0; call < 40; ++call) {
            std::array<float, 2 * 64> in{};
            for (float& v : in) {
                seed = seed * 1664525u + 1013904223u;
                v    = static_cast<float>(seed >> 8) / 16777216.0f - 0.5f;
            }
            std::array<float, 2 * 64> via_c{};
            std::array<float, 2 * 64> direct{};
            std::size_t               written = 0;
            ASSERT_EQ(catenae_c_strip_process(m.configuration.get(), l.configuration_size, m.state.get(), l.state_size,
                                              m.workspace.get(), l.workspace_size, in.data(), in.size(), via_c.data(),
                                              via_c.size(), &written),
                      CATENAE_C_OK);
            ASSERT_EQ(written, via_c.size());
            chain.process(s_memory, in, direct);
            ASSERT_EQ(std::memcmp(via_c.data(), direct.data(), sizeof via_c), 0) << call;
        }
    }

    // @relation(CAT-CAPI-006, scope=function)
    TEST(capi, AJunctionEntryIsItsJunctionBitForBit) {
        // The converter of examples/two_clocks.cpp, pushed 48 frames and pulled 64 at two clocks
        // 200 ppm apart, through the C ABI and directly: the same frames, and its readers its report.
        using converter_t = catenae::async<float, 2, 1024, 128, 48>;
        catenae_c_layout l{};
        catenae_c_converter_layout(&l);
        storage c(l.configuration_size, l.configuration_align);
        storage s(l.state_size, l.state_align);
        ASSERT_EQ(catenae_c_converter_configuration_copy(c.get(), l.configuration_size), CATENAE_C_OK);
        ASSERT_EQ(catenae_c_converter_init(c.get(), l.configuration_size, s.get(), l.state_size), CATENAE_C_OK);
        constexpr converter_t direct{};
        auto                  st = std::make_unique<catenae::state_of<converter_t>>();
        direct.reset(*st);
        std::array<float, 2 * 48> in{};
        std::array<float, 2 * 64> via_c{};
        std::array<float, 2 * 64> out{};
        std::uint32_t             seed  = 11;
        double                    t_in  = 0.0;
        double                    t_out = 0.0;
        std::size_t               n     = 0;
        while (t_out < 4.0) {
            if (t_in <= t_out) {
                for (float& v : in) {
                    seed = seed * 1664525u + 1013904223u;
                    v    = static_cast<float>(seed >> 8) / 16777216.0f - 0.5f;
                }
                ASSERT_EQ(catenae_c_converter_push(c.get(), l.configuration_size, s.get(), l.state_size, in.data(),
                                                   in.size(), &n),
                          CATENAE_C_OK);
                ASSERT_EQ(n, direct.push(*st, in) * 2);
                t_in += 48.0 / (48000.0 * (1.0 + 200e-6));
                continue;
            }
            ASSERT_EQ(catenae_c_converter_pull(c.get(), l.configuration_size, s.get(), l.state_size, via_c.data(),
                                               via_c.size(), &n),
                      CATENAE_C_OK);
            ASSERT_EQ(n, direct.pull(*st, out) * 2);
            ASSERT_EQ(std::memcmp(via_c.data(), out.data(), sizeof out), 0) << t_out;
            t_out += 64.0 / 48000.0;
        }
        const catenae::async_report  r = direct.report(*st);
        std::array<std::uint32_t, 4> events{};
        std::array<float, 2>         estimate{};
        ASSERT_EQ(catenae_c_converter_events(c.get(), l.configuration_size, s.get(), l.state_size, events.data(), 4),
                  CATENAE_C_OK);
        ASSERT_EQ(
            catenae_c_converter_estimate(c.get(), l.configuration_size, s.get(), l.state_size, estimate.data(), 2),
            CATENAE_C_OK);
        EXPECT_EQ(events[0], static_cast<std::uint32_t>(r.phase));
        EXPECT_NE(events[0], static_cast<std::uint32_t>(catenae::async_phase::filling));
        EXPECT_EQ(events[1] + events[2] + events[3], 0u);
        EXPECT_EQ(std::memcmp(&estimate[0], &r.ppm, sizeof(float)), 0);
        EXPECT_EQ(std::memcmp(&estimate[1], &r.fill_frames, sizeof(float)), 0);
    }

    // @relation(CAT-CAPI-007, scope=function)
    TEST(capi, AMakerReturnsTheDesignsReasonAndKeepsTheConfiguration) {
        catenae_c_layout l{};
        catenae_c_lowpass_layout(&l);
        storage c(l.configuration_size, l.configuration_align);
        ASSERT_EQ(catenae_c_lowpass_configuration_copy(c.get(), l.configuration_size), CATENAE_C_OK);
        std::vector<unsigned char> before(l.configuration_size);
        std::memcpy(before.data(), c.get(), before.size());
        EXPECT_EQ(catenae_c_lowpass_make(c.get(), l.configuration_size, 0.75), CATENAE_C_OUT_OF_RANGE);
        EXPECT_EQ(catenae_c_lowpass_make(c.get(), l.configuration_size, std::numeric_limits<double>::quiet_NaN()),
                  CATENAE_C_INVALID_ARGUMENT);
        EXPECT_EQ(std::memcmp(before.data(), c.get(), before.size()), 0);
        // The shipped design is the cutoff 0.1's (examples/lowpass_table.h); another is made in place.
        EXPECT_EQ(catenae_c_lowpass_make(c.get(), l.configuration_size - 1, 0.2), CATENAE_C_WRONG_SIZE);
        EXPECT_EQ(catenae_c_lowpass_make(c.get(), l.configuration_size, 0.2), CATENAE_C_OK);
        EXPECT_NE(std::memcmp(before.data(), c.get(), before.size()), 0);
    }

    // @relation(CAT-CAPI-006, CAT-CAPI-007, scope=function)
    TEST(capi, AStateVariableFilterMadeFromNumbersIsItsStageAndRampsToTheNext) {
        // The thread flushes subnormals as the build states, as a host's audio thread does: the
        // filter checks it at the audit level.
        const flushing_as_built flushing;
        catenae_c_layout        l{};
        catenae_c_svf_float_layout(&l);
        storage c(l.configuration_size, l.configuration_align);
        storage s(l.state_size, l.state_align);
        storage w(l.workspace_size, l.workspace_align);
        ASSERT_EQ(catenae_c_svf_float_configuration_copy(c.get(), l.configuration_size), CATENAE_C_OK);
        std::vector<unsigned char> before(l.configuration_size);
        std::memcpy(before.data(), c.get(), before.size());
        // A response past the last and a frequency that is no frequency are refused and change nothing.
        EXPECT_EQ(catenae_c_svf_float_make(c.get(), l.configuration_size, 10, 0.01, 0.7071, 0.0, 0.0, 0),
                  CATENAE_C_INVALID_ARGUMENT);
        EXPECT_NE(catenae_c_svf_float_make(c.get(), l.configuration_size, 0, std::numeric_limits<double>::quiet_NaN(),
                                           0.7071, 0.0, 0.0, 0),
                  CATENAE_C_OK);
        EXPECT_EQ(std::memcmp(before.data(), c.get(), before.size()), 0);
        // A low-pass, then a high-pass made over the same configuration while the state runs on: the
        // filter ramps to it, as the stage given the second design does.
        const auto first = catenae::svf_spec<float>{}
                               .with_response(catenae::svf_response::lowpass)
                               .with_frequency(0.01f)
                               .with_q(0.7071f)
                               .with_ramp_frames(256);
        const auto second = first.with_response(catenae::svf_response::highpass).with_frequency(0.05f);
        ASSERT_EQ(catenae_c_svf_float_make(c.get(), l.configuration_size, 0, 0.01, 0.7071, 0.0, 0.0, 256),
                  CATENAE_C_OK);
        ASSERT_EQ(catenae_c_svf_float_init(c.get(), l.configuration_size, s.get(), l.state_size), CATENAE_C_OK);
        const auto made_first  = catenae::svf<float, 1>::from_spec(first);
        const auto made_second = catenae::svf<float, 1>::from_spec(second);
        ASSERT_TRUE(made_first && made_second);
        auto chain    = catenae::chain(*made_first);
        using chain_t = decltype(chain);
        static catenae::memory_of<chain_t> s_memory{};
        chain.reset(s_memory.state);
        std::uint32_t seed = 13;
        for (int call = 0; call < 40; ++call) {
            if (call == 20) {
                ASSERT_EQ(catenae_c_svf_float_make(c.get(), l.configuration_size, 1, 0.05, 0.7071, 0.0, 0.0, 256),
                          CATENAE_C_OK);
                catenae::apply_design<0>(chain, made_second->design());
            }
            std::array<float, 64> in{};
            for (float& v : in) {
                seed = seed * 1664525u + 1013904223u;
                v    = 0.25f * (static_cast<float>(seed >> 8) / 16777216.0f - 0.5f);
            }
            std::array<float, 64> via_c{};
            std::array<float, 64> direct{};
            std::size_t           written = 0;
            ASSERT_EQ(catenae_c_svf_float_process(c.get(), l.configuration_size, s.get(), l.state_size, w.get(),
                                                  l.workspace_size, in.data(), in.size(), via_c.data(), via_c.size(),
                                                  &written),
                      CATENAE_C_OK);
            ASSERT_EQ(written, via_c.size());
            chain.process(s_memory, in, direct);
            ASSERT_EQ(std::memcmp(via_c.data(), direct.data(), sizeof via_c), 0) << call;
            std::array<float, 5> row{};
            ASSERT_EQ(
                catenae_c_svf_float_row(c.get(), l.configuration_size, s.get(), l.state_size, row.data(), row.size()),
                CATENAE_C_OK);
            const auto& goal = chain_t::stage_state<0>(s_memory.state).goal[0];
            ASSERT_EQ(std::memcmp(row.data(), goal.data(), sizeof row), 0) << call;
        }
    }

    // @relation(CAT-CAPI-006, CAT-CAPI-007, scope=function)
    TEST(capi, ASourceMadeFromNumbersIsTheExamplesAndReadsItsClip) {
        catenae_c_layout l{};
        catenae_c_pink_source_layout(&l);
        storage c(l.configuration_size, l.configuration_align);
        storage s(l.state_size, l.state_align);
        storage w(l.workspace_size, l.workspace_align);
        ASSERT_EQ(catenae_c_pink_source_configuration_copy(c.get(), l.configuration_size), CATENAE_C_OK);
        std::vector<unsigned char> before(l.configuration_size);
        std::memcpy(before.data(), c.get(), before.size());
        // A crest factor below 3 dB and an RMS that is no level are refused and change nothing.
        EXPECT_EQ(catenae_c_pink_source_make(c.get(), l.configuration_size, 0.1, 2.0), CATENAE_C_OUT_OF_RANGE);
        EXPECT_EQ(catenae_c_pink_source_make(c.get(), l.configuration_size, 0.0, 6.0), CATENAE_C_INVALID_ARGUMENT);
        EXPECT_EQ(std::memcmp(before.data(), c.get(), before.size()), 0);
        // The example's source at 0.1 RMS and 6 dB, against the same chain made here.
        ASSERT_EQ(catenae_c_pink_source_make(c.get(), l.configuration_size, 0.1, 6.0), CATENAE_C_OK);
        ASSERT_EQ(catenae_c_pink_source_init(c.get(), l.configuration_size, s.get(), l.state_size), CATENAE_C_OK);
        const auto made = catenae::pink_noise_design<float>::from_spec(catenae::pink_noise_spec{0.1, 6.0});
        ASSERT_TRUE(made);
        std::remove_const_t<example::noise_source_t> source = example::noise_source;
        source.stage<example::noise>().generator().set_design(*made);
        static catenae::memory_of<example::noise_source_t> s_memory{};
        source.reset(s_memory.state);
        float peak = 0.0f;
        ASSERT_EQ(catenae_c_pink_source_peak(c.get(), l.configuration_size, s.get(), l.state_size, &peak, 1),
                  CATENAE_C_OK);
        const float clip = made->peak();
        EXPECT_EQ(std::memcmp(&peak, &clip, sizeof peak), 0);
        for (int call = 0; call < 50; ++call) {
            const std::array<float, 64 * 2> clock{}; // counted, never read
            std::array<float, 64 * 2>       via_c{};
            std::array<float, 64 * 2>       direct{};
            std::size_t                     written = 0;
            ASSERT_EQ(catenae_c_pink_source_process(c.get(), l.configuration_size, s.get(), l.state_size, w.get(),
                                                    l.workspace_size, clock.data(), clock.size(), via_c.data(),
                                                    via_c.size(), &written),
                      CATENAE_C_OK);
            ASSERT_EQ(written, via_c.size());
            source.process(s_memory, direct, direct);
            ASSERT_EQ(std::memcmp(via_c.data(), direct.data(), sizeof via_c), 0) << call;
        }
    }

    // @relation(CAT-CAPI-007, scope=function)
    TEST(capi, ADesignIsMadeIntoTheCallersTable) {
        catenae_c_layout        l{};
        catenae_c_design_layout d{};
        catenae_c_pair_128_layout(&l);
        catenae_c_pair_128_kaiser_layout(&d);
        storage c(l.configuration_size, l.configuration_align);
        storage table(d.table_size, d.table_align);
        storage odd_table(d.table_size, d.table_align, true);
        EXPECT_EQ(
            catenae_c_pair_128_kaiser(table.get(), d.table_size - 1, nullptr, 0, c.get(), l.configuration_size, 8.6),
            CATENAE_C_WRONG_SIZE);
        EXPECT_EQ(
            catenae_c_pair_128_kaiser(odd_table.get(), d.table_size, nullptr, 0, c.get(), l.configuration_size, 8.6),
            CATENAE_C_MISALIGNED);
        EXPECT_EQ(catenae_c_pair_128_kaiser(table.get(), d.table_size, nullptr, 0, c.get(), l.configuration_size, 60.0),
                  CATENAE_C_OUT_OF_RANGE);
        EXPECT_EQ(catenae_c_pair_128_kaiser(table.get(), d.table_size, nullptr, 0, c.get(), l.configuration_size, -1.0),
                  CATENAE_C_INVALID_ARGUMENT);
        EXPECT_EQ(catenae_c_pair_128_kaiser(table.get(), d.table_size, nullptr, 0, c.get(), l.configuration_size, 8.6),
                  CATENAE_C_OK);
        // Kaiser's w[0] is 1 / I0(beta) and its centre 1, in the caller's table.
        double i0   = 0.0;
        double term = 1.0;
        for (int k = 1; k < 60; ++k) {
            i0 += term * term;
            term *= 4.3 / k; // (beta / 2)^k / k!
        }
        const float* w = static_cast<const float*>(table.get());
        EXPECT_FLOAT_EQ(w[256], 1.0f);
        EXPECT_NEAR(w[0], 1.0 / i0, 1e-7);
    }

    // @relation(CAT-CAPI-008, scope=function)
    TEST(capi, AJunctionRefusesAPushOrPullPastItsLargest) {
        catenae_c_layout l{};
        catenae_c_region_feed_layout(&l);
        storage c(l.configuration_size, l.configuration_align);
        storage s(l.state_size, l.state_align);
        ASSERT_EQ(catenae_c_region_feed_configuration_copy(c.get(), l.configuration_size), CATENAE_C_OK);
        ASSERT_EQ(catenae_c_region_feed_init(c.get(), l.configuration_size, s.get(), l.state_size), CATENAE_C_OK);
        std::array<float, 65> in{};
        std::array<float, 65> out{};
        std::size_t           n = 0;
        EXPECT_EQ(catenae_c_region_feed_push(c.get(), l.configuration_size, s.get(), l.state_size, in.data(), 65, &n),
                  CATENAE_C_TOO_LONG);
        EXPECT_EQ(catenae_c_region_feed_pull(c.get(), l.configuration_size, s.get(), l.state_size, out.data(), 65, &n),
                  CATENAE_C_TOO_LONG);
        EXPECT_EQ(catenae_c_region_feed_push(c.get(), l.configuration_size, s.get(), l.state_size, in.data(), 64, &n),
                  CATENAE_C_OK);
        EXPECT_EQ(n, 64u);
    }

    /// An entry's configuration and state, kept for its readers once it has run.
    struct held_entry {
        catenae_c_layout         l{};
        std::unique_ptr<storage> configuration;
        std::unique_ptr<storage> state;
    };

    /// An entry's input: noise at a quarter of full scale in its format, or any byte of a wire
    /// format's.
    template <typename T>
    void fill(std::vector<T>& values, std::uint32_t& seed) {
        for (T& v : values) {
            seed                  = seed * 1664525u + 1013904223u;
            const std::uint32_t u = seed >> 8; // 24 bits
            if constexpr (std::is_floating_point<T>::value) {
                v = static_cast<T>(static_cast<double>(u) / 33554432.0 - 0.25);
            }
            else if constexpr (std::is_same<T, std::uint8_t>::value) {
                v = static_cast<T>(u & 0xffu);
            }
            else if constexpr (std::is_same<T, std::int16_t>::value) {
                v = static_cast<T>((static_cast<std::int32_t>(u >> 8) - 32768) / 4);
            }
            else {
                v = static_cast<T>((static_cast<std::int64_t>(u) - 8388608) * 64);
            }
        }
    }

    template <typename T>
    bool all_finite(const T* values, std::size_t count) {
        return std::all_of(values, values + count, [](T v) { return std::isfinite(static_cast<double>(v)); });
    }

    template <typename T>
    bool none_nan(const T* values, std::size_t count) {
        return std::none_of(values, values + count, [](T v) { return std::isnan(static_cast<double>(v)); });
    }

    template <typename In, typename Out>
    struct chain_entry {
        void (*layout)(catenae_c_layout*);
        catenae_c_status (*copy)(void*, std::size_t);
        catenae_c_status (*init)(const void*, std::size_t, void*, std::size_t);
        catenae_c_status (*outputs_for)(const void*, std::size_t, const void*, std::size_t, std::size_t, std::size_t*);
        catenae_c_status (*process)(const void*, std::size_t, void*, std::size_t, void*, std::size_t, const In*,
                                    std::size_t, Out*, std::size_t, std::size_t*);
    };

    /// A chain entry from the configuration it ships, in sixteen calls of 64 frames.
    template <typename In, std::size_t InValues, typename Out, std::size_t OutValues>
    void run_chain(const char* name, const chain_entry<In, Out>& e, held_entry& held) {
        SCOPED_TRACE(name);
        e.layout(&held.l);
        const catenae_c_layout& l = held.l;
        held.configuration        = std::make_unique<storage>(l.configuration_size, l.configuration_align);
        held.state                = std::make_unique<storage>(l.state_size, l.state_align);
        storage workspace(l.workspace_size, l.workspace_align);
        void*   c = held.configuration->get();
        void*   s = held.state->get();
        ASSERT_EQ(e.copy(c, l.configuration_size), CATENAE_C_OK);
        ASSERT_EQ(e.init(c, l.configuration_size, s, l.state_size), CATENAE_C_OK);
        std::uint32_t   seed = 3;
        std::vector<In> in(64 * InValues);
        for (int call = 0; call < 16; ++call) {
            fill(in, seed);
            std::size_t frames = 0;
            ASSERT_EQ(e.outputs_for(c, l.configuration_size, s, l.state_size, 64, &frames), CATENAE_C_OK) << call;
            std::vector<Out> out(frames * OutValues);
            std::size_t      written = 0;
            ASSERT_EQ(e.process(c, l.configuration_size, s, l.state_size, workspace.get(), l.workspace_size, in.data(),
                                in.size(), out.data(), out.size(), &written),
                      CATENAE_C_OK)
                << call;
            ASSERT_EQ(written, out.size()) << call;
            ASSERT_TRUE(all_finite(out.data(), out.size())) << call;
        }
    }

    /// Each control of a controlled process, a pointer and its count, filled for `frames` frames,
    /// then the process called with them after its own arguments.
    template <typename... Rest>
    struct control_values;

    template <>
    struct control_values<> {
        template <typename Fn, typename... Args>
        static catenae_c_status apply(std::size_t, std::uint32_t&, Fn&& fn, Args... args) {
            return fn(args...);
        }
    };

    template <typename V, typename... Rest>
    struct control_values<const V*, std::size_t, Rest...> {
        template <typename Fn, typename... Args>
        static catenae_c_status apply(std::size_t frames, std::uint32_t& seed, Fn&& fn, Args... args) {
            std::vector<V> values(frames);
            fill(values, seed);
            const V* const at = values.data();
            return control_values<Rest...>::apply(frames, seed, fn, args..., at, values.size());
        }
    };

    /// A controlled entry's process as a chain entry's: its controls filled from a sequence of their own.
    template <std::size_t InValues, typename Sig, Sig F>
    struct with_controls;

    template <std::size_t InValues, typename In, typename Out, typename... Rest,
              catenae_c_status (*F)(const void*, std::size_t, void*, std::size_t, void*, std::size_t, const In*,
                                    std::size_t, Out*, std::size_t, std::size_t*, Rest...)>
    struct with_controls<InValues,
                         catenae_c_status (*)(const void*, std::size_t, void*, std::size_t, void*, std::size_t,
                                              const In*, std::size_t, Out*, std::size_t, std::size_t*, Rest...),
                         F> {
        static catenae_c_status call(const void* c, std::size_t cs, void* s, std::size_t ss, void* w, std::size_t ws,
                                     const In* in, std::size_t in_values, Out* out, std::size_t out_values,
                                     std::size_t* written) {
            std::uint32_t seed = 11;
            return control_values<Rest...>::apply(in_values / InValues, seed, F, c, cs, s, ss, w, ws, in, in_values,
                                                  out, out_values, written);
        }
    };

    /// A keyed entry's process as a chain entry's: its key filled for the call's frames times its
    /// values a frame, then its controls, each from a sequence of its own.
    template <std::size_t InValues, std::size_t KeyValues, typename Sig, Sig F>
    struct with_key;

    template <std::size_t InValues, std::size_t KeyValues, typename In, typename Out, typename K, typename... Rest,
              catenae_c_status (*F)(const void*, std::size_t, void*, std::size_t, void*, std::size_t, const In*,
                                    std::size_t, Out*, std::size_t, std::size_t*, const K*, std::size_t, Rest...)>
    struct with_key<InValues, KeyValues,
                    catenae_c_status (*)(const void*, std::size_t, void*, std::size_t, void*, std::size_t, const In*,
                                         std::size_t, Out*, std::size_t, std::size_t*, const K*, std::size_t, Rest...),
                    F> {
        static catenae_c_status call(const void* c, std::size_t cs, void* s, std::size_t ss, void* w, std::size_t ws,
                                     const In* in, std::size_t in_values, Out* out, std::size_t out_values,
                                     std::size_t* written) {
            std::uint32_t     seed   = 13;
            const std::size_t frames = in_values / InValues;
            std::vector<K>    key(frames * KeyValues);
            fill(key, seed);
            const K* const at = key.data();
            return control_values<Rest...>::apply(frames, seed, F, c, cs, s, ss, w, ws, in, in_values, out, out_values,
                                                  written, at, key.size());
        }
    };

    /// A backed entry's init as a plain one: each backing sized by the entry's _backing_sizes and
    /// filled with 99s, held for the rest of the run.
    template <typename Init, Init F, catenae_c_status (*Sizes)(const void*, std::size_t, std::size_t*, std::size_t)>
    struct with_backing;

    template <typename V, catenae_c_status (*F)(const void*, std::size_t, void*, std::size_t, V*, std::size_t),
              catenae_c_status (*Sizes)(const void*, std::size_t, std::size_t*, std::size_t)>
    struct with_backing<catenae_c_status (*)(const void*, std::size_t, void*, std::size_t, V*, std::size_t), F, Sizes> {
        static std::vector<V>& line() {
            static std::vector<V> held;
            return held;
        }

        static catenae_c_status init(const void* c, std::size_t cs, void* s, std::size_t ss) {
            std::size_t            n = 0;
            const catenae_c_status r = Sizes(c, cs, &n, 1);
            if (r != CATENAE_C_OK) {
                return r;
            }
            line().assign(n, V(99));
            return F(c, cs, s, ss, line().data(), line().size());
        }
    };

    /// A played entry's init as a plain one: a frame clock of one tick a frame, 64 frames behind.
    template <typename Init, Init F>
    struct with_clock;

    template <catenae_c_status (*F)(const void*, std::size_t, void*, std::size_t, std::uint32_t, std::uint32_t,
                                    std::uint32_t)>
    struct with_clock<catenae_c_status (*)(const void*, std::size_t, void*, std::size_t, std::uint32_t, std::uint32_t,
                                           std::uint32_t),
                      F> {
        static catenae_c_status init(const void* c, std::size_t cs, void* s, std::size_t ss) {
            return F(c, cs, s, ss, 1, 1, 64);
        }
    };

    /// A played entry's process as a chain entry's: the counter at the call's first frame, a
    /// handler that does nothing, and its controls filled from a sequence of their own.
    template <std::size_t InValues, typename Sig, Sig F>
    struct with_handler;

    template <std::size_t InValues, typename In, typename Out, typename... Rest,
              catenae_c_status (*F)(const void*, std::size_t, void*, std::size_t, void*, std::size_t, const In*,
                                    std::size_t, Out*, std::size_t, std::size_t*, std::uint32_t, catenae_c_handler,
                                    void*, Rest...)>
    struct with_handler<InValues,
                        catenae_c_status (*)(const void*, std::size_t, void*, std::size_t, void*, std::size_t,
                                             const In*, std::size_t, Out*, std::size_t, std::size_t*, std::uint32_t,
                                             catenae_c_handler, void*, Rest...),
                        F> {
        static void ignore(void*, const std::uint32_t*, std::size_t) {}

        static catenae_c_status call(const void* c, std::size_t cs, void* s, std::size_t ss, void* w, std::size_t ws,
                                     const In* in, std::size_t in_values, Out* out, std::size_t out_values,
                                     std::size_t* written) {
            static std::uint32_t ticks  = 0;
            std::uint32_t        seed   = 17;
            const std::size_t    frames = in_values / InValues;
            const std::uint32_t  at     = ticks;
            ticks += static_cast<std::uint32_t>(frames);
            return control_values<Rest...>::apply(frames, seed, F, c, cs, s, ss, w, ws, in, in_values, out, out_values,
                                                  written, at, &ignore, nullptr);
        }
    };

    template <typename V>
    struct junction_entry {
        void (*layout)(catenae_c_layout*);
        catenae_c_status (*copy)(void*, std::size_t);
        catenae_c_status (*init)(const void*, std::size_t, void*, std::size_t);
        catenae_c_status (*push)(const void*, std::size_t, void*, std::size_t, const V*, std::size_t, std::size_t*);
        catenae_c_status (*pull)(const void*, std::size_t, void*, std::size_t, V*, std::size_t, std::size_t*);
        catenae_c_status (*report)(const void*, std::size_t, const void*, std::size_t, void*, std::size_t);
    };

    /// A junction entry from the configuration it ships: 32 pushes and pulls of 16 frames, in turn.
    template <typename V, std::size_t Values>
    void run_junction(const char* name, const junction_entry<V>& e, held_entry& held) {
        SCOPED_TRACE(name);
        e.layout(&held.l);
        const catenae_c_layout& l = held.l;
        held.configuration        = std::make_unique<storage>(l.configuration_size, l.configuration_align);
        held.state                = std::make_unique<storage>(l.state_size, l.state_align);
        storage report(l.report_size, l.report_align);
        void*   c = held.configuration->get();
        void*   s = held.state->get();
        ASSERT_EQ(e.copy(c, l.configuration_size), CATENAE_C_OK);
        ASSERT_EQ(e.init(c, l.configuration_size, s, l.state_size), CATENAE_C_OK);
        std::uint32_t  seed = 5;
        std::vector<V> in(16 * Values);
        std::vector<V> out(16 * Values);
        for (int round = 0; round < 32; ++round) {
            fill(in, seed);
            std::size_t n = 0;
            ASSERT_EQ(e.push(c, l.configuration_size, s, l.state_size, in.data(), in.size(), &n), CATENAE_C_OK)
                << round;
            ASSERT_LE(n, in.size()) << round;
            ASSERT_EQ(e.pull(c, l.configuration_size, s, l.state_size, out.data(), out.size(), &n), CATENAE_C_OK)
                << round;
            ASSERT_LE(n, out.size()) << round;
            ASSERT_TRUE(all_finite(out.data(), out.size())) << round;
        }
        EXPECT_EQ(e.report(c, l.configuration_size, s, l.state_size, report.get(), l.report_size), CATENAE_C_OK);
    }

    // @relation(CAT-CAPI-006, scope=function)
    TEST(capi, EveryEntryRunsFromTheConfigurationItShips) {
        // Every row of the manifest, where the tests above take one entry of a kind: each chain in
        // sixteen calls of 64 frames, each writing exactly the values its outputs_for promised, a
        // floating-point output finite; each junction pushed and pulled; then each reader, none of
        // its values NaN (a loudness meter reads silence as minus infinity). The notebooks run every
        // entry too, on one host; this runs them wherever the battery runs. The thread flushes
        // subnormals as the build states, which a recursive stage checks at the audit level.
        const flushing_as_built           flushing;
        std::map<std::string, held_entry> held;
#define CATENAE_C_TEST_RUN_CHAIN(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap, walign,   \
                                 share)                                                                                \
    run_chain<in_type, in_vpf, out_type, out_vpf>(                                                                     \
        #name,                                                                                                         \
        chain_entry<in_type, out_type>{catenae_c_##name##_layout, catenae_c_##name##_configuration_copy,               \
                                       catenae_c_##name##_init, catenae_c_##name##_outputs_for,                        \
                                       catenae_c_##name##_process},                                                    \
        held[#name]);
#define CATENAE_C_TEST_RUN_JUNCTION(name, value_type, vpf, ccap, calign, scap, salign, rcap, ralign)                   \
    run_junction<value_type, vpf>(#name,                                                                               \
                                  junction_entry<value_type>{catenae_c_##name##_layout,                                \
                                                             catenae_c_##name##_configuration_copy,                    \
                                                             catenae_c_##name##_init, catenae_c_##name##_push,         \
                                                             catenae_c_##name##_pull, catenae_c_##name##_report},      \
                                  held[#name]);
#define CATENAE_C_TEST_COUNT(...) ++rows;
#define CATENAE_C_TEST_READ(name, reader, value_type, count)                                                           \
    {                                                                                                                  \
        const auto                    found = held.find(#name);                                                        \
        std::array<value_type, count> values{};                                                                        \
        if (found == held.end() || !found->second.configuration || !found->second.state) {                             \
            ADD_FAILURE() << #name "_" #reader " reads an entry that did not run";                                     \
        }                                                                                                              \
        else {                                                                                                         \
            const held_entry& e = found->second;                                                                       \
            EXPECT_EQ(catenae_c_##name##_##reader(e.configuration->get(), e.l.configuration_size, e.state->get(),      \
                                                  e.l.state_size, values.data(), count),                               \
                      CATENAE_C_OK)                                                                                    \
                << #name "_" #reader;                                                                                  \
            EXPECT_TRUE(none_nan(values.data(), values.size())) << #name "_" #reader;                                  \
        }                                                                                                              \
    }
#define CATENAE_C_TEST_RUN_CONTROLLED(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap,      \
                                      walign, share, controls, control_args)                                           \
    run_chain<in_type, in_vpf, out_type, out_vpf>(                                                                     \
        #name,                                                                                                         \
        chain_entry<in_type, out_type>{                                                                                \
            catenae_c_##name##_layout, catenae_c_##name##_configuration_copy, catenae_c_##name##_init,                 \
            catenae_c_##name##_outputs_for,                                                                            \
            with_controls<in_vpf, decltype(&catenae_c_##name##_process), &catenae_c_##name##_process>::call},          \
        held[#name]);
#define CATENAE_C_TEST_RUN_KEYED(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap, walign,   \
                                 share, key_type, key_vpf, inputs, input_args)                                         \
    run_chain<in_type, in_vpf, out_type, out_vpf>(                                                                     \
        #name,                                                                                                         \
        chain_entry<in_type, out_type>{                                                                                \
            catenae_c_##name##_layout, catenae_c_##name##_configuration_copy, catenae_c_##name##_init,                 \
            catenae_c_##name##_outputs_for,                                                                            \
            with_key<in_vpf, key_vpf, decltype(&catenae_c_##name##_process), &catenae_c_##name##_process>::call},      \
        held[#name]);
#define CATENAE_C_TEST_RUN_BACKED(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap, walign,  \
                                  share, backings, backing_args)                                                       \
    run_chain<in_type, in_vpf, out_type, out_vpf>(                                                                     \
        #name,                                                                                                         \
        chain_entry<in_type, out_type>{catenae_c_##name##_layout, catenae_c_##name##_configuration_copy,               \
                                       with_backing<decltype(&catenae_c_##name##_init), &catenae_c_##name##_init,      \
                                                    &catenae_c_##name##_backing_sizes>::init,                          \
                                       catenae_c_##name##_outputs_for, catenae_c_##name##_process},                    \
        held[#name]);
#define CATENAE_C_TEST_RUN_BACKED_CONTROLLED(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign,     \
                                             wcap, walign, share, backings, backing_args, controls, control_args)      \
    run_chain<in_type, in_vpf, out_type, out_vpf>(                                                                     \
        #name,                                                                                                         \
        chain_entry<in_type, out_type>{                                                                                \
            catenae_c_##name##_layout, catenae_c_##name##_configuration_copy,                                          \
            with_backing<decltype(&catenae_c_##name##_init), &catenae_c_##name##_init,                                 \
                         &catenae_c_##name##_backing_sizes>::init,                                                     \
            catenae_c_##name##_outputs_for,                                                                            \
            with_controls<in_vpf, decltype(&catenae_c_##name##_process), &catenae_c_##name##_process>::call},          \
        held[#name]);
#define CATENAE_C_TEST_RUN_PLAYED(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap, walign,  \
                                  share, capacity, controls, control_args)                                             \
    run_chain<in_type, in_vpf, out_type, out_vpf>(                                                                     \
        #name,                                                                                                         \
        chain_entry<in_type, out_type>{                                                                                \
            catenae_c_##name##_layout, catenae_c_##name##_configuration_copy,                                          \
            with_clock<decltype(&catenae_c_##name##_init), &catenae_c_##name##_init>::init,                            \
            catenae_c_##name##_outputs_for,                                                                            \
            with_handler<in_vpf, decltype(&catenae_c_##name##_process), &catenae_c_##name##_process>::call},           \
        held[#name]);
        CATENAE_C_MANIFEST(CATENAE_C_TEST_RUN_CHAIN, CATENAE_C_TEST_RUN_JUNCTION, CATENAE_C_SKIP, CATENAE_C_SKIP,
                           CATENAE_C_SKIP, CATENAE_C_SKIP, CATENAE_C_TEST_RUN_CONTROLLED, CATENAE_C_TEST_RUN_KEYED,
                           CATENAE_C_TEST_RUN_BACKED, CATENAE_C_TEST_RUN_BACKED_CONTROLLED, CATENAE_C_TEST_RUN_PLAYED,
                           CATENAE_C_SKIP)
        std::size_t rows = 0;
        CATENAE_C_MANIFEST(CATENAE_C_TEST_COUNT, CATENAE_C_TEST_COUNT, CATENAE_C_SKIP, CATENAE_C_SKIP, CATENAE_C_SKIP,
                           CATENAE_C_SKIP, CATENAE_C_TEST_COUNT, CATENAE_C_TEST_COUNT, CATENAE_C_TEST_COUNT,
                           CATENAE_C_TEST_COUNT, CATENAE_C_TEST_COUNT, CATENAE_C_SKIP)
        EXPECT_EQ(held.size(), rows); // each entry's name its own
        CATENAE_C_MANIFEST(CATENAE_C_SKIP, CATENAE_C_SKIP, CATENAE_C_SKIP, CATENAE_C_SKIP, CATENAE_C_SKIP,
                           CATENAE_C_TEST_READ, CATENAE_C_SKIP, CATENAE_C_SKIP, CATENAE_C_SKIP, CATENAE_C_SKIP,
                           CATENAE_C_SKIP, CATENAE_C_SKIP)
#undef CATENAE_C_TEST_RUN_PLAYED
#undef CATENAE_C_TEST_RUN_BACKED_CONTROLLED
#undef CATENAE_C_TEST_RUN_BACKED
#undef CATENAE_C_TEST_RUN_CHAIN
#undef CATENAE_C_TEST_RUN_JUNCTION
#undef CATENAE_C_TEST_RUN_CONTROLLED
#undef CATENAE_C_TEST_RUN_KEYED
#undef CATENAE_C_TEST_COUNT
#undef CATENAE_C_TEST_READ
    }

} // namespace

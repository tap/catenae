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
#include <type_traits>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/agc.h"
#include "catenae/async.h"
#include "catenae/chain.h"
#include "catenae/config.h"
#include "catenae/expected.h"
#include "catenae/frame_clock.h"
#include "catenae/midi.h"
#include "catenae/namespace.h"
#include "catenae/play.h"
#include "catenae/queue.h"
#include "catenae/svf.h"
#include "catenae/svf_design.h"
#include "catenae_c.h"
#include "channel_strip.h"
#include "ducking.h"
#include "leveling.h"
#include "lfo_sweep.h"
#include "midi_voice.h"
#include "ring_modulator.h"
#include "slapback.h"
#include "tape_echo.h"
#include "test_signals.h"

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

    /// The example's music bus, whose stage takes the voice as its key, its storage the layout's.
    struct ducking_memory {
        catenae_c_layout         l{};
        std::unique_ptr<storage> configuration;
        std::unique_ptr<storage> state;
        std::unique_ptr<storage> workspace;

        ducking_memory() {
            catenae_c_ducking_layout(&l);
            configuration = std::make_unique<storage>(l.configuration_size, l.configuration_align);
            state         = std::make_unique<storage>(l.state_size, l.state_align);
            workspace     = std::make_unique<storage>(l.workspace_size, l.workspace_align);
        }

        catenae_c_status process(const float* in, std::size_t in_values, float* out, std::size_t out_values,
                                 std::size_t* written, const float* key, std::size_t key_values) {
            return catenae_c_ducking_process(configuration->get(), l.configuration_size, state->get(), l.state_size,
                                             workspace->get(), l.workspace_size, in, in_values, out, out_values,
                                             written, key, key_values);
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

    // The voice-over's keyed entry is its chain given the same key, bit for bit; and one made from
    // the example's spec is the example's.
    //
    // @relation(CAT-CAPI-006, scope=function)
    TEST(capi, AKeyedEntryMadeFromNumbersIsItsChain) {
        const flushing_as_built flushing;
        ducking_memory          shipped;
        ducking_memory          made;
        const auto&             l = shipped.l;
        ASSERT_EQ(catenae_c_ducking_configuration_copy(shipped.configuration->get(), l.configuration_size),
                  CATENAE_C_OK);
        ASSERT_EQ(catenae_c_ducking_make(made.configuration->get(), l.configuration_size, -40.0, 8.0, 6.0, 480.0,
                                         14400.0, 0.0),
                  CATENAE_C_OK);
        for (ducking_memory* m : {&shipped, &made}) {
            ASSERT_EQ(
                catenae_c_ducking_init(m->configuration->get(), l.configuration_size, m->state->get(), l.state_size),
                CATENAE_C_OK);
        }
        const auto bus = example::music_bus;
        auto       mem = std::make_unique<catenae::memory_of<decltype(bus)>>();
        bus.reset(mem->state);
        std::uint32_t seed = 21;
        for (int call = 0; call < 64; ++call) {
            std::vector<float> in(2 * 64);
            std::vector<float> key(64);
            for (float& v : in) {
                seed = seed * 1664525u + 1013904223u;
                v    = static_cast<float>(seed >> 8) / 33554432.0f - 0.25f;
            }
            for (float& v : key) {
                seed = seed * 1664525u + 1013904223u;
                v    = (call / 16) % 2 == 0 ? static_cast<float>(seed >> 8) / 16777216.0f - 0.5f : 0.0f;
            }
            std::vector<float> want(in.size());
            ASSERT_EQ(bus.process(*mem, in, want, catenae::key<example::ducker_t>(key)), 64u);
            for (ducking_memory* m : {&shipped, &made}) {
                std::vector<float> got(in.size());
                std::size_t        written = 0;
                ASSERT_EQ(m->process(in.data(), in.size(), got.data(), got.size(), &written, key.data(), key.size()),
                          CATENAE_C_OK);
                ASSERT_EQ(written, got.size());
                ASSERT_EQ(std::memcmp(got.data(), want.data(), got.size() * sizeof(float)), 0) << call;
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
    TEST(capi, ALevelerMadeFromNumbersIsItsStageAndReadsItsGain) {
        catenae_c_layout l{};
        catenae_c_microphone_leveler_layout(&l);
        storage c(l.configuration_size, l.configuration_align);
        storage s(l.state_size, l.state_align);
        storage w(l.workspace_size, l.workspace_align);
        ASSERT_EQ(catenae_c_microphone_leveler_configuration_copy(c.get(), l.configuration_size), CATENAE_C_OK);
        std::vector<unsigned char> before(l.configuration_size);
        std::memcpy(before.data(), c.get(), before.size());
        // A gain past its side, and a time that is no time, are refused and change nothing.
        EXPECT_EQ(catenae_c_microphone_leveler_make(c.get(), l.configuration_size, -20.0, -1.0, -12.0, -50.0, 9600.0,
                                                    480.0, 12000.0, 150000.0),
                  CATENAE_C_INVALID_ARGUMENT);
        EXPECT_EQ(catenae_c_microphone_leveler_make(c.get(), l.configuration_size, -20.0, 24.0, -12.0, -50.0,
                                                    std::numeric_limits<double>::quiet_NaN(), 480.0, 12000.0, 150000.0),
                  CATENAE_C_INVALID_ARGUMENT);
        EXPECT_EQ(std::memcmp(before.data(), c.get(), before.size()), 0);
        // With the gate at -100 dB, as the example's leveler without one; the chain is made from the same spec.
        const auto spec = example::microphone_spec.with_gate_db(-100.0);
        ASSERT_EQ(catenae_c_microphone_leveler_make(c.get(), l.configuration_size, spec.target_db, spec.max_gain_db,
                                                    spec.min_gain_db, spec.gate_db, spec.integration_frames,
                                                    spec.gate_frames, spec.attack_frames, spec.release_frames),
                  CATENAE_C_OK);
        ASSERT_EQ(catenae_c_microphone_leveler_init(c.get(), l.configuration_size, s.get(), l.state_size),
                  CATENAE_C_OK);
        const auto made = example::microphone_agc_t::from_spec(spec);
        ASSERT_TRUE(made);
        auto chain    = catenae::chain(*made);
        using chain_t = decltype(chain);
        static catenae::memory_of<chain_t> s_memory{};
        chain.reset(s_memory.state);
        std::uint32_t seed = 11;
        for (int call = 0; call < 200; ++call) {
            // Quiet for half the calls, then 30 dB louder: the gain rises, then falls.
            const float           scale = call < 100 ? 0.003f : 0.1f;
            std::array<float, 64> in{};
            for (float& v : in) {
                seed = seed * 1664525u + 1013904223u;
                v    = scale * (static_cast<float>(seed >> 8) / 16777216.0f - 0.5f);
            }
            std::array<float, 64> via_c{};
            std::array<float, 64> direct{};
            std::size_t           written = 0;
            ASSERT_EQ(catenae_c_microphone_leveler_process(c.get(), l.configuration_size, s.get(), l.state_size,
                                                           w.get(), l.workspace_size, in.data(), in.size(),
                                                           via_c.data(), via_c.size(), &written),
                      CATENAE_C_OK);
            ASSERT_EQ(written, via_c.size());
            chain.process(s_memory, in, direct);
            ASSERT_EQ(std::memcmp(via_c.data(), direct.data(), sizeof via_c), 0) << call;
            float gain = 0.0f;
            ASSERT_EQ(catenae_c_microphone_leveler_gain(c.get(), l.configuration_size, s.get(), l.state_size, &gain, 1),
                      CATENAE_C_OK);
            const float applied = chain_t::stage_state<0>(s_memory.state).applied;
            ASSERT_EQ(std::memcmp(&gain, &applied, sizeof gain), 0) << call;
        }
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
    TEST(capi, ALevelerInQ31MadeFromNumbersIsItsStageAndReadsItsGain) {
        catenae_c_layout l{};
        catenae_c_microphone_leveler_q31_layout(&l);
        storage c(l.configuration_size, l.configuration_align);
        storage s(l.state_size, l.state_align);
        storage w(l.workspace_size, l.workspace_align);
        ASSERT_EQ(catenae_c_microphone_leveler_q31_configuration_copy(c.get(), l.configuration_size), CATENAE_C_OK);
        std::vector<unsigned char> before(l.configuration_size);
        std::memcpy(before.data(), c.get(), before.size());
        // A most gain Q4.27 cannot apply, 24.1 dB, is out of range in fixed point and changes nothing.
        EXPECT_EQ(catenae_c_microphone_leveler_q31_make(c.get(), l.configuration_size, -20.0, 24.1, -12.0, -50.0,
                                                        9600.0, 480.0, 12000.0, 150000.0),
                  CATENAE_C_OUT_OF_RANGE);
        EXPECT_EQ(std::memcmp(before.data(), c.get(), before.size()), 0);
        const auto spec = example::microphone_spec.with_gate_db(-100.0);
        ASSERT_EQ(catenae_c_microphone_leveler_q31_make(c.get(), l.configuration_size, spec.target_db, spec.max_gain_db,
                                                        spec.min_gain_db, spec.gate_db, spec.integration_frames,
                                                        spec.gate_frames, spec.attack_frames, spec.release_frames),
                  CATENAE_C_OK);
        ASSERT_EQ(catenae_c_microphone_leveler_q31_init(c.get(), l.configuration_size, s.get(), l.state_size),
                  CATENAE_C_OK);
        const auto made = catenae::agc<catenae::q31, 1>::from_spec(spec);
        ASSERT_TRUE(made);
        auto chain    = catenae::chain(*made);
        using chain_t = decltype(chain);
        static catenae::memory_of<chain_t> s_memory{};
        chain.reset(s_memory.state);
        std::uint32_t seed = 11;
        for (int call = 0; call < 200; ++call) {
            // Quiet for half the calls, then 30 dB louder: the gain rises, then falls.
            const std::int32_t           divisor = call < 100 ? 1024 : 32;
            std::array<std::int32_t, 64> in{};
            for (std::int32_t& v : in) {
                seed = seed * 1664525u + 1013904223u;
                v    = static_cast<std::int32_t>(seed) / divisor;
            }
            std::array<std::int32_t, 64> via_c{};
            std::array<std::int32_t, 64> direct{};
            std::size_t                  written = 0;
            ASSERT_EQ(catenae_c_microphone_leveler_q31_process(c.get(), l.configuration_size, s.get(), l.state_size,
                                                               w.get(), l.workspace_size, in.data(), in.size(),
                                                               via_c.data(), via_c.size(), &written),
                      CATENAE_C_OK);
            ASSERT_EQ(written, via_c.size());
            chain.process(s_memory, in, direct);
            ASSERT_EQ(via_c, direct) << call;
            float gain = 0.0f;
            ASSERT_EQ(
                catenae_c_microphone_leveler_q31_gain(c.get(), l.configuration_size, s.get(), l.state_size, &gain, 1),
                CATENAE_C_OK);
            // The gain applied, Q4.27's word, read as an amplitude.
            const auto applied = static_cast<float>(
                std::ldexp(static_cast<double>(chain_t::stage_state<0>(s_memory.state).applied), -27));
            ASSERT_EQ(std::memcmp(&gain, &applied, sizeof gain), 0) << call;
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

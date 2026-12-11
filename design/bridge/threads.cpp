/// @file threads.cpp
/// @brief The design bridge's junctions and mailbox: `handoff`, `mailbox`, `feeding` and `fed_by`
/// driven call by call on one thread, a whole schedule a call, for design/threads.md.
///
/// One thread makes every call, so what it shows is each side's arithmetic and the protocol's
/// order of calls, never the memory model: that is argued in the notebook and tested under the
/// thread sanitizer. A status is 0 for success, or `catenae::status`'s number; a call the
/// component would refuse at its boundary is refused here first, as invalid_argument.
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <new>
#include <type_traits>
#include <vector>

#include "bridge.h"
#include "catenae/chain.h"
#include "catenae/fed_by.h"
#include "catenae/feeding.h"
#include "catenae/handoff.h"
#include "catenae/mailbox.h"
#include "catenae/resample.h"
#include "catenae_fixtures/stages.h"

CATENAE_DESIGN_EXPORT int catenae_design_handoff_shape(int config, std::uint64_t* out);
CATENAE_DESIGN_EXPORT int catenae_design_handoff_serves(int config, std::size_t largest_pull, std::size_t quantum);
CATENAE_DESIGN_EXPORT int catenae_design_handoff_run(int config, std::uint32_t start, const std::int32_t* events,
                                                     std::size_t count, std::uint32_t* out);
CATENAE_DESIGN_EXPORT int catenae_design_mailbox_run(const std::int32_t* events, std::size_t count, std::int32_t* out);
CATENAE_DESIGN_EXPORT int catenae_design_mailbox_constructor(int* written, int* nonzero);
CATENAE_DESIGN_EXPORT float catenae_design_mailbox_reference(float before, float after);
CATENAE_DESIGN_EXPORT int   catenae_design_chain_numbers(int chain, std::uint64_t* out);
CATENAE_DESIGN_EXPORT std::uint64_t catenae_design_chain_outputs_from_rest(int chain, std::uint64_t frames);
CATENAE_DESIGN_EXPORT std::uint64_t catenae_design_chain_reachable_pull(int chain, std::uint64_t request);
CATENAE_DESIGN_EXPORT std::uint64_t catenae_design_chain_bound_pull(int chain, std::uint64_t request);
CATENAE_DESIGN_EXPORT std::uint64_t catenae_design_chain_alone(int chain, const float* in, std::size_t frames,
                                                               float* out, std::size_t room);
CATENAE_DESIGN_EXPORT int           catenae_design_feeding_run(int chain, const float* in, const std::size_t* calls,
                                                               std::size_t count, std::uint64_t* pushes, std::size_t room,
                                                               float* pushed, std::uint64_t* counts);
CATENAE_DESIGN_EXPORT int           catenae_design_fed_by_run(int chain, const float* in, std::size_t frames,
                                                              const std::int32_t* events, std::size_t count, std::uint64_t* out,
                                                              float* delivered, std::size_t room);


namespace catenae_design {

    namespace {

        /// The rings the notebook drives, mono float, by number, each a ring of the battery's
        /// (tests/test_handoff.cpp): 64-frame pushes and pulls at a target of 128, its bench's;
        /// 480-frame pushes beside 64-frame pulls; a ring no larger than its high water; 64-frame
        /// pushes and pulls at a target of 64, the least that serves them; the guide's Two clocks
        /// ring, 48-frame pushes beside 64-frame pulls; 480-frame pushes at a target of 480, short
        /// of what pulls of 64 need; and the ring of the audit of 2026-12-01's finding 4, 64-frame
        /// pushes and pulls at a target of 64 in 1024 frames.
        using handoff_bench  = catenae::handoff<float, 1, 1024, 128, 64>;
        using handoff_480    = catenae::handoff<float, 1, 2048, 512, 480>;
        using handoff_small  = catenae::handoff<float, 1, 256, 128, 64>;
        using handoff_least  = catenae::handoff<float, 1, 256, 64, 64>;
        using handoff_clocks = catenae::handoff<float, 1, 1024, 128, 48>;
        using handoff_short  = catenae::handoff<float, 1, 2048, 480, 480>;
        using handoff_audit  = catenae::handoff<float, 1, 1024, 64, 64>;
        constexpr int none   = -1;

        /// Calls `f` with a value of the ring that `config` names; false where it names none.
        template <typename F>
        bool with_handoff(int config, F&& f) {
            switch (config) {
            case 0:
                f(handoff_bench{});
                return true;
            case 1:
                f(handoff_480{});
                return true;
            case 2:
                f(handoff_small{});
                return true;
            case 3:
                f(handoff_least{});
                return true;
            case 4:
                f(handoff_clocks{});
                return true;
            case 5:
                f(handoff_short{});
                return true;
            case 6:
                f(handoff_audit{});
                return true;
            default:
                return false;
            }
        }

        /// A ring's state, static: the notebook's one thread runs one schedule at a time.
        template <typename H>
        typename H::state& handoff_state() noexcept {
            static typename H::state st{};
            return st;
        }

        constexpr std::uint32_t no_frame = 0xffffffffu;

        /// Whether `frames`' first `real` values are consecutive frame numbers and the rest of its
        /// first `n` are silence.
        bool consecutive_then_silence(const float* frames, std::size_t real, std::size_t n) noexcept {
            const auto first = static_cast<std::int64_t>(frames[0]);
            for (std::size_t f = 0; f < real; ++f) {
                if (frames[f] < 0.0f || static_cast<std::int64_t>(frames[f]) != first + static_cast<std::int64_t>(f)) {
                    return false;
                }
            }
            return std::all_of(frames + real, frames + n, [](float v) { return std::fpclassify(v) == FP_ZERO; });
        }


        /// One schedule on ring `h` from rest, its two indices both `start`: a ring at rest whose
        /// indices have run that far, its storage filled with -1, which no frame is. An event n > 0
        /// pushes n frames, numbered on from the last frame offered, dropped ones included; n < 0
        /// pulls -n; 0 restarts. Each writes nine words: what the call returned, the report's five
        /// fields after it, the numbers of the first and last real frames it moved (no_frame where it
        /// moved none), and 1 when a pull's real frames are consecutive numbers and the rest of its
        /// output is silence (1 for a push or a restart), 0 otherwise.
        template <typename H>
        int run_handoff(const H& h, std::uint32_t start, const std::int32_t* events, std::size_t count,
                        std::uint32_t* out) {
            auto& st = handoff_state<H>();
            h.reset(st);
            std::fill(st.ring.begin(), st.ring.end(), -1.0f);
            st.head = start; // the state is the caller's plain storage (D50): no side runs
            st.tail = start;
            std::vector<float> frames(std::max(H::largest_push, H::target_frames));
            std::uint32_t      offered = 0;
            for (std::size_t e = 0; e < count; ++e) {
                const std::int32_t event    = events[e];
                std::uint32_t*     row      = out + e * 9;
                std::size_t        returned = 0;
                row[6]                      = no_frame;
                row[7]                      = no_frame;
                row[8]                      = 1u;
                if (event > 0) {
                    const auto n = static_cast<std::size_t>(event);
                    if (n > H::largest_push) {
                        return status_invalid_argument;
                    }
                    for (std::size_t f = 0; f < n; ++f) {
                        frames[f] = static_cast<float>(offered + f);
                    }
                    returned = h.push(st, catenae::span<const float>(frames.data(), n));
                    if (returned != 0) {
                        row[6] = offered;
                        row[7] = offered + static_cast<std::uint32_t>(returned) - 1u;
                    }
                    offered += static_cast<std::uint32_t>(n);
                }
                else if (event < 0) {
                    const auto n = static_cast<std::size_t>(-static_cast<std::int64_t>(event));
                    if (n > H::target_frames) {
                        return status_invalid_argument;
                    }
                    std::fill(frames.begin(), frames.end(), -2.0f);
                    returned = h.pull(st, catenae::span<float>(frames.data(), n));
                    if (returned != 0) {
                        row[6] = static_cast<std::uint32_t>(frames[0]);
                        row[7] = static_cast<std::uint32_t>(frames[returned - 1]);
                    }
                    row[8] = consecutive_then_silence(frames.data(), returned, n) ? 1u : 0u;
                }
                else {
                    h.restart(st);
                }
                const catenae::handoff_report r = h.report(st);
                row[0]                          = static_cast<std::uint32_t>(returned);
                row[1]                          = r.running;
                row[2]                          = r.fill_frames;
                row[3]                          = r.underruns;
                row[4]                          = r.overruns;
                row[5]                          = r.resyncs;
            }
            return status_ok;
        }

        /// What a mailbox carries in the notebook: a number.
        struct posted {
            std::int32_t value;
        };

        using mailbox_type = catenae::mailbox<posted>;

        /// The slot a value taken from `mb` was read from: its distance from the mailbox's start, in
        /// values (the three slots are its first member).
        int slot_of(const mailbox_type& mb, const posted& v) noexcept {
            const auto at = reinterpret_cast<const unsigned char*>(&v) - reinterpret_cast<const unsigned char*>(&mb);
            return static_cast<int>(at / static_cast<std::ptrdiff_t>(sizeof(posted)));
        }

        // --- The chains behind feeding and fed_by ---------------------------------------------------

        /// The chains by number: up by 2, down by 2, and by 3/2, at economy, mono float; and two of
        /// the battery's fixtures (tests/fixtures/catenae_fixtures/stages.h), a 1:1 segmented stage
        /// of 128 frames and two decimators by 2 that write a pair's output on its first frame, whose
        /// largest pull the bound from any state overstates (docs/fit.md, F10).
        constexpr auto chain_up2       = catenae::chain(catenae::up2<float, 1>{});
        constexpr auto chain_down2     = catenae::chain(catenae::down2<float, 1>{});
        constexpr auto chain_up3_2     = catenae::chain(catenae::rational<float, 1, catenae::ratio_t<3, 2>>{});
        constexpr auto chain_segmented = catenae::chain(catenae_fixtures::segmented_stage<1, 128>{});
        constexpr auto chain_down4 =
            catenae::chain(catenae_fixtures::down2_first<1>{}) | catenae_fixtures::down2_first<1>{};
        constexpr std::size_t largest_request = 256; ///< fed_by's MaxRequest in the notebook

        template <typename F>
        bool with_chain(int chain, F&& f) {
            switch (chain) {
            case 0:
                f(chain_up2);
                return true;
            case 1:
                f(chain_down2);
                return true;
            case 2:
                f(chain_up3_2);
                return true;
            case 3:
                f(chain_segmented);
                return true;
            case 4:
                f(chain_down4);
                return true;
            default:
                return false;
            }
        }

        /// A handoff that keeps every push it is given in a log, and passes nothing on: `feeding`'s
        /// junction in the notebook, so that what it pushed can be read back whole.
        struct push_log : catenae::handoff<float, 1, 2048, 1024, 1024> {
            using base = catenae::handoff<float, 1, 2048, 1024, 1024>;

            static std::vector<float>& frames() {
                static std::vector<float> log;
                return log;
            }

            static std::vector<std::size_t>& sizes() {
                static std::vector<std::size_t> log;
                return log;
            }

            std::size_t push(base::state&, catenae::span<const float> in) const noexcept {
                frames().insert(frames().end(), in.begin(), in.end());
                sizes().push_back(in.size());
                return in.size();
            }
        };

        /// A handoff that records the size of every pull it is asked for: `fed_by`'s junction in the
        /// notebook, its target serving each chain's largest pull at requests of up to 256 frames.
        struct pull_log : catenae::handoff<float, 1, 4096, 2048, 64> {
            using base = catenae::handoff<float, 1, 4096, 2048, 64>;

            static std::vector<std::size_t>& sizes() {
                static std::vector<std::size_t> log;
                return log;
            }

            std::size_t pull(base::state& st, catenae::span<float> out) const noexcept {
                sizes().push_back(out.size());
                return base::pull(st, out);
            }
        };


        /// Runs a request of the fed_by run (kind 1) or its flush (kind 2) into `to`, writes its row
        /// as catenae_design_fed_by_run describes, and returns the frames it made.
        template <class Chain, class State, class Work>
        std::size_t request(const Chain& c, pull_log::base::state& js, State& st, Work& ws, std::int32_t kind,
                            catenae::span<float> to, std::uint64_t* row) {
            const pull_log    junction;
            const std::size_t starved = st.starved;
            pull_log::sizes().clear();
            const std::size_t made =
                kind == 1 ? catenae::fed_by(junction, js, c, st, ws, to) : catenae::flush(c, st, ws, to);
            const auto& pulls = pull_log::sizes();
            row[0]            = made;
            row[1]            = pulls.empty() ? 0 : pulls.front();
            row[2]            = (pulls.size() << 32u) | (st.starved - starved);
            row[3]            = (st.held << 1u) | (catenae::flushed(c, st) ? 1u : 0u);
            return made;
        }

    } // namespace

} // namespace catenae_design


namespace catenae {

    template <>
    struct is_junction<catenae_design::push_log> : std::true_type {};

    template <>
    struct is_junction<catenae_design::pull_log> : std::true_type {};

} // namespace catenae


int catenae_design_handoff_shape(int config, std::uint64_t* out) {
    const bool known = catenae_design::with_handoff(config, [out](const auto& h) {
        using ring                        = std::remove_cv_t<std::remove_reference_t<decltype(h)>>;
        const catenae::junction_latency l = h.latency(catenae_design::handoff_state<ring>());
        out[0]                            = ring::capacity_frames;
        out[1]                            = ring::target_frames;
        out[2]                            = ring::largest_push;
        out[3]                            = ring::high_water_frames;
        out[4]                            = static_cast<std::uint64_t>(l.nominal);
        out[5]                            = static_cast<std::uint64_t>(l.range);
    });
    return known ? catenae_design::status_ok : catenae_design::status_invalid_argument;
}


int catenae_design_handoff_serves(int config, std::size_t largest_pull, std::size_t quantum) {
    int        served = catenae_design::none;
    const bool known  = catenae_design::with_handoff(config, [&](const auto& h) {
        using ring = std::remove_cv_t<std::remove_reference_t<decltype(h)>>;
        served     = ring::serves(largest_pull, quantum) ? 1 : 0;
    });
    return known ? served : catenae_design::none;
}


int catenae_design_handoff_run(int config, std::uint32_t start, const std::int32_t* events, std::size_t count,
                               std::uint32_t* out) {
    int        status = catenae_design::status_ok;
    const bool known  = catenae_design::with_handoff(
        config, [&](const auto& h) { status = catenae_design::run_handoff(h, start, events, count, out); });
    return known ? status : catenae_design::status_invalid_argument;
}


int catenae_design_mailbox_run(const std::int32_t* events, std::size_t count, std::int32_t* out) {
    static catenae_design::mailbox_type mb;
    mb.reset();
    for (std::size_t e = 0; e < count; ++e) {
        std::int32_t* row = out + e * 2;
        row[0]            = catenae_design::none;
        row[1]            = catenae_design::none;
        if (events[e] > 0) {
            mb.post(catenae_design::posted{events[e]});
        }
        else if (events[e] == 0) {
            static_cast<void>(mb.take([&](const catenae_design::posted& v) {
                row[0] = v.value;
                row[1] = catenae_design::slot_of(mb, v);
            }));
        }
        else {
            mb.reset();
        }
    }
    return catenae_design::status_ok;
}


int catenae_design_mailbox_constructor(int* written, int* nonzero) {
    // A mailbox default-initialised, so that its constructor alone writes, once over storage of all
    // zeros and once over all ones: a byte that differs is one the constructor left, and one that
    // agrees is one it wrote. A static mailbox is in .bss when every byte the constructor writes is
    // zero, the rest being zero by the static's zero-initialisation.
    using box = catenae_design::mailbox_type;
    alignas(box) unsigned char zeros[sizeof(box)];
    alignas(box) unsigned char ones[sizeof(box)];
    std::memset(zeros, 0x00, sizeof(zeros));
    std::memset(ones, 0xff, sizeof(ones));
    static_cast<void>(::new (static_cast<void*>(zeros)) box);
    static_cast<void>(::new (static_cast<void*>(ones)) box);
    int wrote = 0;
    int other = 0;
    for (std::size_t b = 0; b < sizeof(box); ++b) {
        if (zeros[b] == ones[b]) {
            ++wrote;
            other += zeros[b] != 0 ? 1 : 0;
        }
    }
    *written = wrote;
    *nonzero = other;
    return static_cast<int>(sizeof(box));
}


float catenae_design_mailbox_reference(float before, float after) {
    // A mailbox of a pointer: the post carries the address while the storage holds `before`, the
    // storage is written `after` between the post and the take, and the take reads through it.
    struct pointing {
        const float* level;
    };
    float                      storage = before;
    catenae::mailbox<pointing> box;
    box.post(pointing{&storage});
    storage    = after;
    float seen = -1.0f;
    static_cast<void>(box.take([&](const pointing& p) noexcept { seen = *p.level; }));
    return seen;
}


int catenae_design_chain_numbers(int chain, std::uint64_t* out) {
    const bool known = catenae_design::with_chain(chain, [out](const auto& c) {
        using chain_type = std::remove_cv_t<std::remove_reference_t<decltype(c)>>;
        using fed        = catenae::fed_by_workspace<chain_type, catenae_design::largest_request>;
        out[0]           = chain_type::rate_ratio.up;
        out[1]           = chain_type::rate_ratio.down;
        out[2]           = chain_type::input_group;
        out[3]           = chain_type::max_shortfall.up;
        out[4]           = chain_type::max_shortfall.down;
        out[5]           = chain_type::max_lead.up;
        out[6]           = chain_type::max_lead.down;
        out[7]           = chain_type::chunk;
        out[8]           = chain_type::max_outputs_for(1);
        out[9]           = chain_type::max_outputs_for(chain_type::chunk);
        out[10]          = catenae::fed_by_state<chain_type>::holdover_frames;
        out[11]          = fed::largest_pull;
        out[12]          = catenae_design::largest_request;
    });
    return known ? catenae_design::status_ok : catenae_design::status_invalid_argument;
}


std::uint64_t catenae_design_chain_outputs_from_rest(int chain, std::uint64_t frames) {
    std::uint64_t made = 0;
    catenae_design::with_chain(chain, [&](const auto& c) {
        using chain_type = std::remove_cv_t<std::remove_reference_t<decltype(c)>>;
        made             = chain_type::outputs_from_rest(static_cast<std::size_t>(frames));
    });
    return made;
}


std::uint64_t catenae_design_chain_reachable_pull(int chain, std::uint64_t request) {
    std::uint64_t pull = 0;
    catenae_design::with_chain(chain, [&](const auto& c) {
        using chain_type = std::remove_cv_t<std::remove_reference_t<decltype(c)>>;
        pull             = catenae::detail::reachable_pull<chain_type>(static_cast<std::size_t>(request));
    });
    return pull;
}


std::uint64_t catenae_design_chain_bound_pull(int chain, std::uint64_t request) {
    std::uint64_t pull = 0;
    catenae_design::with_chain(chain, [&](const auto& c) {
        using chain_type = std::remove_cv_t<std::remove_reference_t<decltype(c)>>;
        pull = catenae::detail::most_frames_in(chain_type::rate_ratio, chain_type::max_shortfall, chain_type::max_lead,
                                               static_cast<std::size_t>(request));
    });
    return pull;
}


std::uint64_t catenae_design_chain_alone(int chain, const float* in, std::size_t frames, float* out, std::size_t room) {
    std::uint64_t made = 0;
    catenae_design::with_chain(chain, [&](const auto& c) {
        using chain_type = std::remove_cv_t<std::remove_reference_t<decltype(c)>>;
        if (chain_type::max_outputs_for(frames) > room) {
            return;
        }
        static catenae::memory_of<chain_type> m;
        c.reset(m.state);
        made = c.process(m, catenae::span<const float>(in, frames), catenae::span<float>(out, room));
    });
    return made;
}


int catenae_design_feeding_run(int chain, const float* in, const std::size_t* calls, std::size_t count,
                               std::uint64_t* pushes, std::size_t room, float* pushed, std::uint64_t* counts) {
    int        status = catenae_design::status_ok;
    const bool known  = catenae_design::with_chain(chain, [&](const auto& c) {
        using chain_type = std::remove_cv_t<std::remove_reference_t<decltype(c)>>;
        const catenae_design::push_log                junction;
        static catenae_design::push_log::base::state  js;
        static catenae::feeding_state<chain_type>     st;
        static catenae::feeding_workspace<chain_type> ws;
        catenae_design::push_log::frames().clear();
        catenae_design::push_log::sizes().clear();
        c.reset(st);
        std::size_t at = 0;
        for (std::size_t k = 0; k < count; ++k) {
            counts[k] = catenae::feeding(junction, js, c, st, ws, catenae::span<const float>(in + at, calls[k]));
            at += calls[k];
        }
        const auto& sizes  = catenae_design::push_log::sizes();
        const auto& frames = catenae_design::push_log::frames();
        if (sizes.size() > room || frames.size() > room) {
            status = catenae_design::status_size_mismatch;
            return;
        }
        std::fill(pushes, pushes + room, std::uint64_t{0});
        std::copy(sizes.begin(), sizes.end(), pushes);
        std::copy(frames.begin(), frames.end(), pushed);
        counts[count]     = sizes.size();
        counts[count + 1] = frames.size();
    });
    return known ? status : catenae_design::status_invalid_argument;
}


int catenae_design_fed_by_run(int chain, const float* in, std::size_t frames, const std::int32_t* events,
                              std::size_t count, std::uint64_t* out, float* delivered, std::size_t room) {
    int        status = catenae_design::status_ok;
    const bool known  = catenae_design::with_chain(chain, [&](const auto& c) {
        using chain_type = std::remove_cv_t<std::remove_reference_t<decltype(c)>>;
        using state      = catenae::fed_by_state<chain_type>;
        using work       = catenae::fed_by_workspace<chain_type, catenae_design::largest_request>;
        const catenae_design::pull_log               junction;
        static catenae_design::pull_log::base::state js;
        static state                                 st;
        static work                                  ws;
        junction.reset(js);
        catenae::reset(c, st);
        std::size_t offered = 0;
        std::size_t written = 0;
        for (std::size_t e = 0; e < count; ++e) {
            const std::int32_t kind = events[2 * e];
            const auto         n    = static_cast<std::size_t>(events[2 * e + 1]);
            std::uint64_t*     row  = out + e * 4;
            std::fill(row, row + 4, std::uint64_t{0});
            if (kind == 0) { // the producer pushes n frames of the input
                if (n > catenae_design::pull_log::largest_push || offered + n > frames) {
                    status = catenae_design::status_invalid_argument;
                    return;
                }
                row[0] = junction.push(js, catenae::span<const float>(in + offered, n));
                offered += n;
            }
            else if (kind == 1 || kind == 2) { // a request of n frames, or a flush into n frames
                if ((kind == 1 && n > catenae_design::largest_request) || written + n > room
                    || (kind == 2 && n < chain_type::max_outputs_for(1))) {
                    status = catenae_design::status_invalid_argument;
                    return;
                }
                written +=
                    catenae_design::request(c, js, st, ws, kind, catenae::span<float>(delivered + written, n), row);
            }
            else {
                status = catenae_design::status_invalid_argument;
                return;
            }
        }
    });
    return known ? status : catenae_design::status_invalid_argument;
}

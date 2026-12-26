// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/exchange4): the stage an exchange serves, as small as
// the question needs. It views a table, gathers hops of `Hop` frames, reads the whole of each table
// a hop needs in the call that completes it, and answers settled(state). Nothing here convolves.
//
// `take_up` is when a design set between calls is heard, and what a state then remembers:
//   steps           the hop that completes next is the new design's. The state holds no design, and
//                   has settled from the set.
//   fades           the hop that completes next fades to it, from the design the hop before was
//                   written with, which the state holds. Settled once that hop is out.
//   steps_at_first  a hop is its first frame's design's, whole: the state holds that design, and
//                   has settled when the hop in progress is out.
//   fades_at_first  the same, faded from the hop before's: settled when that hop and the hop in
//                   progress are out.
// The last two are the draft's rule, kept beside the first two for comparison.

#ifndef CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_EXCHANGE4_FIXTURE4_H
#define CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_EXCHANGE4_FIXTURE4_H

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "catenae/table_view.h"

namespace fixture4 {


    /// A design: a view of a table, which may be of nothing. `stamp` is the checks' alone, the
    /// response the table held when the design was posted; the stage never compares it.
    struct design {
        const std::uint32_t* words;
        std::uint32_t        count;
        std::uint32_t        stamp;
    };


    /// Word `i` of the table of response `stamp`.
    constexpr std::uint32_t word_of(std::uint32_t stamp, std::uint32_t i) noexcept {
        return stamp * 2654435761u + i * 40503u;
    }


    /// Whether two designs view the same table: all a stage can ask of two views.
    constexpr bool same_view(const design& a, const design& b) noexcept {
        return a.words == b.words && a.count == b.count;
    }


    enum class take_up { steps, fades, steps_at_first, fades_at_first };


    /// What a run read: each table's words that were not its design's response, and what was heard.
    struct heard {
        std::uint64_t tables; ///< tables read
        std::uint64_t wrong;  ///< words that were not the design's
        std::uint64_t hops;   ///< hops completed
        std::uint64_t alone;  ///< of them, those of another design than the hop before
        std::uint32_t last;   ///< the stamp the last hop ended on
    };


    template <take_up Rule, std::uint32_t Hop>
    class stage {
        static constexpr bool k_fades = Rule == take_up::fades || Rule == take_up::fades_at_first;
        static constexpr bool k_at_first =
            Rule == take_up::steps_at_first || Rule == take_up::fades_at_first;

      public:
        using design_type = design;

        static constexpr take_up       rule = Rule;
        static constexpr std::uint32_t hop  = Hop;

        struct state {
            std::uint32_t count; ///< frames of the hop so far
            design        from;  ///< the design the last hop out was written with; `fades` holds it
            design        to;    ///< the design the hop in progress began with; `at_first` holds it
        };

        explicit constexpr stage(const design& d) noexcept
        : m_design(d) {}

        constexpr const design& design_of() const noexcept {
            return m_design;
        }

        constexpr void set_design(const design& d) noexcept {
            m_design = d;
        }

        constexpr void reset(state& st) const noexcept {
            st = state{0u, m_design, m_design};
        }

        /// Whether `st` reads no other design than this configuration's from here on.
        constexpr bool settled(const state& st) const noexcept {
            if constexpr (Rule == take_up::steps) {
                static_cast<void>(st);
                return true;
            }
            else if constexpr (Rule == take_up::fades) {
                return same_view(st.from, m_design);
            }
            else if constexpr (Rule == take_up::steps_at_first) {
                return st.count == 0u || same_view(st.to, m_design);
            }
            else {
                return same_view(st.from, m_design)
                       && (st.count == 0u || same_view(st.to, m_design));
            }
        }

        /// `frames` more of the stream; a table is read where a hop completes, by `read(design)`,
        /// which returns its count of wrong words.
        template <typename Read>
        void run(state& st, std::uint32_t frames, heard& out, Read&& read) const noexcept {
            while (frames > 0u) {
                if (k_at_first && st.count == 0u) {
                    st.to = m_design;
                }
                const std::uint32_t take = frames < Hop - st.count ? frames : Hop - st.count;
                frames -= take;
                st.count += take;
                if (st.count == Hop) {
                    const design now = k_at_first ? st.to : m_design;
                    out.wrong += read(now);
                    ++out.tables;
                    if (k_fades && !same_view(st.from, now)) {
                        out.wrong += read(st.from);
                        ++out.tables;
                    }
                    out.alone += now.stamp != out.last ? 1u : 0u;
                    out.last = now.stamp;
                    ++out.hops;
                    if constexpr (k_fades) {
                        st.from = now;
                    }
                    st.count = 0u;
                }
            }
        }

      private:
        design m_design;
    };


} // namespace fixture4


template <>
struct catenae::holds_view<fixture4::design> : std::true_type {};

#endif // CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_EXCHANGE4_FIXTURE4_H

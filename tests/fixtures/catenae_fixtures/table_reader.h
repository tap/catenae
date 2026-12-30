/// @file table_reader.h
/// @brief A stage an exchange serves, as small as the question needs: it reads its design's table.
//
// Copyright 2026 Timothy Place
//
// It gathers hops of `Hop` frames, reads the whole of each table a hop needs in the call that
// completes it, and answers `settled(state)`. Nothing here is audio, and it is no stage of a chain:
// an exchange asks a stage for `set_design()` and `settled()` alone.
//
// `change` is what a design set between calls does, and what a state then holds:
//   steps   the hop that completes next is the new design's. A state holds no design, so it has
//           settled from the set.
//   fades   the hop that completes next is faded to it from the design the hop before was written
//           with, which the state holds. It has settled once that hop is out.

#ifndef CATENAE_TESTS_FIXTURES_CATENAE_FIXTURES_TABLE_READER_H
#define CATENAE_TESTS_FIXTURES_CATENAE_FIXTURES_TABLE_READER_H

#include <cstdint>
#include <type_traits>

#include "catenae/table_view.h"

namespace catenae_fixtures {

    /// A design: a view of a table, which may be of nothing. `stamp` is the tests' alone, the
    /// response the table held when the design was posted; the stage never compares it.
    struct table_design {
        const std::uint32_t* words;
        std::uint32_t        count;
        std::uint32_t        stamp;
    };


    /// Word `i` of the table of response `stamp`.
    constexpr std::uint32_t table_word(std::uint32_t stamp, std::uint32_t i) noexcept {
        return stamp * 2654435761u + i * 40503u;
    }


    /// Whether two designs view the same table: all a stage can ask of two views.
    constexpr bool same_view(const table_design& a, const table_design& b) noexcept {
        return a.words == b.words && a.count == b.count;
    }


    /// Words of `d`'s table that are not its response's.
    inline std::uint32_t wrong_words(const table_design& d) noexcept {
        std::uint32_t wrong = 0;
        for (std::uint32_t i = 0; i < d.count; ++i) {
            wrong += d.words[i] != table_word(d.stamp, i) ? 1u : 0u;
        }
        return wrong;
    }


    enum class change { steps, fades };


    /// What the runs read.
    struct reading_account {
        std::uint32_t tables; ///< tables read
        std::uint32_t wrong;  ///< words that were not their design's
        std::uint32_t hops;   ///< hops completed
        std::uint32_t heard;  ///< of them, those of another design than the hop before
        std::uint32_t last;   ///< the stamp the last hop ended on
    };


    template <change Change, std::uint32_t Hop>
    class table_reader {
      public:
        using design_type = table_design;

        static constexpr std::uint32_t hop = Hop;

        struct state {
            std::uint32_t count; ///< frames of the hop so far
            table_design  from;  ///< what the last hop out was written with; read where it fades
        };

        explicit constexpr table_reader(const table_design& d) noexcept
        : m_design(d) {}

        constexpr const table_design& design() const noexcept {
            return m_design;
        }

        constexpr void set_design(const table_design& d) noexcept {
            m_design = d;
        }

        constexpr void reset(state& st) const noexcept {
            st = state{0u, m_design};
        }

        /// Whether `st` reads no other design than this configuration's from here on.
        constexpr bool settled(const state& st) const noexcept {
            return Change == change::steps || same_view(st.from, m_design);
        }

        /// `frames` more of the stream; where a hop completes, each table it needs is read by
        /// `read(design)`, which returns its count of wrong words.
        template <typename Read>
        void run(state& st, std::uint32_t frames, reading_account& out, Read&& read) const noexcept {
            while (frames > 0u) {
                const std::uint32_t take = frames < Hop - st.count ? frames : Hop - st.count;
                frames -= take;
                st.count += take;
                if (st.count == Hop) {
                    out.wrong += read(m_design);
                    ++out.tables;
                    if (Change == change::fades && !same_view(st.from, m_design)) {
                        out.wrong += read(st.from);
                        ++out.tables;
                    }
                    out.heard += m_design.stamp != out.last ? 1u : 0u;
                    out.last = m_design.stamp;
                    ++out.hops;
                    if (Change == change::fades) {
                        st.from = m_design;
                    }
                    st.count = 0u;
                }
            }
        }

      private:
        table_design m_design;
    };

} // namespace catenae_fixtures


/// It views a table, so an exchange carries it and a mailbox does not.
template <>
struct catenae::holds_view<catenae_fixtures::table_design> : std::true_type {};

#endif // CATENAE_TESTS_FIXTURES_CATENAE_FIXTURES_TABLE_READER_H

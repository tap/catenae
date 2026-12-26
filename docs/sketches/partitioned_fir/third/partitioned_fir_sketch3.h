// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/third): the second sketch's partitioned convolution
// with one thing changed, over catenae's public surface. Nothing in the library builds on it;
// README.md says what was changed and what each change measured.
//
//   sketch3::partitioned_fir<S, In, Out, Hop, Spread, Change>   the stage
//
// The design, its spec, its view of a table, the share and the compiled kernel are the second
// sketch's, unchanged, and are read from its header (../second/partitioned_fir_sketch2.h): a design
// made for one stage runs in the other, and the two are compared in one program. What is new here
// is the stage alone:
//
//   The take-up  A design is taken up at a hop's first frame alone. set_design() between calls
//                writes the configuration, as it did. The state holds the design its hop was begun
//                with, and reads the configuration's only where a hop begins: no frame of the hop
//                gathered, and a frame arriving. A design set later in a hop waits for the next
//                hop; a second design set while one waits replaces it, and the first is never
//                read. A call of no frames takes nothing up.
//   Change       change::step: the hop that begins is the new design's, whole. change::fade: the
//                hop that begins is the old design's sum faded to the new design's, both begun at
//                the hop's first frame, so where the stage spreads each is spread.
//   settled()    false while the state may still read a design that is not the configuration's:
//                from set_design() until the hop in progress is out (step), or until the hop
//                faded to the configuration's design is out (fade).
//   The serial   SKETCH3_SERIAL, 0 unless a program sets it. 0: the configuration is its design
//                and counts nothing. 1: set_design() counts, as the second sketch's does, and a
//                call inside a hop that finds another count, the configuration's view one the hop
//                reads, makes the hop's spread sums again from the tables as they stand (the
//                second sketch's rule, under the new take-up). 2: the same whatever the
//                configuration's view. It is a measurement's: what a count buys a host that
//                writes a table in place (README.md).
//
// The second sketch's stepped share (SKETCH2_SHARE_STEPPED) is not carried: the share is the
// closed form.

#ifndef CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_THIRD_PARTITIONED_FIR_SKETCH3_H
#define CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_THIRD_PARTITIONED_FIR_SKETCH3_H

#include "partitioned_fir_sketch2.h"

#ifndef SKETCH3_SERIAL
#define SKETCH3_SERIAL 0
#endif

// The sketch's names carry the check level's word and the FFT back ends', as the second sketch's
// do (docs/contracts/outside.md).
#define SKETCH3_BEGIN_NAMESPACE                                                                                        \
    namespace sketch3 {                                                                                                \
        inline namespace CATENAE_CHECKS_NAMESPACE {                                                                    \
            inline namespace CATENAE_FFT_NAMESPACE {

#define SKETCH3_END_NAMESPACE                                                                                          \
    }                                                                                                                  \
    }                                                                                                                  \
    }

namespace sketch3 {

    using catenae::operator|;

} // namespace sketch3

SKETCH3_BEGIN_NAMESPACE


/// What a design taken up does to the hop that begins with it.
enum class change : std::uint8_t {
    step, ///< the hop is the new design's, whole: the output steps
    fade, ///< the hop is the old design's sum faded to the new design's over its Hop frames
};


namespace parts {

    /// What a state keeps of a design: its view, and where the configuration counts, the count
    /// it was taken up at.
    template <typename C, std::size_t Paths>
    struct latch {
        const C*                         table;  ///< the design's table
        std::array<std::uint32_t, Paths> counts; ///< its counts
#if SKETCH3_SERIAL != 0
        std::uint32_t serial; ///< the configuration's count when it was taken up
#endif
    };

    /// Where a spread sum stands: its design's older terms and their share, and the next term.
    struct cursor {
        std::uint32_t terms;   ///< the older terms of a hop, held to the ring
        std::uint32_t whole;   ///< terms / Spread
        std::uint32_t part;    ///< terms % Spread
        std::uint32_t done;    ///< the terms of the hop in progress summed so far
        std::uint32_t at_o;    ///< the output the next term is of
        std::uint32_t at_i;    ///< its input
        std::uint32_t at_p;    ///< its partition, or 0 before its path is opened
        std::uint32_t at_base; ///< the partitions ahead of that path in the table
        std::uint32_t fresh;   ///< 1 while output `at_o`'s sum has no term
    };

    /// A stage that fades: the design the hop in progress is faded from, while it is.
    template <typename C, std::size_t Paths, bool Fades>
    struct fade_storage {
        latch<C, Paths> from;   ///< the design the last completed hop was made by
        std::uint32_t   fading; ///< 1 while the hop in progress is a fade
    };

    template <typename C, std::size_t Paths>
    struct fade_storage<C, Paths, false> {};

    /// The partial sums of the hop in progress, and how far they have come.
    template <typename C, std::size_t Frames, bool Spread>
    struct spread_storage {
        std::array<C, Frames> partial; ///< each output's sum so far, Hop + 1 bins each
        cursor                at;      ///< the next term
    };

    template <typename C, std::size_t Frames>
    struct spread_storage<C, Frames, false> {};

} // namespace parts


/// An FIR from each of `In` channels to each of `Out`, each path's response of any length, by
/// uniformly partitioned overlap-save in hops of `Hop` frames: the second sketch's stage, whose
/// arithmetic it has, with a design taken up at a hop's first frame alone. `Spread` is where a
/// hop's work falls: 0, all of it on the call that completes the hop; or a count of frames from 1
/// to Hop by whose arrival every older term of the hop has been summed. `Change` is what a design
/// taken up does to the hop that begins with it.
template <typename S, std::size_t In, std::size_t Out, std::size_t Hop, std::size_t Spread = 0,
          change Change = change::step>
class partitioned_fir {
  public:
    using input_port  = catenae::port<S, In>;                             ///< what it reads
    using output_port = catenae::port<S, Out>;                            ///< what it writes
    using design_type = sketch2::partitioned_fir_design<S, In, Out, Hop>; ///< what it runs: the second sketch's
    using spec_type   = typename design_type::spec_type;                  ///< what its designer takes
    using value_type  = catenae::storage_t<S>;                            ///< a sample
    using bin_type    = catenae::complex<value_type>;                     ///< a bin

  private:
    static constexpr std::size_t   k_bins    = Hop + 1;
    static constexpr std::size_t   k_paths   = In * Out;
    static constexpr bool          k_spreads = Spread != 0;
    static constexpr bool          k_fades   = Change == change::fade;
    static constexpr std::uint32_t k_divisor = catenae::narrow<std::uint32_t>(Spread == 0 ? 1 : Spread);
    static constexpr std::size_t   k_scratch = catenae::fft_scratch_size<S>(2 * Hop);
    using scratch_type                       = typename catenae::fft_plan<S>::scratch_type;
    using latch_type                         = parts::latch<bin_type, k_paths>;

    static_assert(Spread <= Hop, "sketch: the frames a hop's older partitions are spread over are at most the hop");

    /// A design as the sums read it: its table and its counts.
    struct source {
        const bin_type*      table;
        const std::uint32_t* counts;
    };

  public:
    using backing_value = bin_type; ///< one value of the backing: a bin

    static constexpr catenae::ratio rate_ratio{1, 1};                                              ///< 1:1
    static constexpr std::size_t    input_group = Hop;                                             ///< a hop
    static constexpr catenae::ratio max_shortfall{catenae::narrow<std::uint32_t>(Hop - 1), 1};     ///< waiting
    static constexpr catenae::ratio max_lead{0, 1};                                                ///< never ahead
    static constexpr std::size_t    output_quantum    = Hop;                                       ///< a hop whole
    static constexpr bool           is_in_place       = false;                                     ///< it bursts
    static constexpr bool           has_exact_latency = false; ///< a response's delay is its content

    static constexpr std::size_t inputs  = In;      ///< the input's channels
    static constexpr std::size_t outputs = Out;     ///< the output's channels
    static constexpr std::size_t hop     = Hop;     ///< frames a hop
    static constexpr std::size_t bins    = Hop + 1; ///< bins a spectrum
    static constexpr std::size_t spread  = Spread;  ///< the frames the older terms are spread over
    static constexpr bool        fades   = k_fades; ///< whether a design taken up is faded to

    /// What one instance remembers: the view of its backing, the segment, and the design its hop
    /// was begun with (in a faded hop, the two).
    struct state {
        bin_type*                        ring;     ///< In x bound spectra
        std::uint32_t                    bound;    ///< the spectra a channel
        std::uint32_t                    newest;   ///< the newest spectrum's slot
        std::uint32_t                    count;    ///< the frames in `held`
        std::array<value_type, In * Hop> held;     ///< this hop so far, interleaved
        std::array<value_type, In * Hop> previous; ///< the hop before, by channel
        latch_type                       to;       ///< the design taken up at the last hop's first frame
        parts::fade_storage<bin_type, In * Out, k_fades>                 fade;   ///< the design a faded hop is faded from
        parts::spread_storage<bin_type, Out * (Hop + 1), k_spreads>            first;  ///< the hop's sum; in a faded hop the old design's
        parts::spread_storage<bin_type, Out * (Hop + 1), k_spreads && k_fades> second; ///< in a faded hop, the new design's
    };

    /// What a call needs: one frame, one channel at a time, and the transforms' scratch.
    using workspace = sketch2::parts::frame_workspace<bin_type, Hop + 1, scratch_type, k_scratch>;

    /// A partitioned FIR running `design`.
    explicit constexpr partitioned_fir(const design_type& design) noexcept
    : m_design(design)
#if SKETCH3_SERIAL != 0
    , m_serial(0)
#endif
    {
    }

    /// The stage of the design `design_type::from_spec(spec, table, scratch)` makes, in the
    /// stage's own type, or the designer's status. Outside the audio path.
    static catenae::expected<partitioned_fir, catenae::status>
    from_spec(const spec_type& spec, catenae::span<bin_type> table,
              catenae::span<scratch_type, design_type::scratch_size> scratch) noexcept {
        return catenae::made<partitioned_fir>(design_type::from_spec(spec, table, scratch));
    }

    /// The design the configuration holds: the one a state takes up at its next hop's first frame.
    constexpr const design_type& design() const noexcept {
        return m_design;
    }

    /// A new design. Between calls only. It writes the configuration and nothing else: a state
    /// takes it up where its next hop begins, so a design set with frames of a hop gathered waits
    /// for that hop to be out, at most Hop - 1 frames, and one set again while it waits is never
    /// read.
    constexpr void set_design(const design_type& design) noexcept {
        m_design = design;
#if SKETCH3_SERIAL != 0
        ++m_serial; // modulo 2^32
#endif
    }

#if SKETCH3_SERIAL != 0
    /// The count of set_design() calls, modulo 2^32.
    constexpr std::uint32_t serial() const noexcept {
        return m_serial;
    }
#endif

    /// The values a ring bound for `most_partitions` holds, saturating.
    static constexpr std::size_t backing_size_for(std::size_t most_partitions) noexcept {
        return design_type::template ring_size_for<std::size_t>(most_partitions);
    }

    /// The values one state's ring holds: In channels of the design's `most_partitions` spectra.
    constexpr std::size_t backing_size() const noexcept {
        return backing_size_for(m_design.most_partitions());
    }

    /// Binds the ring, as many spectra a channel as `ring` holds, and brings it and the state
    /// to rest: silence before, nothing gathered, the configuration's design taken up, so a
    /// design that waited is the first hop's, whole, and nothing is faded.
    void reset(state& st, catenae::span<backing_value> ring) const noexcept {
        st       = state{};
        st.ring  = ring.data();
        st.bound = catenae::narrow<std::uint32_t>(ring.size() / (In * k_bins));
        catenae::check_audit(st.bound >= 1u, catenae::check::invariant);
        for (backing_value& v : ring) {
            v = backing_value{};
        }
        st.to = latch_of_design();
    }

    /// The frames into the hop; each hop, when its last frame arrives, out whole. The
    /// configuration's design is read where a hop's first frame arrives, and nowhere else.
    std::size_t run(state& st, workspace& ws, catenae::span<const value_type> in,
                    catenae::span<value_type> out) const noexcept {
        const std::size_t frames = in.size() / In;
        catenae::check_audit(st.ring != nullptr && st.bound >= 1u, catenae::check::invariant);
        catenae::check_audit(st.count < Hop && st.newest < st.bound, catenae::check::invariant);
        catenae::check_audit(out.size() >= outputs_for(st, frames) * Out, catenae::check::index_out_of_range);
#if SKETCH3_SERIAL != 0
        recount(st);
#endif
        const value_type* from    = in.data();
        value_type* const to      = out.data();
        std::size_t       count   = st.count;
        std::size_t       left    = frames;
        std::size_t       written = 0;
        while (left > 0) {
            if (count == 0) {
                begin(st); // a hop's first frame: here alone a design is taken up
            }
            const std::size_t take = std::min(left, Hop - count);
            std::copy(from, from + take * In, st.held.data() + count * In);
            from += take * In;
            left -= take;
            count += take;
            if (count == Hop) {
                complete(st, ws, to + written * Out);
                written += Hop;
                count = 0;
            }
            else {
                if constexpr (k_spreads) {
                    advance(st, first_source(st), st.first.at, st.first.partial.data(), due(st.first.at, count));
                    if constexpr (k_fades) {
                        if (st.fade.fading != 0u) {
                            advance(st, source_of(st.to), st.second.at, st.second.partial.data(),
                                    due(st.second.at, count));
                        }
                    }
                }
            }
        }
        st.count = catenae::narrow<std::uint32_t>(count);
        return written;
    }

    /// Whether the state will read the configuration's design alone: false from a set_design()
    /// of another view while a design the state holds may still be read, whose table must stand
    /// until then. Step: until the hop in progress is out; with no frame of a hop gathered, true
    /// at once. Fade: until the hop that is faded to the configuration's design is out, which is
    /// the hop after the one in progress where frames of a hop were gathered when it was set.
    bool settled(const state& st) const noexcept {
        bool result = same_view(st.to);
        if constexpr (k_fades) {
            result = result && st.fade.fading == 0u;
        }
        else {
            result = result || st.count == 0u;
        }
        return result;
    }

    /// Whole hops: what the frames so far and n more complete.
    static constexpr std::size_t outputs_for(const state& st, std::size_t n) noexcept {
        return (st.count + n) / Hop * Hop;
    }

    /// The frames that complete enough hops for k.
    static constexpr std::size_t frames_needed(const state& st, std::size_t k) noexcept {
        return k == 0 ? 0 : (k + Hop - 1) / Hop * Hop - st.count;
    }

    /// From any state: up to Hop - 1 frames gathered, then n.
    static constexpr std::size_t max_outputs_for(std::size_t n) noexcept {
        return (Hop - 1 + n) / Hop * Hop;
    }

    /// From rest, a hop is written when its last frame arrives.
    static constexpr std::size_t outputs_from_rest(std::size_t n) noexcept {
        return n / Hop * Hop;
    }

    /// Nominally none, the waiting for a hop apart: a response's own delay is its content.
    catenae::stage_latency latency() const noexcept {
        return {0.0f, 0.0f};
    }

    /// (P + 1) Hop - 1, P the design's longest path in partitions. Saturating.
    std::size_t tail_frames() const noexcept {
        const std::size_t hops = sketch2::saturating_sum<std::size_t>(m_design.longest_partitions(), 1u);
        return sketch2::saturating_product<std::size_t>(hops, Hop) - 1u;
    }

    /// The same.
    std::size_t practical_tail_frames() const noexcept {
        return tail_frames();
    }

    /// None: segments of zeros transform to zero.
    float flush_residue() const noexcept {
        return 0.0f;
    }

    /// The terms of a hop's sum past each path's first partition, for a state bound for the
    /// design: what the spread placement sums before the hop completes.
    std::uint32_t older_terms() const noexcept {
        std::uint32_t terms = 0;
        for (const std::uint32_t n : m_design.counts()) {
            terms += n >= 2u ? n - 1u : 0u;
        }
        return terms;
    }

    /// Spread, for a state bound for the design: the older terms summed by the time `count`
    /// frames of a hop are gathered, `count` below Hop. Not spread, 0: they wait for the hop.
    std::uint32_t terms_due(std::size_t count) const noexcept {
        std::uint32_t result = 0;
        if constexpr (k_spreads) {
            const std::uint32_t terms = older_terms();
            result = sketch2::share_due<k_divisor>(sketch2::share_of<k_divisor>(terms), terms,
                                                   catenae::narrow<std::uint32_t>(count));
        }
        else {
            static_cast<void>(count);
        }
        return result;
    }

  private:
    /// A latched design, as the sums read it.
    static source source_of(const latch_type& held) noexcept {
        return source{held.table, held.counts.data()};
    }

    /// The design the hop's first sum is of: the hop's own; in a faded hop, the one faded from.
    static source first_source(const state& st) noexcept {
        source result = source_of(st.to);
        if constexpr (k_fades) {
            if (st.fade.fading != 0u) {
                result = source_of(st.fade.from);
            }
        }
        return result;
    }

    /// The configuration's design, as a state keeps it.
    latch_type latch_of_design() const noexcept {
#if SKETCH3_SERIAL != 0
        return latch_type{m_design.data(), m_design.counts(), m_serial};
#else
        return latch_type{m_design.data(), m_design.counts()};
#endif
    }

    /// Whether a latch views what the configuration's design views.
    bool same_view(const latch_type& held) const noexcept {
        bool same = held.table == m_design.data();
        for (std::size_t path = 0; path < k_paths; ++path) {
            same = same && held.counts[path] == m_design.counts()[path];
        }
        return same;
    }

    /// A hop's first frame: the configuration's design is taken up. Step: it is the hop's. Fade:
    /// if its view is not the last hop's design's, the hop is faded from that design to it, and
    /// where the stage spreads both sums are begun here, so each is spread; a design of the same
    /// view is the same table, and nothing is faded.
    void begin(state& st) const noexcept {
        if constexpr (k_fades) {
            if (!same_view(st.to)) {
                st.fade.from   = st.to;
                st.to          = latch_of_design();
                st.fade.fading = 1;
                if constexpr (k_spreads) {
                    aim(st, source_of(st.fade.from), st.first.at);
                    aim(st, source_of(st.to), st.second.at);
                }
            }
            else {
#if SKETCH3_SERIAL != 0
                st.to.serial = m_serial;
#endif
                if constexpr (k_spreads) {
                    aim(st, source_of(st.to), st.first.at);
                }
            }
        }
        else {
            st.to = latch_of_design();
            if constexpr (k_spreads) {
                aim(st, source_of(st.to), st.first.at);
            }
        }
    }

#if SKETCH3_SERIAL != 0
    /// The measurement's: inside a hop, a set_design() counted since the hop's sums were begun
    /// means a table may have been written again in place, and the spread sums in hand are made
    /// again from the tables as they stand, the terms due on this call. With SKETCH3_SERIAL 1 only
    /// where the configuration's view is one the hop reads, which is all the second sketch's
    /// latch could tell; with 2 whatever it is. The hop's designs do not change.
    void recount(state& st) const noexcept {
        if constexpr (k_spreads) {
            if (st.count != 0u && st.to.serial != m_serial) {
                bool again = true;
#if SKETCH3_SERIAL == 1
                again = same_view(st.to);
                if constexpr (k_fades) {
                    again = again || (st.fade.fading != 0u && same_view(st.fade.from));
                }
#endif
                if (again) {
                    aim(st, first_source(st), st.first.at);
                    if constexpr (k_fades) {
                        if (st.fade.fading != 0u) {
                            aim(st, source_of(st.to), st.second.at);
                        }
                    }
                }
                st.to.serial = m_serial;
            }
        }
        else {
            static_cast<void>(st);
        }
    }
#endif

    /// Path (i, o)'s partitions, held to the spectra the state's ring holds.
    static std::uint32_t held_partitions(const state& st, const source& src, std::size_t i, std::size_t o) noexcept {
        const std::uint32_t n = src.counts[i * Out + o];
        return n < st.bound ? n : st.bound;
    }

    /// Input i's spectrum `age` hops behind the newest in the ring: age below the bound.
    static const bin_type* spectrum(const state& st, std::size_t i, std::size_t age) noexcept {
        const std::size_t newest = st.newest;
        const std::size_t slot   = newest >= age ? newest - age : newest + st.bound - age;
        return st.ring + (i * st.bound + slot) * k_bins;
    }

    /// One term of a sum into y: written, or added. The second sketch's compiled kernel.
    static void term(bin_type* y, const bin_type* h, const bin_type* x, bool first) noexcept {
        if (first) {
            sketch2::partitioned_fir_first(y, h, x, k_bins);
        }
        else {
            sketch2::partitioned_fir_add(y, h, x, k_bins);
        }
    }

    /// The forward over a frame, with the workspace's scratch where the engine takes some.
    template <typename Plan>
    static void forward(const Plan& plan, bin_type* frame, workspace& ws) noexcept {
        if constexpr (k_scratch > 0) {
            plan.forward(catenae::span<bin_type, k_bins>(frame, k_bins),
                         catenae::span<scratch_type, k_scratch>(ws.scratch));
        }
        else {
            static_cast<void>(ws);
            plan.forward(catenae::span<bin_type, k_bins>(frame, k_bins));
        }
    }

    /// The inverse, likewise. @return its exponent.
    template <typename Plan>
    static int inverse(const Plan& plan, bin_type* frame, workspace& ws) noexcept {
        int e = 0;
        if constexpr (k_scratch > 0) {
            e = plan.inverse(catenae::span<bin_type, k_bins>(frame, k_bins),
                             catenae::span<scratch_type, k_scratch>(ws.scratch));
        }
        else {
            static_cast<void>(ws);
            e = plan.inverse(catenae::span<bin_type, k_bins>(frame, k_bins));
        }
        return e;
    }

    /// The terms of every path's partitions p >= 1 of a design, held to the ring.
    static std::uint32_t older_terms(const state& st, const source& src) noexcept {
        std::uint32_t terms = 0;
        for (std::size_t o = 0; o < Out; ++o) {
            terms += older_terms_of(st, src, o);
        }
        return terms;
    }

    /// The terms of output o's partitions p >= 1.
    static std::uint32_t older_terms_of(const state& st, const source& src, std::size_t o) noexcept {
        std::uint32_t terms = 0;
        for (std::size_t i = 0; i < In; ++i) {
            const std::uint32_t n = held_partitions(st, src, i, o);
            terms += n >= 2u ? n - 1u : 0u;
        }
        return terms;
    }

    /// Spread: a cursor at the start of a hop's older terms of `src`, its share made again only
    /// where the count of terms is another: no division in a hop whose design is the last one's.
    static void aim(const state& st, const source& src, parts::cursor& c) noexcept {
        const std::uint32_t terms = older_terms(st, src);
        if (terms != c.terms) {
            const sketch2::share s = sketch2::share_of<k_divisor>(terms);
            c.whole                = s.whole;
            c.part                 = s.part;
            c.terms                = terms;
        }
        c.done    = 0;
        c.at_o    = 0;
        c.at_i    = 0;
        c.at_p    = 0;
        c.at_base = 0;
        c.fresh   = 1;
    }

    /// Spread: the terms summed by the time `count` frames of the hop are gathered, a function
    /// of the count and the design alone: all of them from `Spread` frames on.
    static std::uint32_t due(const parts::cursor& c, std::size_t count) noexcept {
        return sketch2::share_due<k_divisor>(sketch2::share{c.whole, c.part}, c.terms,
                                             catenae::narrow<std::uint32_t>(count));
    }

    /// Spread: sums the hop's older terms of `src` into `partial` until `target` of them are,
    /// output after output and an output's inputs ascending, each path from its oldest partition
    /// down to 1: the table's own order of paths, so a path's place is the counts walked. The
    /// hop's X[k - p] is the ring's spectrum p - 1 hops behind its newest.
    static void advance(const state& st, const source& src, parts::cursor& c, bin_type* partial,
                        std::uint32_t target) noexcept {
        catenae::check_audit(target <= c.terms, catenae::check::invariant);
        while (c.done < target) {
            while (c.at_p == 0u) { // the next path with partitions past its first: there is one
                catenae::check_audit(c.at_o < Out, catenae::check::invariant);
                const std::uint32_t n = held_partitions(st, src, c.at_i, c.at_o);
                if (n >= 2u) {
                    c.at_p = n - 1u;
                }
                else {
                    next_path(src, c);
                }
            }
            const bin_type* const h = src.table + (static_cast<std::size_t>(c.at_base) + c.at_p) * k_bins;
            term(partial + c.at_o * k_bins, h, spectrum(st, c.at_i, c.at_p - 1u), c.fresh != 0u);
            c.fresh = 0;
            --c.at_p;
            ++c.done;
            if (c.at_p == 0u) {
                next_path(src, c);
            }
        }
    }

    /// Spread: the cursor to the next path, an output's inputs and then the next output.
    static void next_path(const source& src, parts::cursor& c) noexcept {
        c.at_base += src.counts[c.at_i * Out + c.at_o];
        ++c.at_i;
        if (c.at_i == In) {
            c.at_i = 0;
            ++c.at_o;
            c.fresh = 1;
        }
    }

    /// Output o's sum of `src` finished into y, the ring's newest spectra just made: not spread,
    /// its older terms first; then partition 0's, the inputs ascending. `base` is the partitions
    /// ahead of output o's first path in the table. @return whether the sum has a term.
    static bool finish(const state& st, const source& src, std::size_t base, std::size_t o, bin_type* y) noexcept {
        bool fresh = true;
        if constexpr (k_spreads) {
            fresh = older_terms_of(st, src, o) == 0u;
        }
        else {
            std::size_t at = base;
            for (std::size_t i = 0; i < In; ++i) {
                for (std::size_t p = held_partitions(st, src, i, o); p > 1; --p) {
                    term(y, src.table + (at + p - 1) * k_bins, spectrum(st, i, p - 1), fresh);
                    fresh = false;
                }
                at += src.counts[i * Out + o];
            }
        }
        std::size_t at = base;
        for (std::size_t i = 0; i < In; ++i) { // partition 0: the spectra just made
            if (held_partitions(st, src, i, o) >= 1u) {
                term(y, src.table + at * k_bins, spectrum(st, i, 0), fresh);
                fresh = false;
            }
            at += src.counts[i * Out + o];
        }
        return !fresh;
    }

    /// The partitions of output o's paths: what its sum moves the table's place by.
    static std::size_t partitions_of(const source& src, std::size_t o) noexcept {
        std::size_t sum = 0;
        for (std::size_t i = 0; i < In; ++i) {
            sum += src.counts[i * Out + o];
        }
        return sum;
    }

    /// The hop just completed: each input's segment transformed into the ring over its oldest
    /// spectrum, each output's sum finished and transformed back, out interleaved; in a faded
    /// hop, the old design's hop written and the new design's faded over it. Both designs are
    /// the state's, taken up at the hop's first frame: the configuration is not read.
    void complete(state& st, workspace& ws, value_type* to) const noexcept {
        constexpr std::size_t half   = Hop / 2;
        constexpr auto        plan   = catenae::fft_plan<S>::template of<2 * Hop>();
        const std::size_t     bound  = st.bound;
        const source          was    = first_source(st);
        const source          now    = source_of(st.to);
        bool                  fading = false;
        if constexpr (k_fades) {
            fading = st.fade.fading != 0u;
        }
        if constexpr (k_spreads) { // what the earlier calls left: all of it, in one call of a hop
            advance(st, was, st.first.at, st.first.partial.data(), st.first.at.terms);
            if constexpr (k_fades) {
                if (fading) {
                    advance(st, now, st.second.at, st.second.partial.data(), st.second.at.terms);
                }
            }
        }
        const std::size_t slot = st.newest + 1u == bound ? 0u : st.newest + 1u;
        for (std::size_t i = 0; i < In; ++i) {
            bin_type* const         f      = st.ring + (i * bound + slot) * k_bins; // transformed where it is kept
            value_type* const       before = st.previous.data() + i * Hop;
            const value_type* const held   = st.held.data() + i; // every In-th
            for (std::size_t n = 0; n < half; ++n) {             // {x[2n], x[2n + 1]}, the segment
                f[n]        = bin_type{before[2 * n], before[2 * n + 1]};
                f[half + n] = bin_type{held[2 * n * In], held[(2 * n + 1) * In]};
            }
            for (std::size_t j = 0; j < Hop; ++j) {
                before[j] = held[j * In];
            }
            forward(plan, f, ws);
        }
        st.newest            = catenae::narrow<std::uint32_t>(slot);
        std::size_t base_was = 0;
        std::size_t base_now = 0;
        for (std::size_t o = 0; o < Out; ++o) {
            bin_type* y = ws.frame.data();
            if constexpr (k_spreads) {
                y = st.first.partial.data() + o * k_bins;
            }
            if (finish(st, was, base_was, o, y)) {
                const int e = inverse(plan, y, ws); // 2/N, so 2^-e, is in the table
                catenae::check_audit(e == 1, catenae::check::invariant);
                for (std::size_t n = 0; n < half; ++n) { // the segment's last Hop samples
                    to[2 * n * Out + o]       = y[half + n].re;
                    to[(2 * n + 1) * Out + o] = y[half + n].im;
                }
            }
            else { // no path to this output
                for (std::size_t n = 0; n < Hop; ++n) {
                    to[n * Out + o] = value_type{};
                }
            }
            base_was += partitions_of(was, o);
            if constexpr (k_fades) {
                if (fading) {
                    bin_type* z = ws.frame.data();
                    if constexpr (k_spreads) {
                        z = st.second.partial.data() + o * k_bins;
                    }
                    if (finish(st, now, base_now, o, z)) {
                        const int e = inverse(plan, z, ws);
                        catenae::check_audit(e == 1, catenae::check::invariant);
                    }
                    else {
                        for (std::size_t n = 0; n < half; ++n) {
                            z[half + n] = bin_type{};
                        }
                    }
                    sketch2::partitioned_fir_fade(to + o, Out, z + half, Hop);
                    base_now += partitions_of(now, o);
                }
            }
        }
        if constexpr (k_fades) {
            st.fade.fading = 0; // the design faded from is read no more
        }
    }

    design_type m_design;
#if SKETCH3_SERIAL != 0
    std::uint32_t m_serial; ///< the count of set_design() calls, modulo 2^32
#endif
};


SKETCH3_END_NAMESPACE


namespace catenae {

    template <typename S, std::size_t In, std::size_t Out, std::size_t Hop, std::size_t Spread,
              sketch3::change Change>
    struct is_stage<sketch3::partitioned_fir<S, In, Out, Hop, Spread, Change>> : std::true_type {};

    /// The stage views its design's table; its state views the backing besides.
    template <typename S, std::size_t In, std::size_t Out, std::size_t Hop, std::size_t Spread,
              sketch3::change Change>
    struct holds_view<sketch3::partitioned_fir<S, In, Out, Hop, Spread, Change>> : std::true_type {};

} // namespace catenae

#endif // CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_THIRD_PARTITIONED_FIR_SKETCH3_H

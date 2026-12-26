// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/structures): other structures for the same convolution,
// set beside the draft's, over catenae's public surface, each written as an author outside the
// library writes a stage (docs/contracts/outside.md). Nothing in the library builds on it;
// README.md says what each is and what was measured.
//
//   structures::stage<Structure>       the stage: it gathers hops and latches designs
//   structures::products_kept<S, In, Out, Hop, Change>
//                                      A: a ring of output spectra being summed
//   structures::padded<S, In, Out, Hop, Change, Tail>
//                                      B: hops followed by zeros, overlap-add
//   structures::strided<S, In, Out, Hop, M, Change>
//                                      C: partitions of M Hop taps, a ring read at every M-th hop
//   structures::along<S, In, Out, Hop, M, Change>
//                                      S1: a second transform, of 2 M hops, along each bin's hops
//
// The draft's structure is third/partitioned_fir_sketch3.h's stage with Spread 0 ("P0" below), read
// from there and not changed, and strided<..., 1> is the same arithmetic in this header's frame.
// The design of products_kept and of padded is P0's own, its table bit for bit. The terms of a sum
// are the second sketch's compiled kernel, whose first and add are the first sketch's
// (partitioned_fir_kernel.cpp).
//
// What every stage here shares with P0: a hop's work falls in the call that completes the hop; a
// design set between calls is taken up at a hop's first frame alone, and settled() says when no
// table but the configuration's design's can still be read; change::step writes that hop with the
// new design as the structure can, change::fade fades from the old design to the new one over the
// hop.

#ifndef CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_STRUCTURES_STRUCTURES_H
#define CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_STRUCTURES_STRUCTURES_H

#include "catenae/fft.h"
#include "catenae/stage.h"
#include "partitioned_fir_sketch3.h"

// The names carry the check level's word and the FFT back ends', as the sketches beside this do.
#define STRUCTURES_BEGIN_NAMESPACE                                                                 \
    namespace structures {                                                                         \
        inline namespace CATENAE_CHECKS_NAMESPACE {                                                \
            inline namespace CATENAE_FFT_NAMESPACE {

#define STRUCTURES_END_NAMESPACE                                                                   \
    }                                                                                              \
    }                                                                                              \
    }

namespace structures {

    using catenae::operator|;
    using sketch3::change;

} // namespace structures


STRUCTURES_BEGIN_NAMESPACE


// The compiled kernel (structures_kernel.cpp), at contraction off and scalar under GCC, as the
// sketches' is.

/// y[n] = x[n stride] w[n], w[n] = (n + 1) / hop, for n below `hop`, 2n in y[n].re and 2n + 1 in
/// y[n].im: what a faded hop puts through the new design.
void rising(catenae::complex<float>* y, const float* x, std::size_t stride,
            std::size_t hop) noexcept;
void rising(catenae::complex<double>* y, const double* x, std::size_t stride,
            std::size_t hop) noexcept;

/// y[n] = x[n stride] - x[n stride] w[n]: what a faded hop puts through the old design.
void falling(catenae::complex<float>* y, const float* x, std::size_t stride,
             std::size_t hop) noexcept;
void falling(catenae::complex<double>* y, const double* x, std::size_t stride,
             std::size_t hop) noexcept;

/// The two halves of an overlap-add joined as spectra: y[b] + (-1)^b tail[b] into y, and what y
/// held into tail, for b below `bins`.
void join(catenae::complex<float>* y, catenae::complex<float>* tail, std::size_t bins) noexcept;
void join(catenae::complex<double>* y, catenae::complex<double>* tail, std::size_t bins) noexcept;

/// A complex transform of `length` (8, 16 or 32) along the rows of each of `width` columns: row r
/// is the `width` values at rows[r]; the result is written to y, `length` rows of `width`, its
/// frequencies in the order short_inverse_late() reads, which is not their own. The rows may be
/// y's.
void short_forward(catenae::complex<float>* y, const catenae::complex<float>* const* rows,
                   std::size_t length, std::size_t width) noexcept;
void short_forward(catenae::complex<double>* y, const catenae::complex<double>* const* rows,
                   std::size_t length, std::size_t width) noexcept;

/// The inverse, times `length`, of what short_forward() wrote, the later `length` / 2 rows alone:
/// row length / 2 + j to rows[j]. y is overwritten.
void short_inverse_late(catenae::complex<float>* const* rows, catenae::complex<float>* y,
                        std::size_t length, std::size_t width) noexcept;
void short_inverse_late(catenae::complex<double>* const* rows, catenae::complex<double>* y,
                        std::size_t length, std::size_t width) noexcept;


namespace parts {

    /// What a state keeps of a design.
    template <typename C, std::size_t Paths>
    struct latch {
        const C*                         table;  ///< the design's table
        std::array<std::uint32_t, Paths> counts; ///< its counts
    };

    /// The design a hop is faded from, where a stage fades.
    template <typename C, std::size_t Paths, bool Fades>
    struct from_storage {
        latch<C, Paths> from; ///< the design the last completed hop was made by
    };

    template <typename C, std::size_t Paths>
    struct from_storage<C, Paths, false> {};

    /// A design as the sums read it.
    template <typename C>
    struct source {
        const C*             table;
        const std::uint32_t* counts;
    };

    /// One term of a sum into y: written, or added.
    template <typename C>
    void term(C* y, const C* h, const C* x, std::size_t bins, bool first) noexcept {
        if (first) {
            sketch2::partitioned_fir_first(y, h, x, bins);
        }
        else {
            sketch2::partitioned_fir_add(y, h, x, bins);
        }
    }

    /// Where a ring's place `age` behind `newest` is, of `size` places: age below `size`.
    constexpr std::size_t behind(std::size_t newest, std::size_t age, std::size_t size) noexcept {
        return newest >= age ? newest - age : newest + size - age;
    }

    /// The place after `at` in a ring of `size`.
    constexpr std::size_t after(std::size_t at, std::size_t size) noexcept {
        return at + 1u == size ? 0u : at + 1u;
    }

    /// The partitions ahead of each path in a packed table: the paths of output 0 first, an
    /// output's inputs ascending.
    template <std::size_t In, std::size_t Out, typename Room>
    std::array<std::size_t, In * Out> offsets(const std::uint32_t* counts, Room room) noexcept {
        std::array<std::size_t, In * Out> at{};
        std::size_t                       sum = 0;
        for (std::size_t o = 0; o < Out; ++o) {
            for (std::size_t i = 0; i < In; ++i) {
                at[i * Out + o] = sum;
                sum += room(counts[i * Out + o]);
            }
        }
        return at;
    }

} // namespace parts


/// A design that views a packed table of another shape than P0's: a pointer, each path's count of
/// partitions, and the most partitions a state is bound for. `Layout` says how many taps a
/// partition has, how many bins a path's part of the table takes, and how it is made. The designer
/// works in the stage's own type, through one frame of bins.
template <typename Layout>
class design {
  public:
    using layout_type = Layout;
    using value_type  = typename Layout::value_type;
    using bin_type    = catenae::complex<value_type>;
    using counts_type = std::array<std::uint32_t, Layout::paths>;
    using spec_type = typename Layout::spec_type; ///< P0's: each path's taps, and `most_partitions`

    static constexpr std::size_t paths        = Layout::paths;
    static constexpr std::size_t taps         = Layout::partition; ///< taps a partition
    static constexpr std::size_t scratch_size = Layout::scratch; ///< the bins from_spec() works in

    static constexpr std::size_t partitions_for(std::size_t n) noexcept {
        return n / taps + (n % taps != 0 ? 1u : 0u);
    }

    /// The bins a table holds for responses of these counts of taps.
    static constexpr std::size_t table_size_for(const std::array<std::size_t, paths>& n) noexcept {
        std::size_t sum = 0;
        for (const std::size_t v : n) {
            sum += Layout::path_bins(partitions_for(v));
        }
        return sum;
    }

    /// The design of `spec`, its table written into `table`. It refuses a tap that is not finite
    /// (`invalid_argument`), and a `most_partitions` that is not 0 and below the longest path's, a
    /// `table` too short and a bin that does not fit (`out_of_range`).
    static catenae::expected<design, catenae::status>
    from_spec(const spec_type& spec, catenae::span<bin_type> table,
              catenae::span<bin_type, scratch_size> frame) noexcept {
        counts_type                    counts{};
        std::array<std::size_t, paths> lengths{};
        std::uint32_t                  longest = 0;
        for (std::size_t path = 0; path < paths; ++path) {
            for (const value_type v : spec.responses[path]) {
                if (!sketch2::is_finite(v)) {
                    return catenae::unexpected(catenae::status::invalid_argument);
                }
            }
            lengths[path] = spec.responses[path].size();
            counts[path]  = catenae::narrow<std::uint32_t>(partitions_for(lengths[path]));
            longest       = counts[path] > longest ? counts[path] : longest;
        }
        const std::uint32_t most = spec.most_partitions == 0u ? longest : spec.most_partitions;
        const std::size_t   size = table_size_for(lengths);
        if (most < longest || table.size() < size) {
            return catenae::unexpected(catenae::status::out_of_range);
        }
        const auto at =
            parts::offsets<Layout::inputs, Layout::outputs>(counts.data(), Layout::path_bins);
        for (std::size_t path = 0; path < paths; ++path) {
            Layout::fill(table.data() + at[path], spec.responses[path], counts[path], frame.data());
        }
        bool fits = true;
        for (const bin_type& v : table.first(size)) {
            fits = fits && sketch2::is_finite(v.re) && sketch2::is_finite(v.im);
        }
        if (!fits) {
            return catenae::unexpected(catenae::status::out_of_range);
        }
        return design(table.data(), counts, most, longest);
    }

    constexpr const bin_type* data() const noexcept {
        return m_table;
    }

    constexpr const counts_type& counts() const noexcept {
        return m_counts;
    }

    constexpr std::uint32_t longest_partitions() const noexcept {
        return m_longest;
    }

    constexpr std::uint32_t most_partitions() const noexcept {
        return m_most;
    }

  private:
    constexpr design(const bin_type* table, const counts_type& counts, std::uint32_t most,
                     std::uint32_t longest) noexcept
    : m_table(table)
    , m_counts(counts)
    , m_most(most)
    , m_longest(longest) {}

    const bin_type* m_table;   ///< the caller's table, packed
    counts_type     m_counts;  ///< each path's partitions
    std::uint32_t   m_most;    ///< the most partitions a state is bound for
    std::uint32_t   m_longest; ///< the longest path's partitions
};


namespace parts {

    /// One partition's taps, and zeros to `N`, through the own transform in place, times 2 / N.
    template <std::size_t N, typename S, typename V>
    void partition_spectrum(catenae::complex<V>* f, catenae::span<const V> taps, std::size_t first,
                            std::size_t most) noexcept {
        constexpr std::size_t bins = N / 2 + 1;
        for (std::size_t b = 0; b < bins; ++b) {
            f[b] = catenae::complex<V>{};
        }
        const std::size_t n = std::min(most, taps.size() - first);
        for (std::size_t k = 0; k < n; ++k) {
            (k % 2 == 0 ? f[k / 2].re : f[k / 2].im) = taps[first + k];
        }
        catenae::fft_plan<S>::template of<N>().forward(
            catenae::span<catenae::complex<V>, bins>(f, bins));
        for (std::size_t b = 0; b < bins; ++b) {
            f[b] = catenae::complex<V>{f[b].re / static_cast<V>(N / 2),
                                       f[b].im / static_cast<V>(N / 2)};
        }
    }

    /// What the four structures ask of a format and a shape.
    template <typename S, std::size_t In, std::size_t Out, std::size_t Hop, std::size_t N>
    struct shape {
        static_assert(std::is_same<S, float>::value || std::is_same<S, double>::value,
                      "structures: float or double");
        static_assert(In >= 1 && Out >= 1, "structures: an input and an output");
        static_assert(Hop % 2 == 0 && catenae::fft_accepts_constant<S>(N),
                      "structures: the segment is a length the format's constant FFT plan takes");
        static_assert(catenae::fft_scratch_size<S>(N) == 0,
                      "structures: over the library's own engines alone, which take no scratch");

        using sample      = S;
        using value_type  = catenae::storage_t<S>;
        using bin_type    = catenae::complex<value_type>;
        using source_type = source<bin_type>;
        using spec_type   = sketch2::partitioned_fir_spec<S, In, Out>;

        static constexpr std::size_t inputs  = In;
        static constexpr std::size_t outputs = Out;
        static constexpr std::size_t hop     = Hop;
        static constexpr std::size_t paths   = In * Out;
        static constexpr std::size_t segment = N;
        static constexpr std::size_t bins    = N / 2 + 1;

        static void forward(bin_type* f) noexcept {
            catenae::fft_plan<S>::template of<N>().forward(catenae::span<bin_type, bins>(f, bins));
        }

        static void inverse(bin_type* f) noexcept {
            const int e = catenae::fft_plan<S>::template of<N>().inverse(
                catenae::span<bin_type, bins>(f, bins));
            catenae::check_audit(e == 1, catenae::check::invariant);
        }

        /// Output o's hop from the Hop frames at y, 2n in y[n].re.
        static void write(value_type* to, std::size_t o, const bin_type* y) noexcept {
            for (std::size_t n = 0; n < Hop / 2; ++n) {
                to[2 * n * Out + o]       = y[n].re;
                to[(2 * n + 1) * Out + o] = y[n].im;
            }
        }

        static void silence(value_type* to, std::size_t o) noexcept {
            for (std::size_t n = 0; n < Hop; ++n) {
                to[n * Out + o] = value_type{};
            }
        }

        /// Input i's hop at f, 2n in f[n].re.
        static void gather(bin_type* f, const value_type* held, std::size_t i) noexcept {
            for (std::size_t n = 0; n < Hop / 2; ++n) {
                f[n] = bin_type{held[2 * n * In + i], held[(2 * n + 1) * In + i]};
            }
        }

        static void clear(bin_type* f, std::size_t n) noexcept {
            for (std::size_t k = 0; k < n; ++k) {
                f[k] = bin_type{};
            }
        }
    };

} // namespace parts


/// A. Products kept: hop k's spectrum of each input, the hop followed by Hop zeros, is multiplied
/// by every partition p and added into the slot of the output's hop k + p; hop k's slot, which then
/// holds its whole sum, is transformed back, its first half added to the tail kept from the hop
/// before, its second half the next tail. The ring is Out x B spectra. A fade is of the input: the
/// hop times a falling ramp through the old design and times the rising one through the new.
template <typename S, std::size_t In, std::size_t Out, std::size_t Hop,
          change Change = change::step>
struct products_kept : parts::shape<S, In, Out, Hop, 2 * Hop> {
    using base        = parts::shape<S, In, Out, Hop, 2 * Hop>;
    using design_type = sketch2::partitioned_fir_design<S, In, Out, Hop>;
    using value_type  = typename base::value_type;
    using bin_type    = typename base::bin_type;
    using source_type = typename base::source_type;
    using base::bins;

    static constexpr change how        = Change;
    static constexpr bool   notes      = false; ///< a step need not know that the design is another
    static constexpr bool   ring_rests = false; ///< a reset leaves the ring as it is

    struct memory {
        std::uint32_t at; ///< this hop's slot
        std::array<std::uint32_t, Out>
            filled; ///< the slots from `at` on that hold a sum's part, an output
        std::array<value_type, Out * Hop> tail; ///< the last hop's second half, by output
    };

    struct workspace {
        std::array<bin_type, bins> frame; ///< one input's spectrum
    };

    static constexpr std::size_t backing_size_for(std::size_t most) noexcept {
        return Out * (most == 0 ? 1u : most) * bins;
    }

    static constexpr std::size_t bound_of(std::size_t size) noexcept {
        return size / (Out * bins);
    }

    /// The bound's, and not the design's: after an exchange the old response still rings.
    static constexpr std::size_t tail_hops(const design_type& d) noexcept {
        return (d.most_partitions() == 0u ? std::size_t{1} : d.most_partitions()) + 1u;
    }

    static void complete(memory& own, bin_type* ring, std::size_t bound, workspace& ws,
                         const value_type* held, value_type* to, const source_type& was,
                         const source_type& now, bool changed) noexcept {
        bin_type* const f = ws.frame.data();
        if (Change == change::fade && changed) {
            for (std::size_t i = 0; i < In; ++i) {
                falling(f, held + i, In, Hop);
                push(own, ring, bound, f, was, i);
                rising(f, held + i, In, Hop);
                push(own, ring, bound, f, now, i);
            }
        }
        else {
            for (std::size_t i = 0; i < In; ++i) {
                base::gather(f, held, i);
                push(own, ring, bound, f, now, i);
            }
        }
        for (std::size_t o = 0; o < Out; ++o) {
            value_type* const tail = own.tail.data() + o * Hop;
            if (own.filled[o] == 0u) { // no part of a sum: the tail alone
                for (std::size_t n = 0; n < Hop; ++n) {
                    to[n * Out + o] = tail[n];
                    tail[n]         = value_type{};
                }
                continue;
            }
            bin_type* const y = ring + (o * bound + own.at) * bins;
            base::inverse(y);
            for (std::size_t n = 0; n < Hop / 2; ++n) {
                to[2 * n * Out + o]       = y[n].re + tail[2 * n];
                to[(2 * n + 1) * Out + o] = y[n].im + tail[2 * n + 1];
                tail[2 * n]               = y[Hop / 2 + n].re;
                tail[2 * n + 1]           = y[Hop / 2 + n].im;
            }
            --own.filled[o];
        }
        own.at = catenae::narrow<std::uint32_t>(parts::after(own.at, bound));
    }

  private:
    /// Input i's hop at f through every partition of `src`, into the slots ahead.
    static void push(memory& own, bin_type* ring, std::size_t bound, bin_type* f,
                     const source_type& src, std::size_t i) noexcept {
        base::clear(f + Hop / 2, Hop / 2);
        base::forward(f);
        const auto at =
            parts::offsets<In, Out>(src.counts, [](std::uint32_t n) { return std::size_t{n}; });
        for (std::size_t o = 0; o < Out; ++o) {
            const std::size_t   n    = std::min<std::size_t>(src.counts[i * Out + o], bound);
            const bin_type*     h    = src.table + at[i * Out + o] * bins;
            std::size_t         slot = own.at;
            const std::uint32_t full = own.filled[o];
            for (std::size_t p = 0; p < n; ++p) {
                parts::term(ring + (o * bound + slot) * bins, h, f, bins, p >= full);
                h += bins;
                slot = parts::after(slot, bound);
            }
            own.filled[o] = std::max(full, catenae::narrow<std::uint32_t>(n));
        }
    }
};


/// How a padded stage keeps what a hop's sum adds to the next hop.
enum class tail_as : std::uint8_t {
    samples, ///< the second half of the inverse
    bins,    ///< the sum itself, joined to the next hop's before the one inverse
};


/// B. Zero-padded hops: each hop of input followed by Hop zeros is transformed, the input spectra
/// are kept, and the sum over the partitions is transformed back whole, its second half added to
/// the next hop's first. A new design's step is exact because the tail is made again with it, from
/// the spectra still kept, before the newest overwrites the oldest; a fade is between that exact
/// output and the old design's.
template <typename S, std::size_t In, std::size_t Out, std::size_t Hop,
          change Change = change::step, tail_as Tail = tail_as::samples>
struct padded : parts::shape<S, In, Out, Hop, 2 * Hop> {
    using base        = parts::shape<S, In, Out, Hop, 2 * Hop>;
    using design_type = sketch2::partitioned_fir_design<S, In, Out, Hop>;
    using value_type  = typename base::value_type;
    using bin_type    = typename base::bin_type;
    using source_type = typename base::source_type;
    using base::bins;

    static constexpr change how   = Change;
    static constexpr bool   notes = true; ///< the tail is one design's, so a step makes it again
    static constexpr bool   ring_rests = true;

    static constexpr bool k_bins = Tail == tail_as::bins;

    /// A tail kept as bins is needed by the old design's sum after the newest spectrum is in, so to
    /// fade the ring holds one spectrum more an input, and the tail is made again after the
    /// forward.
    static constexpr std::size_t k_more = k_bins && Change == change::fade ? 1u : 0u;

    struct memory {
        std::uint32_t                  newest;  ///< the newest spectrum's slot
        std::array<std::uint32_t, Out> pending; ///< 1 where the tail of an output is not zero
        std::array<std::conditional_t<k_bins, bin_type, value_type>, Out*(k_bins ? bins : Hop)>
            tail; ///< by output
    };

    struct workspace {
        std::array<bin_type, bins> frame; ///< one output's sum, then its samples
    };

    static constexpr std::size_t backing_size_for(std::size_t most) noexcept {
        return In * ((most == 0 ? 1u : most) + k_more) * bins;
    }

    static constexpr std::size_t bound_of(std::size_t size) noexcept {
        return size / (In * bins);
    }

    /// The design's; one hop at least more where a hop may be a fade from another.
    static constexpr std::size_t tail_hops(const design_type& d) noexcept {
        const std::size_t p = d.longest_partitions();
        return (Change == change::fade && p == 0u ? 1u : p) + 1u;
    }

    static void complete(memory& own, bin_type* ring, std::size_t bound, workspace& ws,
                         const value_type* held, value_type* to, const source_type& was,
                         const source_type& now, bool changed) noexcept {
        const bool fading = Change == change::fade && changed;
        if constexpr (!k_bins) {
            bin_type* const y = ws.frame.data();
            for (std::size_t o = 0; changed && o < Out;
                 ++o) { // the ring's newest is the hop before's still
                value_type* const tail = own.tail.data() + o * Hop;
                if (fading) { // the old tail waits in the output's own place
                    for (std::size_t n = 0; n < Hop; ++n) {
                        to[n * Out + o] = tail[n];
                    }
                }
                own.pending[o] = sum(own, ring, bound, now, o, 0, y) ? 1u : 0u;
                if (own.pending[o] != 0u) {
                    base::inverse(y);
                }
                else {
                    base::clear(y, bins);
                }
                keep(tail, y);
            }
            push(own, ring, bound, held);
            for (std::size_t o = 0; o < Out; ++o) {
                value_type* const tail = own.tail.data() + o * Hop;
                if (fading && sum(own, ring, bound, was, o, 0, y)) {
                    base::inverse(y);
                    for (std::size_t n = 0; n < Hop / 2; ++n) {
                        to[2 * n * Out + o] += y[n].re;
                        to[(2 * n + 1) * Out + o] += y[n].im;
                    }
                }
                const bool some = sum(own, ring, bound, now, o, 0, y);
                if (some) {
                    base::inverse(y);
                }
                else if (own.pending[o] != 0u || fading) {
                    base::clear(y, bins);
                }
                else {
                    base::silence(to, o);
                    continue;
                }
                if (fading) {
                    for (std::size_t n = 0; n < Hop / 2; ++n) {
                        y[n] = bin_type{y[n].re + tail[2 * n], y[n].im + tail[2 * n + 1]};
                    }
                    sketch2::partitioned_fir_fade(to + o, Out, y, Hop);
                }
                else {
                    for (std::size_t n = 0; n < Hop / 2; ++n) {
                        to[2 * n * Out + o]       = y[n].re + tail[2 * n];
                        to[(2 * n + 1) * Out + o] = y[n].im + tail[2 * n + 1];
                    }
                }
                keep(tail, y);
                own.pending[o] = some ? 1u : 0u;
            }
        }
        else {
            for (std::size_t o = 0; changed && !fading && o < Out; ++o) {
                own.pending[o] = remade(own, ring, bound, now, o, 0) ? 1u : 0u;
            }
            push(own, ring, bound, held);
            for (std::size_t o = 0; o < Out; ++o) {
                if (fading) {
                    if (joined(own, ring, bound, ws, was, o)) {
                        base::write(to, o, ws.frame.data());
                    }
                    else {
                        base::silence(to, o);
                    }
                    own.pending[o] = remade(own, ring, bound, now, o, 1) ? 1u : 0u;
                    if (!joined(own, ring, bound, ws, now, o)) {
                        base::clear(ws.frame.data(), Hop / 2);
                    }
                    sketch2::partitioned_fir_fade(to + o, Out, ws.frame.data(), Hop);
                }
                else if (joined(own, ring, bound, ws, now, o)) {
                    base::write(to, o, ws.frame.data());
                }
                else {
                    base::silence(to, o);
                }
            }
        }
    }

  private:
    /// Each input's hop and Hop zeros, transformed into the ring over the oldest.
    static void push(memory& own, bin_type* ring, std::size_t bound,
                     const value_type* held) noexcept {
        const std::size_t slot = parts::after(own.newest, bound);
        for (std::size_t i = 0; i < In; ++i) {
            bin_type* const f = ring + (i * bound + slot) * bins;
            base::gather(f, held, i);
            base::clear(f + Hop / 2, Hop / 2);
            base::forward(f);
        }
        own.newest = catenae::narrow<std::uint32_t>(slot);
    }

    /// Output o's sum of `src` for the hop `ago` hops behind the ring's newest, in P0's order:
    /// every older partition, the inputs ascending, then partition 0. @return whether it has a
    /// term.
    static bool sum(const memory& own, const bin_type* ring, std::size_t bound,
                    const source_type& src, std::size_t o, std::size_t ago, bin_type* y) noexcept {
        const auto at =
            parts::offsets<In, Out>(src.counts, [](std::uint32_t n) { return std::size_t{n}; });
        const std::size_t most  = bound - k_more;
        bool              fresh = true;
        for (std::size_t older = 2; older-- > 0;) {
            for (std::size_t i = 0; i < In; ++i) {
                const std::size_t n = std::min<std::size_t>(src.counts[i * Out + o], most);
                for (std::size_t p = older != 0u ? n : std::min<std::size_t>(n, 1u); p-- > older;) {
                    parts::term(
                        y, src.table + (at[i * Out + o] + p) * bins,
                        ring + (i * bound + parts::behind(own.newest, p + ago, bound)) * bins, bins,
                        fresh);
                    fresh = false;
                }
            }
        }
        return !fresh;
    }

    static void keep(value_type* tail, const bin_type* y) noexcept {
        for (std::size_t n = 0; n < Hop / 2; ++n) {
            tail[2 * n]     = y[Hop / 2 + n].re;
            tail[2 * n + 1] = y[Hop / 2 + n].im;
        }
    }

    /// The hop before's sum made again into the tail. @return whether it has a term.
    static bool remade(memory& own, const bin_type* ring, std::size_t bound, const source_type& src,
                       std::size_t o, std::size_t ago) noexcept {
        bin_type* const tail = own.tail.data() + o * bins;
        const bool      some = sum(own, ring, bound, src, o, ago, tail);
        if (!some) {
            base::clear(tail, bins);
        }
        return some;
    }

    /// Output o's samples of `src`: its sum joined to the tail, which it becomes, and the one
    /// inverse.
    /// @return whether there is anything but silence.
    static bool joined(memory& own, const bin_type* ring, std::size_t bound, workspace& ws,
                       const source_type& src, std::size_t o) noexcept {
        bin_type* const y    = ws.frame.data();
        const bool      some = sum(own, ring, bound, src, o, 0, y);
        const bool      any  = some || own.pending[o] != 0u;
        if (any) {
            if (!some) {
                base::clear(y, bins);
            }
            join(y, own.tail.data() + o * bins, bins);
            base::inverse(y);
        }
        own.pending[o] = some ? 1u : 0u;
        return any;
    }
};


/// The table C reads: partitions of M Hop taps, each through a transform of (M + 1) Hop.
template <typename S, std::size_t In, std::size_t Out, std::size_t Hop, std::size_t M>
struct strided_layout : parts::shape<S, In, Out, Hop, (M + 1) * Hop> {
    using base       = parts::shape<S, In, Out, Hop, (M + 1) * Hop>;
    using value_type = typename base::value_type;
    using bin_type   = typename base::bin_type;

    static constexpr std::size_t partition = M * Hop;
    static constexpr std::size_t scratch   = 0; ///< a partition is transformed in its place

    static constexpr std::size_t path_bins(std::size_t count) noexcept {
        return count * base::bins;
    }

    static void fill(bin_type* slot, catenae::span<const value_type> taps, std::size_t count,
                     bin_type*) noexcept {
        for (std::size_t p = 0; p < count; ++p) {
            parts::partition_spectrum<base::segment, S>(slot + p * base::bins, taps, p * partition,
                                                        partition);
        }
    }
};


/// C. Partitions of M Hop taps in segments of (M + 1) Hop: a segment is this hop and the M before
/// it, one a hop; partition p meets the spectrum p M hops old; the last Hop of the inverse are the
/// hop. The ring keeps every hop's spectrum, and each hop reads one in M of them. M = 1 is P0.
template <typename S, std::size_t In, std::size_t Out, std::size_t Hop, std::size_t M = 3,
          change Change = change::step>
struct strided : parts::shape<S, In, Out, Hop, (M + 1) * Hop> {
    static_assert(M >= 1, "structures: a partition is a hop at least");

    using base        = parts::shape<S, In, Out, Hop, (M + 1) * Hop>;
    using design_type = design<strided_layout<S, In, Out, Hop, M>>;
    using value_type  = typename base::value_type;
    using bin_type    = typename base::bin_type;
    using source_type = typename base::source_type;
    using base::bins;

    static constexpr change how        = Change;
    static constexpr bool   notes      = false;
    static constexpr bool   ring_rests = true;

    struct memory {
        std::uint32_t newest; ///< the newest spectrum's slot
        std::uint32_t oldest; ///< the oldest hop's place in `before`
        std::array<value_type, In * M * Hop>
            before; ///< the M hops before this one, by input, a ring of hops
    };

    struct workspace {
        std::array<bin_type, bins> frame; ///< one output's sum, then its samples
    };

    static constexpr std::size_t backing_size_for(std::size_t most) noexcept {
        return In * ((most == 0 ? 0u : most - 1u) * M + 1u) * bins;
    }

    static constexpr std::size_t bound_of(std::size_t size) noexcept {
        return size / (In * bins);
    }

    static constexpr std::size_t tail_hops(const design_type& d) noexcept {
        const std::size_t p = d.longest_partitions();
        return (Change == change::fade && p == 0u ? 1u : p) * M + 1u;
    }

    static void complete(memory& own, bin_type* ring, std::size_t bound, workspace& ws,
                         const value_type* held, value_type* to, const source_type& was,
                         const source_type& now, bool changed) noexcept {
        const std::size_t slot = parts::after(own.newest, bound);
        for (std::size_t i = 0; i < In; ++i) {
            bin_type*         f      = ring + (i * bound + slot) * bins;
            value_type* const before = own.before.data() + i * M * Hop;
            std::size_t       at     = own.oldest;
            for (std::size_t m = 0; m < M; ++m) {
                const value_type* const x = before + at * Hop;
                for (std::size_t n = 0; n < Hop / 2; ++n) {
                    f[m * (Hop / 2) + n] = bin_type{x[2 * n], x[2 * n + 1]};
                }
                at = parts::after(at, M);
            }
            base::gather(f + M * (Hop / 2), held, i);
            value_type* const x = before + own.oldest * Hop;
            for (std::size_t n = 0; n < Hop; ++n) {
                x[n] = held[n * In + i];
            }
            base::forward(f);
        }
        own.newest                   = catenae::narrow<std::uint32_t>(slot);
        own.oldest                   = catenae::narrow<std::uint32_t>(parts::after(own.oldest, M));
        bin_type* const       y      = ws.frame.data();
        constexpr std::size_t last   = M * (Hop / 2);
        const bool            fading = Change == change::fade && changed;
        for (std::size_t o = 0; o < Out; ++o) {
            if (sum(own, ring, bound, fading ? was : now, o, y)) {
                base::inverse(y);
                base::write(to, o, y + last);
            }
            else {
                base::silence(to, o);
            }
            if (fading) {
                if (sum(own, ring, bound, now, o, y)) {
                    base::inverse(y);
                }
                else {
                    base::clear(y, bins);
                }
                sketch2::partitioned_fir_fade(to + o, Out, y + last, Hop);
            }
        }
    }

  private:
    /// Output o's sum of `src`, in P0's order. @return whether it has a term.
    static bool sum(const memory& own, const bin_type* ring, std::size_t bound,
                    const source_type& src, std::size_t o, bin_type* y) noexcept {
        const auto at =
            parts::offsets<In, Out>(src.counts, [](std::uint32_t n) { return std::size_t{n}; });
        const std::size_t most  = (bound - 1u) / M + 1u;
        bool              fresh = true;
        for (std::size_t older = 2; older-- > 0;) {
            for (std::size_t i = 0; i < In; ++i) {
                const std::size_t n = std::min<std::size_t>(src.counts[i * Out + o], most);
                for (std::size_t p = older != 0u ? n : std::min<std::size_t>(n, 1u); p-- > older;) {
                    parts::term(y, src.table + (at[i * Out + o] + p) * bins,
                                ring + (i * bound + parts::behind(own.newest, p * M, bound)) * bins,
                                bins, fresh);
                    fresh = false;
                }
            }
        }
        return !fresh;
    }
};


/// The table S1 reads: of a path of P partitions of Hop taps, the first min(P, M - 1) as P0 holds
/// them, then the rest in n = ceil((P - M + 1) / M) runs of M, each run's M spectra and M of zeros
/// through a complex transform of 2 M along the partitions, over 2 M. The bins are in M groups of
/// neighbours, and all the runs of one group stand together.
template <typename S, std::size_t In, std::size_t Out, std::size_t Hop, std::size_t M>
struct along_layout : parts::shape<S, In, Out, Hop, 2 * Hop> {
    static_assert(M == 4 || M == 8 || M == 16,
                  "structures: the second transform is of 8, 16 or 32");

    using base       = parts::shape<S, In, Out, Hop, 2 * Hop>;
    using value_type = typename base::value_type;
    using bin_type   = typename base::bin_type;

    static constexpr std::size_t partition = Hop;
    static constexpr std::size_t scratch   = base::bins; ///< one partition's spectrum

    /// Group g's first bin; group M's is the count of bins.
    static constexpr std::size_t first(std::size_t g) noexcept {
        return g * base::bins / M;
    }

    static constexpr std::size_t direct(std::size_t count) noexcept {
        return std::min(count, M - 1u);
    }

    static constexpr std::size_t runs(std::size_t count) noexcept {
        return (count - direct(count) + M - 1u) / M;
    }

    static constexpr std::size_t path_bins(std::size_t count) noexcept {
        return (direct(count) + 2 * M * runs(count)) * base::bins;
    }

    static void fill(bin_type* slot, catenae::span<const value_type> taps, std::size_t count,
                     bin_type* frame) noexcept {
        for (std::size_t p = 0; p < direct(count); ++p) {
            parts::partition_spectrum<base::segment, S>(slot + p * base::bins, taps, p * Hop, Hop);
        }
        slot += direct(count) * base::bins;
        const std::size_t n = runs(count);
        for (std::size_t q = 0; q < n; ++q) {
            for (std::size_t r = 0; r < 2 * M; ++r) {
                const std::size_t p = M - 1u + q * M + r;
                if (r < M && p < count) {
                    parts::partition_spectrum<base::segment, S>(frame, taps, p * Hop, Hop);
                }
                else {
                    base::clear(frame, base::bins);
                }
                for (std::size_t g = 0; g < M; ++g) {
                    const std::size_t width = first(g + 1) - first(g);
                    bin_type* const   row   = slot + 2 * M * (n * first(g) + q * width) + r * width;
                    for (std::size_t b = 0; b < width; ++b) {
                        row[b] = frame[first(g) + b];
                    }
                }
            }
            for (std::size_t g = 0; g < M; ++g) {
                const std::size_t width = first(g + 1) - first(g);
                bin_type* const   y     = slot + 2 * M * (n * first(g) + q * width);
                const bin_type*   rows[2 * M];
                for (std::size_t r = 0; r < 2 * M; ++r) {
                    rows[r] = y + r * width;
                }
                short_forward(y, rows, 2 * M, width);
                for (std::size_t k = 0; k < 2 * M * width; ++k) {
                    y[k] = bin_type{y[k].re / static_cast<value_type>(2 * M),
                                    y[k].im / static_cast<value_type>(2 * M)};
                }
            }
        }
    }
};


/// S1. A transform along the partitions, staggered over the hops. For one bin the sum over the
/// partitions is itself a convolution along the hops, so its partitions from M - 1 on are summed by
/// a second overlap-save, of 2 M hops, that gives M hops of output at once; the first M - 1 are
/// added directly. Group g of the bins does this at the hops k = g mod M, so every hop does an M-th
/// of it. A step is exact because the outputs pending in the other groups are made again with the
/// new design from the second spectra, which are the input's alone.
template <typename S, std::size_t In, std::size_t Out, std::size_t Hop, std::size_t M = 8,
          change Change = change::step>
struct along : parts::shape<S, In, Out, Hop, 2 * Hop> {
    using base        = parts::shape<S, In, Out, Hop, 2 * Hop>;
    using layout      = along_layout<S, In, Out, Hop, M>;
    using design_type = design<layout>;
    using value_type  = typename base::value_type;
    using bin_type    = typename base::bin_type;
    using source_type = typename base::source_type;
    using base::bins;

    static constexpr change how        = Change;
    static constexpr bool   notes      = true; ///< the pending outputs are one design's
    static constexpr bool   ring_rests = true;

    struct memory {
        std::uint32_t newest; ///< the newest spectrum's place among the last 2 M
        std::uint32_t turn;   ///< k mod M: this hop's group
        std::uint32_t round;  ///< floor(k / M) modulo the runs a state is bound for
        std::array<value_type, In * Hop> previous; ///< the hop before, by input
    };

    /// The bins the widest group has.
    static constexpr std::size_t widest = (bins + M - 1u) / M;

    struct workspace {
        std::array<bin_type, 2 * M * widest> frame; ///< one group's sum, 2 M rows
    };

    /// The runs a state's ring holds of each input: one at least.
    static constexpr std::size_t runs_for(std::size_t most) noexcept {
        return std::max<std::size_t>(layout::runs(most), 1u);
    }

    /// An input: its last 2 M spectra, and `runs` second spectra. An output: M hops pending.
    static constexpr std::size_t backing_size_for(std::size_t most) noexcept {
        return (In * 2 * M * (1u + runs_for(most)) + Out * M) * bins;
    }

    static constexpr std::size_t bound_of(std::size_t size) noexcept {
        return (size / bins - Out * M) / (In * 2 * M) - 1u;
    }

    /// (n + 2) M hops: past the response's own (P + 1) hops what is left is the rounding of runs
    /// whose true output is zero, which ends when the last second spectrum of the input leaves the
    /// ring.
    static constexpr std::size_t tail_hops(const design_type& d) noexcept {
        const std::size_t p = d.longest_partitions();
        return layout::runs(p) == 0u ? (Change == change::fade && p == 0u ? 1u : p) + 1u
                                     : (layout::runs(p) + 2u) * M;
    }

    static void complete(memory& own, bin_type* ring, std::size_t bound, workspace& ws,
                         const value_type* held, value_type* to, const source_type& was,
                         const source_type& now, bool changed) noexcept {
        const std::size_t newest = (own.newest + 1u) % (2 * M);
        const std::size_t turn   = own.turn;
        const std::size_t low    = layout::first(turn);
        const std::size_t width  = layout::first(turn + 1) - low;
        for (std::size_t i = 0; i < In; ++i) {
            bin_type* const   x      = ring + i * 2 * M * (1u + bound) * bins;
            bin_type* const   f      = x + newest * bins;
            value_type* const before = own.previous.data() + i * Hop;
            for (std::size_t n = 0; n < Hop / 2; ++n) {
                f[n] = bin_type{before[2 * n], before[2 * n + 1]};
            }
            base::gather(f + Hop / 2, held, i);
            for (std::size_t n = 0; n < Hop; ++n) {
                before[n] = held[n * In + i];
            }
            base::forward(f);
            const bin_type* rows[2 * M]; // this turn's group, oldest hop first
            for (std::size_t r = 0; r < 2 * M; ++r) {
                rows[r] = x + (newest + 1u + r) % (2 * M) * bins + low;
            }
            short_forward(second(ring, bound, i, turn, own.round), rows, 2 * M, width);
        }
        own.newest        = catenae::narrow<std::uint32_t>(newest);
        const bool fading = Change == change::fade && changed;
        const auto at_now = parts::offsets<In, Out>(now.counts, layout::path_bins);
        for (std::size_t o = 0; o < Out; ++o) {
            bin_type* const y =
                ring + (In * 2 * M * (1u + bound) + o * M + turn) * bins; // this hop's pending
            if (fading) {
                const auto at_was = parts::offsets<In, Out>(was.counts, layout::path_bins);
                pend(own, ring, bound, ws, was, at_was, o, turn);
                if (finish(own, ring, bound, was, at_was, o, y)) {
                    base::inverse(y);
                    base::write(to, o, y + Hop / 2);
                }
                else {
                    base::silence(to, o);
                }
            }
            for (std::size_t g = 0; changed && g < M;
                 ++g) { // the other groups' pending outputs again
                if (g != turn) {
                    pend(own, ring, bound, ws, now, at_now, o, g);
                }
            }
            pend(own, ring, bound, ws, now, at_now, o, turn);
            const bool any = finish(own, ring, bound, now, at_now, o, y);
            if (any) {
                base::inverse(y);
            }
            if (fading) {
                if (!any) {
                    base::clear(y, bins);
                }
                sketch2::partitioned_fir_fade(to + o, Out, y + Hop / 2, Hop);
            }
            else if (any) {
                base::write(to, o, y + Hop / 2);
            }
            else {
                base::silence(to, o);
            }
        }
        own.turn = catenae::narrow<std::uint32_t>((turn + 1u) % M);
        if (own.turn == 0u) {
            own.round = catenae::narrow<std::uint32_t>(parts::after(own.round, bound));
        }
    }

  private:
    /// Input i's second spectrum of group g made in round `round`.
    static bin_type* second(bin_type* ring, std::size_t bound, std::size_t i, std::size_t g,
                            std::size_t round) noexcept {
        const std::size_t low   = layout::first(g);
        const std::size_t width = layout::first(g + 1) - low;
        return ring + (i * 2 * M * (1u + bound) + 2 * M) * bins
               + 2 * M * (bound * low + round * width);
    }

    /// Output o's M hops from group g's last turn on, that group's bins: the runs of `src` over the
    /// second spectra, and the later half of the inverse. A hop behind this one is written too,
    /// into the place of a hop that the group's next turn writes before it is read.
    static void pend(const memory& own, bin_type* ring, std::size_t bound, workspace& ws,
                     const source_type& src, const std::array<std::size_t, In * Out>& at,
                     std::size_t o, std::size_t g) noexcept {
        const std::size_t low    = layout::first(g);
        const std::size_t width  = layout::first(g + 1) - low;
        const std::size_t newest = g <= own.turn ? own.round : parts::behind(own.round, 1u, bound);
        bin_type* const   y      = ws.frame.data();
        bool              fresh  = true;
        for (std::size_t i = 0; i < In; ++i) {
            const std::size_t     count = src.counts[i * Out + o];
            const std::size_t     n     = layout::runs(count);
            const bin_type* const h =
                src.table + at[i * Out + o] + layout::direct(count) * bins + 2 * M * n * low;
            for (std::size_t q = std::min(n, bound); q-- > 0;) {
                parts::term(y, h + q * 2 * M * width,
                            second(ring, bound, i, g, parts::behind(newest, q, bound)),
                            2 * M * width, fresh);
                fresh = false;
            }
        }
        bin_type* const pending = ring + (In * 2 * M * (1u + bound) + o * M) * bins + low;
        bin_type*       rows[M];
        for (std::size_t j = 0; j < M; ++j) {
            rows[j] = pending + (g + j) % M * bins;
        }
        if (fresh) {
            for (std::size_t j = 0; j < M; ++j) {
                base::clear(rows[j], width);
            }
        }
        else {
            short_inverse_late(rows, y, 2 * M, width);
        }
    }

    /// The first M - 1 partitions added to what was pending for this hop. @return whether output o
    /// has a path.
    static bool finish(const memory& own, const bin_type* ring, std::size_t bound,
                       const source_type& src, const std::array<std::size_t, In * Out>& at,
                       std::size_t o, bin_type* y) noexcept {
        bool any = false;
        for (std::size_t i = 0; i < In; ++i) {
            const std::size_t     count = src.counts[i * Out + o];
            const bin_type* const x     = ring + i * 2 * M * (1u + bound) * bins;
            for (std::size_t p = layout::direct(count); p-- > 0;) {
                parts::term(y, src.table + at[i * Out + o] + p * bins,
                            x + (own.newest + 2 * M - p) % (2 * M) * bins, bins, false);
                any = true;
            }
        }
        return any;
    }
};


/// The stage every structure is run by: it gathers a hop, takes a design up at a hop's first frame
/// and has the structure write the hop when its last frame arrives.
template <typename Structure>
class stage {
  public:
    using structure   = Structure;
    using sample      = typename Structure::sample;
    using input_port  = catenae::port<sample, Structure::inputs>;
    using output_port = catenae::port<sample, Structure::outputs>;
    using design_type = typename Structure::design_type;
    using value_type  = typename Structure::value_type;
    using bin_type    = typename Structure::bin_type;

    static constexpr std::size_t inputs  = Structure::inputs;
    static constexpr std::size_t outputs = Structure::outputs;
    static constexpr std::size_t hop     = Structure::hop;
    static constexpr bool        fades   = Structure::how == change::fade;

  private:
    static constexpr std::size_t k_paths = inputs * outputs;
    using latch_type                     = parts::latch<bin_type, k_paths>;
    using source_type                    = typename Structure::source_type;

  public:
    using backing_value = bin_type;

    static constexpr catenae::ratio rate_ratio{1, 1};
    static constexpr std::size_t    input_group = hop;
    static constexpr catenae::ratio max_shortfall{catenae::narrow<std::uint32_t>(hop - 1), 1};
    static constexpr catenae::ratio max_lead{0, 1};
    static constexpr std::size_t    output_quantum    = hop;
    static constexpr bool           is_in_place       = false;
    static constexpr bool           has_exact_latency = false;

    struct state {
        bin_type*     ring;    ///< the backing
        std::uint32_t bound;   ///< what it is bound for, in the structure's terms
        std::uint32_t count;   ///< the frames in `held`
        std::uint32_t changed; ///< 1 while the hop is the first of another design
        std::array<value_type, inputs * hop>          held; ///< this hop so far, interleaved
        latch_type                                    to;   ///< the design the hop was begun with
        parts::from_storage<bin_type, k_paths, fades> from; ///< the design it is faded from
        typename Structure::memory                    own;  ///< the structure's
    };

    using workspace = typename Structure::workspace;

    explicit constexpr stage(const design_type& d) noexcept
    : m_design(d) {}

    constexpr const design_type& design() const noexcept {
        return m_design;
    }

    /// A new design. Between calls only; a state takes it up where its next hop begins.
    constexpr void set_design(const design_type& d) noexcept {
        m_design = d;
    }

    constexpr std::size_t backing_size() const noexcept {
        return Structure::backing_size_for(m_design.most_partitions());
    }

    void reset(state& st, catenae::span<backing_value> ring) const noexcept {
        st       = state{};
        st.ring  = ring.data();
        st.bound = catenae::narrow<std::uint32_t>(Structure::bound_of(ring.size()));
        catenae::check_audit(st.bound >= 1u, catenae::check::invariant);
        if constexpr (Structure::ring_rests) {
            for (backing_value& v : ring) {
                v = backing_value{};
            }
        }
        st.to = latch_of_design();
    }

    std::size_t run(state& st, workspace& ws, catenae::span<const value_type> in,
                    catenae::span<value_type> out) const noexcept {
        const value_type* from    = in.data();
        std::size_t       count   = st.count;
        std::size_t       left    = in.size() / inputs;
        std::size_t       written = 0;
        while (left > 0) {
            if (count == 0) {
                begin(st);
            }
            const std::size_t take = std::min(left, hop - count);
            std::copy(from, from + take * inputs, st.held.data() + count * inputs);
            from += take * inputs;
            left -= take;
            count += take;
            if (count == hop) {
                const source_type now = source_of(st.to);
                source_type       was = now;
                if constexpr (fades) {
                    was = source_of(st.from.from);
                }
                Structure::complete(st.own, st.ring, st.bound, ws, st.held.data(),
                                    out.data() + written * outputs, was, now, st.changed != 0u);
                st.changed = 0;
                written += hop;
                count = 0;
            }
        }
        st.count = catenae::narrow<std::uint32_t>(count);
        return written;
    }

    /// Whether the state will read no table but the configuration's design's.
    bool settled(const state& st) const noexcept {
        return fades ? same_view(st.to) && st.changed == 0u : same_view(st.to) || st.count == 0u;
    }

    static constexpr std::size_t outputs_for(const state& st, std::size_t n) noexcept {
        return (st.count + n) / hop * hop;
    }

    static constexpr std::size_t frames_needed(const state& st, std::size_t k) noexcept {
        return k == 0 ? 0 : (k + hop - 1) / hop * hop - st.count;
    }

    static constexpr std::size_t max_outputs_for(std::size_t n) noexcept {
        return (hop - 1 + n) / hop * hop;
    }

    static constexpr std::size_t outputs_from_rest(std::size_t n) noexcept {
        return n / hop * hop;
    }

    catenae::stage_latency latency() const noexcept {
        return {0.0f, 0.0f};
    }

    std::size_t tail_frames() const noexcept {
        return Structure::tail_hops(m_design) * hop - 1u;
    }

    std::size_t practical_tail_frames() const noexcept {
        return tail_frames();
    }

    float flush_residue() const noexcept {
        return 0.0f;
    }

  private:
    static source_type source_of(const latch_type& held) noexcept {
        return source_type{held.table, held.counts.data()};
    }

    latch_type latch_of_design() const noexcept {
        return latch_type{m_design.data(), m_design.counts()};
    }

    bool same_view(const latch_type& held) const noexcept {
        bool same = held.table == m_design.data();
        for (std::size_t path = 0; path < k_paths; ++path) {
            same = same && held.counts[path] == m_design.counts()[path];
        }
        return same;
    }

    /// A hop's first frame: here alone a design is taken up.
    void begin(state& st) const noexcept {
        if constexpr (fades || Structure::notes) {
            if (!same_view(st.to)) {
                if constexpr (fades) {
                    st.from.from = st.to;
                }
                st.to      = latch_of_design();
                st.changed = 1;
            }
        }
        else {
            st.to = latch_of_design();
        }
    }

    design_type m_design;
};


STRUCTURES_END_NAMESPACE


namespace catenae {

    template <typename Structure>
    struct is_stage<structures::stage<Structure>> : std::true_type {};

    /// The stage views its design's table; its state views the backing besides.
    template <typename Structure>
    struct holds_view<structures::stage<Structure>> : std::true_type {};

    template <typename Layout>
    struct holds_view<structures::design<Layout>> : std::true_type {};

} // namespace catenae

#endif // CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_STRUCTURES_STRUCTURES_H

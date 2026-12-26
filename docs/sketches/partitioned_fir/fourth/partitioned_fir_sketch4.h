// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/fourth): the partitioned convolution as the revised
// design has it, in partitions of three hops, over catenae's public surface as an author outside
// the library writes a stage (docs/contracts/outside.md). Nothing in the library builds on it;
// README.md says what was measured on it.
//
//   sketch4::sized_table_view<T>                          a view whose length is a run-time number
//   sketch4::partitioned_fir_spec<S, In, Out>             each path's taps, a span of any length
//   sketch4::partitioned_fir_design<S, In, Out, Hop>      a view of the packed table, and counts
//   sketch4::partitioned_fir<S, In, Out, Hop, Change>     the stage
//
// The arithmetic, per hop k: each input channel i's last 4 Hop frames are transformed to X_i[k],
// 2 Hop + 1 bins, kept in a ring over the oldest. Partition p of path (i, o) is its taps 3 p Hop
// to 3 (p + 1) Hop - 1, followed by Hop zeros, transformed. Output o's hop is the last Hop samples
// of the inverse of the sum over i and p of H_io[p] X_i[k - 3 p]. It is the filter of Eneman and
// Moonen, IEEE Trans. Speech and Audio Processing 11(2), March 2003, pp. 143-158, equations 1 to
// 4, without its adaptation.
//
// All of a hop's work is in the call that completes it, and a state holds no partial sum. Two
// template arguments are the sketch's alone, each to be measured both ways: `take_up`, when a
// design set between calls becomes a state's, and `sum_order`, the order of a hop's terms.

#ifndef CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_FOURTH_PARTITIONED_FIR_SKETCH4_H
#define CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_FOURTH_PARTITIONED_FIR_SKETCH4_H

#include "catenae/fft.h"
#include "catenae/stage.h"

// The check level's word and the FFT back ends', as an outside library's that holds a transform.
#define SKETCH4_BEGIN_NAMESPACE                                                                    \
    namespace sketch4 {                                                                            \
        inline namespace CATENAE_CHECKS_NAMESPACE {                                                \
            inline namespace CATENAE_FFT_NAMESPACE {

#define SKETCH4_END_NAMESPACE                                                                      \
    }                                                                                              \
    }                                                                                              \
    }

namespace sketch4 {

    using catenae::operator|;

} // namespace sketch4

SKETCH4_BEGIN_NAMESPACE


// The compiled kernel (partitioned_fir_kernel4.cpp), at contraction off and scalar under GCC.

/// y[b] = h[b] x[b], for b below `bins`: a sum's first term.
void partitioned_fir_first(catenae::complex<float>* y, const catenae::complex<float>* h,
                           const catenae::complex<float>* x, std::size_t bins) noexcept;
void partitioned_fir_first(catenae::complex<double>* y, const catenae::complex<double>* h,
                           const catenae::complex<double>* x, std::size_t bins) noexcept;

/// y[b] = y[b] + h[b] x[b], for b below `bins`.
void partitioned_fir_add(catenae::complex<float>* y, const catenae::complex<float>* h,
                         const catenae::complex<float>* x, std::size_t bins) noexcept;
void partitioned_fir_add(catenae::complex<double>* y, const catenae::complex<double>* h,
                         const catenae::complex<double>* x, std::size_t bins) noexcept;

/// The fade of one hop, a to b: to[n stride], which holds a, becomes a + g (b - a) for n below
/// hop - 1, g = (n + 1) (1 / hop), and b itself at the last. b is `fresh` as an inverse leaves it,
/// 2n in fresh[n].re and 2n + 1 in fresh[n].im.
void partitioned_fir_fade(float* to, std::size_t stride, const catenae::complex<float>* fresh,
                          std::size_t hop) noexcept;
void partitioned_fir_fade(double* to, std::size_t stride, const catenae::complex<double>* fresh,
                          std::size_t hop) noexcept;


/// What a design set between calls does to the hop that takes it up.
enum class change : std::uint8_t {
    step, ///< the hop is the new design's, whole
    fade, ///< the hop is the old design's faded to the new one's over its Hop frames
};

/// When a design set between calls is taken up. The sketch's alone.
enum class take_up : std::uint8_t {
    next_hop,    ///< by the hop that completes next, whatever is gathered of it: fft_fir's rule
    first_frame, ///< by the hop whose first frame arrives next: the draft's rule
};

/// The order of a hop's terms. The sketch's alone.
enum class sum_order : std::uint8_t {
    input_newest, ///< input by input, partition 0 first: the paper's sum as written
    input_oldest, ///< input by input, the oldest partition first: the nearer (README.md)
    draft,        ///< every partition from 1 on, oldest first, then partition 0 of each input
};


namespace parts {

    /// a b in std::size_t, or its largest value where the product does not fit. It divides: not
    /// for the audio path.
    constexpr std::size_t saturating_product(std::size_t a, std::size_t b) noexcept {
        constexpr std::size_t most = std::numeric_limits<std::size_t>::max();
        return a != 0u && b > most / a ? most : a * b;
    }

    /// a + b in std::size_t, or its largest value where the sum does not fit.
    constexpr std::size_t saturating_sum(std::size_t a, std::size_t b) noexcept {
        constexpr std::size_t most = std::numeric_limits<std::size_t>::max();
        return b > most - a ? most : a + b;
    }

    /// Whether a float or a double is finite, by its bits: a consumer's flags do not move it.
    template <typename T>
    bool is_finite(T v) noexcept {
        using fields = catenae::ieee_fields<T>;
        typename fields::bits b{};
        std::memcpy(&b, &v, sizeof b);
        return (b & fields::exponent) != fields::exponent;
    }

} // namespace parts


/// Values of `const T` a configuration reads and does not own, their count known when it runs.
template <typename T>
class sized_table_view {
    static_assert(!std::is_const<T>::value && !std::is_volatile<T>::value,
                  "sketch: a view of the values' own type");

  public:
    using value_type = T;

    /// A table in an array that outlives the view.
    template <std::size_t N>
    constexpr sized_table_view(const std::array<T, N>& table) noexcept
    : m_values(table.data())
    , m_size(N) {}

    /// A temporary table: refused.
    template <std::size_t N>
    sized_table_view(const std::array<T, N>&&) = delete;

    /// A table in a built-in array that outlives the view.
    template <std::size_t N>
    constexpr sized_table_view(const T (&table)[N]) noexcept
    : m_values(table)
    , m_size(N) {}

    /// A temporary built-in array: refused.
    template <std::size_t N>
    sized_table_view(const T (&&)[N]) = delete;

    /// Storage the caller wrote: writable, so not a temporary of constants.
    explicit constexpr sized_table_view(catenae::span<T> written) noexcept
    : m_values(written.data())
    , m_size(written.size()) {}

    /// `count` constants from `values`, a mapped file's or a linker's: the caller says that they
    /// outlive the view, by the entry's name, since a span of constants may view a temporary.
    static constexpr sized_table_view over(const T* values, std::size_t count) noexcept {
        return sized_table_view(values, count);
    }

    constexpr const T* data() const noexcept {
        return m_values;
    }

    constexpr std::size_t size() const noexcept {
        return m_size;
    }

    /// Value `n`, checked at the audit level.
    constexpr const T& operator[](std::size_t n) const noexcept {
        catenae::check_audit(n < m_size, catenae::check::index_out_of_range);
        return m_values[n];
    }

    constexpr catenae::span<const T> values() const noexcept {
        return catenae::span<const T>(m_values, m_size);
    }

  private:
    constexpr sized_table_view(const T* values, std::size_t count) noexcept
    : m_values(values)
    , m_size(count) {}

    const T*    m_values;
    std::size_t m_size;
};


/// What a designer is asked for: each path's taps, path (i, o) at `i Out + o`, a span of any
/// length and empty for a path that is absent; and the longest response a state's ring is bound
/// for, in taps, 0 for the longest here. `partitioned_fir_spec{}` is no path at all: silence. It
/// holds views, so its arrays must stand until the designer returns.
template <typename S, std::size_t In, std::size_t Out>
struct partitioned_fir_spec {
    using value_type     = catenae::storage_t<S>;
    using responses_type = std::array<catenae::span<const value_type>, In * Out>;

    responses_type responses{};      ///< each path's taps
    std::size_t    longest_taps = 0; ///< the taps a ring is bound for; 0, the longest path's

    /// A copy with these responses.
    constexpr partitioned_fir_spec with_responses(const responses_type& value) const noexcept {
        return catenae::with(*this, &partitioned_fir_spec::responses, value);
    }

    /// A copy with this `longest_taps`.
    constexpr partitioned_fir_spec with_longest_taps(std::size_t value) const noexcept {
        return catenae::with(*this, &partitioned_fir_spec::longest_taps, value);
    }

    /// A copy with path (i, o)'s taps: one element of a member, so written by hand.
    constexpr partitioned_fir_spec
    with_response(std::size_t i, std::size_t o,
                  catenae::span<const value_type> taps) const noexcept {
        partitioned_fir_spec copy   = *this;
        copy.responses[i * Out + o] = taps;
        return copy;
    }

    /// A temporary's taps: refused.
    template <std::size_t N>
    partitioned_fir_spec with_response(std::size_t, std::size_t,
                                       const std::array<value_type, N>&&) const = delete;
    template <std::size_t N>
    partitioned_fir_spec with_response(std::size_t, std::size_t,
                                       const value_type (&&)[N]) const = delete;
};


/// The spectra a partitioned FIR multiplies by, viewed, packed: the paths in the order output
/// after output, an output's inputs ascending; a path's partitions ascending; a partition 2 Hop + 1
/// bins. Each is its 3 Hop taps and Hop zeros through the transform of 4 Hop, over 2 Hop (2/N). It
/// holds each path's count, the longest of them and the most a state's ring is bound for, which is
/// at least 1.
template <typename S, std::size_t In, std::size_t Out, std::size_t Hop>
class partitioned_fir_design {
    static_assert(std::is_same<S, float>::value || std::is_same<S, double>::value,
                  "sketch: a partitioned FIR is float or double");
    static_assert(In >= 1 && Out >= 1, "sketch: a partitioned FIR has an input and an output");
    static_assert(In <= 124 && Out <= 124 && In * Out <= 124,
                  "sketch: a partitioned FIR has at most 124 paths, whose counts its configuration "
                  "holds");
    static_assert(Hop % 2 == 0 && Hop <= 16384 && catenae::fft_accepts_constant<S>(4 * Hop),
                  "sketch: four hops are a length the format's constant FFT plan takes, and a hop "
                  "is even");

  public:
    using value_type   = catenae::storage_t<S>;                       ///< one part of a bin
    using bin_type     = catenae::complex<value_type>;                ///< one bin
    using spec_type    = partitioned_fir_spec<S, In, Out>;            ///< what from_spec() takes
    using scratch_type = typename catenae::fft_plan<S>::scratch_type; ///< of the transform's
    using counts_type  = std::array<std::uint32_t, In * Out>;         ///< (i, o) at i Out + o

    static constexpr std::size_t hop       = Hop;         ///< frames a hop
    static constexpr std::size_t partition = 3 * Hop;     ///< taps a partition
    static constexpr std::size_t segment   = 4 * Hop;     ///< the transform's N
    static constexpr std::size_t bins      = 2 * Hop + 1; ///< N/2 + 1
    static constexpr std::size_t paths     = In * Out;    ///< the matrix

    /// The scratch from_spec() takes: the transform's, none on the library's own engines.
    static constexpr std::size_t scratch_size = catenae::fft_scratch_size<S>(segment);

    /// The partitions a response of `taps` taps is cut into: none for none.
    static constexpr std::size_t partitions_for(std::size_t taps) noexcept {
        return taps / partition + (taps % partition != 0u ? 1u : 0u);
    }

    /// The bins a table holds for responses of these counts of taps, (i, o) at i Out + o: what a
    /// host asks before it has storage, or the largest size where their bytes do not fit one.
    static constexpr std::size_t
    table_size_for(const std::array<std::size_t, paths>& taps) noexcept {
        std::size_t terms = 0;
        for (const std::size_t n : taps) {
            terms = parts::saturating_sum(terms, partitions_for(n));
        }
        return storable(parts::saturating_product(terms, bins));
    }

    /// The bins a ring bound for responses of up to `longest_taps` taps holds, that many rounded up
    /// to whole partitions: every hop's spectrum an input, from this hop's back to the oldest
    /// partition's. The newest alone for one partition or none. The largest size where their bytes
    /// do not fit one.
    static constexpr std::size_t backing_size_for(std::size_t longest_taps) noexcept {
        return ring_size(bound_of(longest_taps, 0u));
    }

    /// The design of no path, silence, for states bound for `longest_taps`: it views no table. A
    /// constant where the count is one, `*design::silence(24000)`. `out_of_range` where a ring of
    /// so many does not fit a size.
    static constexpr catenae::expected<partitioned_fir_design, catenae::status>
    silence(std::size_t longest_taps) noexcept {
        return from_table(sized_table_view<bin_type>::over(nullptr, 0), counts_type{},
                          longest_taps);
    }

    /// The design of `spec` in the stage's own type, written into `table`: each partition's taps
    /// go to its place there, are transformed in it and scaled. Outside the audio path. Refused,
    /// with nothing written: a tap that is not finite, `invalid_argument`; a `longest_taps` that is
    /// not 0 and is below the longest path's taps, or a table or a ring whose bytes do not fit a
    /// size, `out_of_range`; a `table` shorter than `table_size_for()` its taps, `size_mismatch`; a
    /// longer one is taken, and the design views its first so many bins. A bin that does not fit S
    /// is `out_of_range` too, the table then written in part.
    static catenae::expected<partitioned_fir_design, catenae::status>
    from_spec(const spec_type& spec, catenae::span<bin_type> table,
              catenae::span<scratch_type, scratch_size> scratch) noexcept {
        counts_type           counts{};
        const catenae::status refused = survey(spec, table.size(), counts);
        if (refused != catenae::status{}) {
            return catenae::unexpected(refused);
        }
        bin_type* slot = table.data();
        bool      fits = true;
        for (std::size_t o = 0; o < Out; ++o) {
            for (std::size_t i = 0; i < In; ++i) {
                const catenae::span<const value_type> taps = spec.responses[i * Out + o];
                for (std::size_t from = 0; from < taps.size(); from += partition) {
                    const std::size_t n = std::min(partition, taps.size() - from);
                    fits                = transform(slot, taps.subspan(from, n), scratch) && fits;
                    slot += bins;
                }
            }
        }
        if (!fits) {
            return catenae::unexpected(catenae::status::out_of_range);
        }
        const std::uint32_t longest = longest_of(counts);
        return partitioned_fir_design(
            table.data(), counts, static_cast<std::uint32_t>(bound_of(spec.longest_taps, longest)),
            longest);
    }

    /// The same where the transform takes no scratch, as the library's own engines take none.
    static catenae::expected<partitioned_fir_design, catenae::status>
    from_spec(const spec_type& spec, catenae::span<bin_type> table) noexcept {
        static_assert(scratch_size == 0,
                      "sketch: this build's FFT back end takes scratch; pass from_spec() a "
                      "std::array<scratch_type, scratch_size>");
        if constexpr (scratch_size == 0) {
            return from_spec(spec, table, catenae::span<scratch_type, 0>());
        }
        else {
            return catenae::unexpected(catenae::status::invalid_argument);
        }
    }

    /// The design of a table made elsewhere, by its layout, its counts of partitions and the
    /// longest response its states are bound for, in taps and 0 for the longest path's partitions,
    /// checked: a `table` of another length than the counts ask, longer or shorter, which
    /// `from_spec()` does not ask of a longer one, `size_mismatch`; a `longest_taps` that is not 0
    /// and is of fewer partitions than the longest path, or a size that does not fit,
    /// `out_of_range`; a part that is not finite, or a partition whose bins at DC and at
    /// Nyquist are not real, `invalid_argument`. A constant expression where the table is one: the
    /// comparisons are written in line, since each call an evaluation makes counts against a
    /// compiler's limit.
    static constexpr catenae::expected<partitioned_fir_design, catenae::status>
    from_table(sized_table_view<bin_type> table, const counts_type& counts,
               std::size_t longest_taps = 0) noexcept {
        const std::uint32_t longest = longest_of(counts);
        const std::size_t   most    = bound_of(longest_taps, longest);
        if (most < longest || !exists(counts, most)) {
            return catenae::unexpected(catenae::status::out_of_range);
        }
        if (table.size() != table_size(counts)) {
            return catenae::unexpected(catenae::status::size_mismatch);
        }
        constexpr value_type  largest = std::numeric_limits<value_type>::max();
        const bin_type* const from    = table.data();
        const std::size_t     size    = table.size();
        bool                  ok      = true;
        for (std::size_t at = 0; ok && at < size; at += bins) {
            const bin_type* const h = from + at;
            for (std::size_t b = 0; b < bins; ++b) { // no value that is not a number compares true
                ok = ok && h[b].re <= largest && h[b].re >= -largest && h[b].im <= largest
                     && h[b].im >= -largest;
            }
            ok = ok && h[0].im <= value_type{} && h[0].im >= value_type{}
                 && h[bins - 1].im <= value_type{} && h[bins - 1].im >= value_type{};
        }
        if (!ok) {
            return catenae::unexpected(catenae::status::invalid_argument);
        }
        return partitioned_fir_design(table.data(), counts, static_cast<std::uint32_t>(most),
                                      longest);
    }

    /// Path (i, o)'s partitions: 0 for a path that is absent.
    constexpr std::uint32_t partitions(std::size_t i, std::size_t o) const noexcept {
        return m_counts[i * Out + o];
    }

    /// Every path's partitions, path (i, o) at `i Out + o`.
    constexpr const counts_type& counts() const noexcept {
        return m_counts;
    }

    /// The longest path's partitions.
    constexpr std::uint32_t longest_partitions() const noexcept {
        return m_longest;
    }

    /// The partitions a state's ring is bound for: the spec's `longest_taps` rounded up to whole
    /// ones, and at least 1.
    constexpr std::uint32_t most_partitions() const noexcept {
        return m_most;
    }

    /// The bins that ring holds: `backing_size_for()` the taps the design was made for.
    constexpr std::size_t backing_size() const noexcept {
        return ring_size(m_most);
    }

    /// The table, as many bins as its counts ask.
    constexpr catenae::span<const bin_type> table() const noexcept {
        return catenae::span<const bin_type>(m_table, table_size(m_counts));
    }

    /// The table's first bin.
    constexpr const bin_type* data() const noexcept {
        return m_table;
    }

  private:
    /// `count` where so many bins are storage an address reaches, else the largest size.
    static constexpr std::size_t storable(std::size_t count) noexcept {
        constexpr std::size_t most = std::numeric_limits<std::size_t>::max();
        return count > most / sizeof(bin_type) ? most : count;
    }

    /// The bins a table of these counts holds, or the largest size where their bytes do not fit.
    static constexpr std::size_t table_size(const counts_type& counts) noexcept {
        return storable(parts::saturating_product(terms_of(counts), bins));
    }

    /// The partitions a ring is bound for where a spec asks for `longest_taps`, 0 for `longest`
    /// partitions, the longest path's: whole ones, and at least 1.
    static constexpr std::size_t bound_of(std::size_t longest_taps, std::size_t longest) noexcept {
        const std::size_t asked = longest_taps == 0u ? longest : partitions_for(longest_taps);
        return asked == 0u ? 1u : asked;
    }

    /// The bins a ring of `most` partitions holds, at least 1: 3 (most - 1) + 1 spectra an input.
    static constexpr std::size_t ring_size(std::size_t most) noexcept {
        const std::size_t kept =
            parts::saturating_sum(parts::saturating_product(most - 1u, 3u), 1u);
        return storable(parts::saturating_product(parts::saturating_product(kept, bins), In));
    }

    constexpr partitioned_fir_design(const bin_type* table, const counts_type& counts,
                                     std::uint32_t most, std::uint32_t longest) noexcept
    : m_table(table)
    , m_counts(counts)
    , m_most(most)
    , m_longest(longest) {}

    static constexpr std::uint32_t longest_of(const counts_type& counts) noexcept {
        std::uint32_t longest = 0;
        for (const std::uint32_t count : counts) {
            longest = count > longest ? count : longest;
        }
        return longest;
    }

    static constexpr std::size_t terms_of(const counts_type& counts) noexcept {
        std::size_t sum = 0;
        for (const std::uint32_t count : counts) {
            sum = parts::saturating_sum(sum, count);
        }
        return sum;
    }

    /// Whether a table of these counts, a ring of `most` and its count of spectra fit their types.
    static constexpr bool exists(const counts_type& counts, std::size_t most) noexcept {
        constexpr std::size_t none = std::numeric_limits<std::size_t>::max();
        return table_size(counts) != none && ring_size(most) != none
               && most <= std::numeric_limits<std::uint32_t>::max() / 3u;
    }

    /// What from_spec() asks before it writes. @return no status, or the refusal.
    static catenae::status survey(const spec_type& spec, std::size_t table_bins,
                                  counts_type& counts) noexcept {
        bool        finite  = true;
        bool        fits    = true;
        std::size_t longest = 0;
        for (std::size_t path = 0; path < paths; ++path) {
            const catenae::span<const value_type> taps = spec.responses[path];
            for (const value_type v : taps) {
                finite = finite && parts::is_finite(v);
            }
            const std::size_t count = partitions_for(taps.size());
            fits                    = fits && count <= std::numeric_limits<std::uint32_t>::max();
            counts[path]            = static_cast<std::uint32_t>(count); // read where it fits
            longest                 = std::max(longest, taps.size());
        }
        const bool      short_bound = spec.longest_taps != 0u && spec.longest_taps < longest;
        catenae::status result{};
        if (!finite) {
            result = catenae::status::invalid_argument;
        }
        else if (!fits || short_bound
                 || !exists(counts, bound_of(spec.longest_taps, longest_of(counts)))) {
            result = catenae::status::out_of_range;
        }
        else if (table_bins < table_size(counts)) {
            result = catenae::status::size_mismatch;
        }
        return result;
    }

    /// One partition's spectrum from its taps, 1 to 3 Hop of them, in place in `slot`. @return
    /// whether every bin fits S.
    static bool transform(bin_type* slot, catenae::span<const value_type> taps,
                          catenae::span<scratch_type, scratch_size> scratch) noexcept {
        constexpr auto   plan  = catenae::fft_plan<S>::template of<segment>();
        const value_type scale = static_cast<value_type>(segment / 2); // N/2, exact
        for (std::size_t b = 0; b < bins; ++b) { // the forward reads {x[2n], x[2n + 1]}
            const std::size_t n = 2 * b;
            slot[b]             = bin_type{n < taps.size() ? taps[n] : value_type{},
                               n + 1 < taps.size() ? taps[n + 1] : value_type{}};
        }
        if constexpr (scratch_size > 0) {
            plan.forward(catenae::span<bin_type, bins>(slot, bins), scratch);
        }
        else {
            static_cast<void>(scratch);
            plan.forward(catenae::span<bin_type, bins>(slot, bins));
        }
        bool fits = true;
        for (std::size_t b = 0; b < bins; ++b) {
            slot[b] = bin_type{slot[b].re / scale, slot[b].im / scale};
            fits    = fits && parts::is_finite(slot[b].re) && parts::is_finite(slot[b].im);
        }
        return fits;
    }

    const bin_type* m_table;   ///< the caller's table, packed
    counts_type     m_counts;  ///< each path's partitions
    std::uint32_t   m_most;    ///< what a ring is bound for
    std::uint32_t   m_longest; ///< the longest path's partitions
};


namespace parts {

    /// What a state keeps of a design: its view.
    template <typename C, std::size_t Paths>
    struct held_view {
        const C*                         table;
        std::array<std::uint32_t, Paths> counts;
    };

    /// The designs a state holds, by what a design set does and when it is taken up.
    template <typename C, std::size_t Paths, change Change, take_up When>
    struct held_views;

    template <typename C, std::size_t Paths>
    struct held_views<C, Paths, change::fade, take_up::next_hop> {
        held_view<C, Paths> last; ///< the design of the last hop completed
    };

    template <typename C, std::size_t Paths>
    struct held_views<C, Paths, change::step, take_up::first_frame> {
        held_view<C, Paths> now; ///< the design of the hop in progress
    };

    template <typename C, std::size_t Paths>
    struct held_views<C, Paths, change::fade, take_up::first_frame> {
        held_view<C, Paths> now;    ///< the design of the hop in progress
        held_view<C, Paths> last;   ///< the design it is faded from, while it is
        std::uint32_t       fading; ///< 1 while the hop in progress is a fade
    };

    /// What one instance remembers.
    template <typename T, typename C, std::size_t In, std::size_t Hop, typename Held>
    struct state {
        C*                          ring;   ///< In x bound spectra
        std::uint32_t               bound;  ///< the spectra an input
        std::uint32_t               newest; ///< the newest spectrum's place
        std::uint32_t               place;  ///< the hop in progress's place in `heard`, 0 to 3
        std::uint32_t               count;  ///< the frames gathered of it
        Held                        held;   ///< the designs it reads besides the configuration's
        std::array<T, In * 4 * Hop> heard;  ///< the hop in progress and the 3 before, interleaved
    };

    /// The same where a state holds no design.
    template <typename T, typename C, std::size_t In, std::size_t Hop>
    struct state<T, C, In, Hop, void> {
        C*                          ring;   ///< In x bound spectra
        std::uint32_t               bound;  ///< the spectra an input
        std::uint32_t               newest; ///< the newest spectrum's place
        std::uint32_t               place;  ///< the hop in progress's place in `heard`, 0 to 3
        std::uint32_t               count;  ///< the frames gathered of it
        std::array<T, In * 4 * Hop> heard;  ///< the hop in progress and the 3 before, interleaved
    };

    /// What a call needs: one frame, and the transforms' scratch where the engine takes some.
    template <typename C, std::size_t Bins, typename Scratch, std::size_t ScratchSize>
    struct workspace {
        std::array<C, Bins>              frame;
        std::array<Scratch, ScratchSize> scratch;
    };

    template <typename C, std::size_t Bins, typename Scratch>
    struct workspace<C, Bins, Scratch, 0> {
        std::array<C, Bins> frame;
    };

} // namespace parts


/// An FIR from each of `In` channels to each of `Out`, each path's response of any length, in hops
/// of `Hop` frames. `Change` is what a design set between calls does to the hop that takes it up.
template <typename S, std::size_t In, std::size_t Out, std::size_t Hop,
          change Change = change::step, take_up When = take_up::next_hop,
          sum_order Order = sum_order::input_oldest>
class partitioned_fir {
  public:
    using input_port   = catenae::port<S, In>;                    ///< what it reads
    using output_port  = catenae::port<S, Out>;                   ///< what it writes
    using design_type  = partitioned_fir_design<S, In, Out, Hop>; ///< what it runs
    using spec_type    = typename design_type::spec_type;         ///< what its designer takes
    using value_type   = catenae::storage_t<S>;                   ///< a sample
    using bin_type     = catenae::complex<value_type>;            ///< a bin
    using scratch_type = typename design_type::scratch_type;      ///< of the transforms'

  private:
    static constexpr std::size_t k_bins  = design_type::bins;
    static constexpr std::size_t k_paths = In * Out;
    static constexpr bool        k_fades = Change == change::fade;
    static constexpr bool        k_next  = When == take_up::next_hop;

    using view_type  = parts::held_view<bin_type, k_paths>;
    using views_type = parts::held_views<bin_type, k_paths, Change, When>;

  public:
    using backing_value = bin_type; ///< one value of the backing: a bin

    static constexpr catenae::ratio rate_ratio{1, 1};  ///< 1:1
    static constexpr std::size_t    input_group = Hop; ///< a hop
    static constexpr catenae::ratio max_shortfall{catenae::narrow<std::uint32_t>(Hop - 1), 1};
    static constexpr catenae::ratio max_lead{0, 1};            ///< never ahead
    static constexpr std::size_t    output_quantum    = Hop;   ///< a hop whole
    static constexpr bool           is_in_place       = false; ///< it bursts
    static constexpr bool           has_exact_latency = false; ///< a response's delay is content

    static constexpr std::size_t inputs  = In;      ///< the input's channels
    static constexpr std::size_t outputs = Out;     ///< the output's channels
    static constexpr std::size_t hop     = Hop;     ///< frames a hop
    static constexpr bool        fades   = k_fades; ///< whether a new design is faded to

    /// What one instance remembers.
    using state = parts::state<value_type, bin_type, In, Hop,
                               std::conditional_t<!k_fades && k_next, void, views_type>>;

    /// What a call needs.
    using workspace = parts::workspace<bin_type, k_bins, scratch_type, design_type::scratch_size>;

    /// A partitioned FIR running `design`.
    explicit constexpr partitioned_fir(const design_type& design) noexcept
    : m_design(design) {}

    /// The stage of the design `design_type::from_spec()` makes, or its status. Outside the audio
    /// path.
    static catenae::expected<partitioned_fir, catenae::status>
    from_spec(const spec_type& spec, catenae::span<bin_type> table,
              catenae::span<scratch_type, design_type::scratch_size> scratch) noexcept {
        return catenae::made<partitioned_fir>(design_type::from_spec(spec, table, scratch));
    }

    /// The same where the transform takes no scratch.
    static catenae::expected<partitioned_fir, catenae::status>
    from_spec(const spec_type& spec, catenae::span<bin_type> table) noexcept {
        return catenae::made<partitioned_fir>(design_type::from_spec(spec, table));
    }

    /// The design it runs.
    constexpr const design_type& design() const noexcept {
        return m_design;
    }

    /// A new design, between calls only. It writes the configuration and nothing else: each state
    /// run through it takes the design up by `When`. The `longest_taps` it was made for is the
    /// binding's, silence's too: a longer response is cut to what the ring holds, with nothing
    /// said, and a chain at the audit level stops at the next call where the ring it asks for is
    /// another (`check::backing_changed`).
    constexpr void set_design(const design_type& design) noexcept {
        m_design = design;
    }

    /// The bins a ring bound for responses of up to `longest_taps` taps holds.
    static constexpr std::size_t backing_size_for(std::size_t longest_taps) noexcept {
        return design_type::backing_size_for(longest_taps);
    }

    /// The bins one state's ring holds: for the `longest_taps` the design was made for.
    constexpr std::size_t backing_size() const noexcept {
        return m_design.backing_size();
    }

    /// Binds the ring, as many spectra an input as it holds, which through a chain is what the
    /// design of that moment asks and no more, and brings it and the state to rest:
    /// silence before, nothing gathered, and the configuration's design the state's, so nothing is
    /// faded from a design the state held before.
    void reset(state& st, catenae::span<backing_value> ring) const noexcept {
        st.ring   = ring.data();
        st.bound  = catenae::narrow<std::uint32_t>(ring.size() / (In * k_bins));
        st.newest = 0;
        st.place  = 0;
        st.count  = 0;
        catenae::check_audit(st.bound >= 1u, catenae::check::invariant);
        for (backing_value& v : ring) {
            v = backing_value{};
        }
        for (value_type& v : st.heard) {
            v = value_type{};
        }
        if constexpr (k_fades) {
            hold_design(st.held.last);
        }
        if constexpr (!k_next) {
            hold_design(st.held.now);
        }
        if constexpr (k_fades && !k_next) {
            st.held.fading = 0;
        }
    }

    /// The frames into the hop; each hop, when its last frame arrives, out whole.
    std::size_t run(state& st, workspace& ws, catenae::span<const value_type> in,
                    catenae::span<value_type> out) const noexcept {
        const std::size_t frames = in.size() / In;
        catenae::check_audit(st.ring != nullptr && st.bound >= 1u, catenae::check::invariant);
        catenae::check_audit(st.count < Hop && st.place < 4u && st.newest < st.bound,
                             catenae::check::invariant);
        catenae::check_audit(out.size() >= outputs_for(st, frames) * Out,
                             catenae::check::index_out_of_range);
        const value_type* from    = in.data();
        std::size_t       left    = frames;
        std::size_t       written = 0;
        while (left > 0) {
            if constexpr (!k_next) {
                if (st.count == 0u) {
                    begin(st); // a hop's first frame: here alone a design is taken up
                }
            }
            const std::size_t take = std::min<std::size_t>(left, Hop - st.count);
            std::copy(from, from + take * In, st.heard.data() + (st.place * Hop + st.count) * In);
            from += take * In;
            left -= take;
            st.count += catenae::narrow<std::uint32_t>(take);
            if (st.count == Hop) {
                complete(st, ws, out.data() + written * Out);
                written += Hop;
                st.count = 0;
                st.place = (st.place + 1u) % 4u;
            }
        }
        return written;
    }

    /// Whether the state reads no table but the configuration's from here on. `next_hop`: a stage
    /// that steps, always; one that fades, once the hop faded to the configuration's design is out.
    /// `first_frame`: a stage that steps, once the hop in progress is out; one that fades, once
    /// the hop faded to the configuration's design is, which may be the hop after.
    constexpr bool settled(const state& st) const noexcept {
        bool result = true;
        if constexpr (k_fades && k_next) {
            result = same_view(st.held.last);
        }
        else if constexpr (k_fades) {
            result = same_view(st.held.now) && st.held.fading == 0u;
        }
        else if constexpr (!k_next) {
            result = same_view(st.held.now) || st.count == 0u;
        }
        else {
            static_cast<void>(st);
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

    /// (3 B + 1) Hop - 1, B the binding's `most_partitions()`: a frame of input is in the segments
    /// of its own hop and the 3 after, and partition B - 1 reads a segment 3 (B - 1) hops late.
    /// After so many zeros every spectrum a later hop reads is silence, whatever design has been
    /// set or is set later, before the flush or inside it, stepped to or faded to. The oldest in
    /// the ring can still hold the stream's end: the next hop writes over it before any sum.
    std::size_t tail_frames() const noexcept {
        return frames_after(m_design.most_partitions());
    }

    /// The same by the design's own longest path: every output after it is 0 exactly while the
    /// design stands, and for one set no later than the flush's first frame. A longer design set
    /// after it reads what the ring still holds. In a stage that fades, a shorter one set late in
    /// the flush can leave the hop that fades unmade, and the next hop fades from the old stream.
    std::size_t practical_tail_frames() const noexcept {
        return frames_after(m_design.longest_partitions());
    }

    /// None: a segment of zeros transforms to zeros, and a sum of their products is zeros.
    float flush_residue() const noexcept {
        return 0.0f;
    }

  private:
    /// A table and its counts, wherever they are held.
    struct reads {
        const bin_type*      table;
        const std::uint32_t* counts;
    };

    /// The zeros after an input's last frame that complete the last hop it can be heard in, through
    /// `p` partitions. With none a stage that fades still has the hop that fades to silence, whole
    /// where the design was set between hops: Hop zeros complete it, and under `first_frame`, where
    /// the hop in progress goes before it, 2 Hop - 1.
    static constexpr std::size_t frames_after(std::size_t p) noexcept {
        std::size_t result = parts::saturating_product(
                                 parts::saturating_sum(parts::saturating_product(p, 3u), 1u), Hop)
                             - 1u;
        if constexpr (k_fades) {
            result = p == 0u ? (k_next ? Hop : 2 * Hop - 1) : result;
        }
        return result;
    }

    /// The configuration's design's view into a state, in place: its counts are up to 496 bytes.
    void hold_design(view_type& held) const noexcept {
        held.table  = m_design.data();
        held.counts = m_design.counts();
    }

    static reads reads_of(const view_type& held) noexcept {
        return reads{held.table, held.counts.data()};
    }

    /// The design the hop that completes is of.
    reads now_read(const state& st) const noexcept {
        if constexpr (k_next) {
            static_cast<void>(st);
            return reads{m_design.data(), m_design.counts().data()};
        }
        else {
            return reads_of(st.held.now);
        }
    }

    /// Whether the hop that completes is a fade.
    bool is_faded(const state& st) const noexcept {
        if constexpr (k_fades && k_next) {
            return !same_view(st.held.last);
        }
        else if constexpr (k_fades) {
            return st.held.fading != 0u;
        }
        else {
            static_cast<void>(st);
            return false;
        }
    }

    /// Whether a view held is the configuration's design's: the same table and the same counts.
    constexpr bool same_view(const view_type& held) const noexcept {
        bool same = held.table == m_design.data();
        for (std::size_t path = 0; path < k_paths; ++path) {
            same = same && held.counts[path] == m_design.counts()[path];
        }
        return same;
    }

    /// `first_frame`: the hop that begins takes the configuration's design up.
    void begin(state& st) const noexcept {
        if constexpr (k_fades) {
            if (!same_view(st.held.now)) {
                st.held.last   = st.held.now;
                st.held.fading = 1;
            }
        }
        hold_design(st.held.now);
    }

    static void term(bin_type* y, const bin_type* h, const bin_type* x, bool first) noexcept {
        if (first) {
            partitioned_fir_first(y, h, x, k_bins);
        }
        else {
            partitioned_fir_add(y, h, x, k_bins);
        }
    }

    /// Input i's spectrum of 3 p hops ago.
    static const bin_type* spectrum(const state& st, std::size_t i, std::size_t p) noexcept {
        const std::size_t ago = 3 * p;
        const std::size_t at  = st.newest >= ago ? st.newest - ago : st.newest + st.bound - ago;
        return st.ring + (i * st.bound + at) * k_bins;
    }

    /// Output o's sum into `y`, its table's partitions from `h` on, each path held to what the ring
    /// keeps. @return whether it has a term.
    static bool sum(const state& st, const std::uint32_t* counts, const bin_type* h, std::size_t o,
                    bin_type* y) noexcept {
        const std::size_t most  = (st.bound - 1u) / 3u + 1u;
        bool              fresh = true;
        if constexpr (Order == sum_order::draft) {
            const bin_type* const from = h;
            for (std::size_t i = 0; i < In; ++i) {
                const std::size_t n = std::min<std::size_t>(counts[i * Out + o], most);
                for (std::size_t p = n; p-- > 1u;) {
                    term(y, h + p * k_bins, spectrum(st, i, p), fresh);
                    fresh = false;
                }
                h += counts[i * Out + o] * k_bins;
            }
            h = from;
            for (std::size_t i = 0; i < In; ++i) {
                if (counts[i * Out + o] != 0u) {
                    term(y, h, spectrum(st, i, 0), fresh);
                    fresh = false;
                }
                h += counts[i * Out + o] * k_bins;
            }
        }
        else {
            for (std::size_t i = 0; i < In; ++i) {
                const std::size_t n = std::min<std::size_t>(counts[i * Out + o], most);
                for (std::size_t k = 0; k < n; ++k) {
                    const std::size_t p = Order == sum_order::input_newest ? k : n - 1u - k;
                    term(y, h + p * k_bins, spectrum(st, i, p), fresh);
                    fresh = false;
                }
                h += counts[i * Out + o] * k_bins;
            }
        }
        return !fresh;
    }

    /// The bins of output o's paths in a table: what the next output's begin after.
    static std::size_t bins_of(const std::uint32_t* counts, std::size_t o) noexcept {
        std::size_t partitions = 0;
        for (std::size_t i = 0; i < In; ++i) {
            partitions += counts[i * Out + o];
        }
        return partitions * k_bins;
    }

    template <typename Plan>
    static void forward(const Plan& plan, bin_type* f, workspace& ws) noexcept {
        const catenae::span<bin_type, k_bins> frame(f, k_bins);
        if constexpr (design_type::scratch_size > 0) {
            plan.forward(frame, catenae::span<scratch_type, design_type::scratch_size>(ws.scratch));
        }
        else {
            static_cast<void>(ws);
            plan.forward(frame);
        }
    }

    /// The inverse of the workspace's frame, whose 2/N, and so 2^-e, is in the table.
    template <typename Plan>
    static void inverse(const Plan& plan, workspace& ws) noexcept {
        int e = 0;
        if constexpr (design_type::scratch_size > 0) {
            e = plan.inverse(ws.frame, ws.scratch);
        }
        else {
            e = plan.inverse(ws.frame);
        }
        catenae::check_audit(e == 1, catenae::check::invariant);
    }

    /// Each input's segment, the last 4 Hop frames, into the ring over its oldest spectrum.
    template <typename Plan>
    static void gather(const Plan& plan, state& st, workspace& ws) noexcept {
        constexpr std::size_t half = Hop / 2;
        st.newest                  = st.newest + 1u == st.bound ? 0u : st.newest + 1u;
        for (std::size_t i = 0; i < In; ++i) {
            bin_type* const f = st.ring + (i * st.bound + st.newest) * k_bins;
            for (std::size_t m = 0; m < 4; ++m) { // the oldest hop is after this one's place
                const value_type* const x =
                    st.heard.data() + (st.place + 1u + m) % 4u * Hop * In + i;
                for (std::size_t n = 0; n < half; ++n) { // {x[2n], x[2n + 1]}
                    f[m * half + n] = bin_type{x[2 * n * In], x[(2 * n + 1) * In]};
                }
            }
            forward(plan, f, ws);
        }
    }

    /// Output o's hop by the counts and the table from `h` on, in the last Hop / 2 of the
    /// workspace's frame, 2n in the real part and 2n + 1 in the other. @return those, or nullptr
    /// where no path is.
    template <typename Plan>
    static const bin_type* hop_of(const Plan& plan, const state& st, workspace& ws,
                                  const std::uint32_t* counts, const bin_type* h,
                                  std::size_t o) noexcept {
        bin_type* const y = ws.frame.data();
        if (!sum(st, counts, h, o, y)) {
            return nullptr;
        }
        inverse(plan, ws);
        return y + 3 * (Hop / 2);
    }

    /// The old design's hop, or the only one's, out: silence where no path is.
    static void put(value_type* to, const bin_type* y) noexcept {
        if (y == nullptr) {
            for (std::size_t n = 0; n < Hop; ++n) {
                to[n * Out] = value_type{};
            }
            return;
        }
        for (std::size_t n = 0; n < Hop / 2; ++n) {
            to[2 * n * Out]       = y[n].re;
            to[(2 * n + 1) * Out] = y[n].im;
        }
    }

    /// The new design's hop faded over the old one's: to silence where no path is.
    static void put_faded(value_type* to, const bin_type* y, workspace& ws) noexcept {
        if (y == nullptr) {
            std::fill_n(ws.frame.data(), Hop / 2, bin_type{});
            y = ws.frame.data();
        }
        partitioned_fir_fade(to, Out, y, Hop);
    }

    /// The hop just completed: the inputs' spectra, then each output's sum and its inverse's last
    /// Hop samples out, interleaved; in a faded hop the old design's, and the new one's faded over
    /// it.
    void complete(state& st, workspace& ws, value_type* to) const noexcept {
        constexpr auto plan = catenae::fft_plan<S>::template of<4 * Hop>();
        gather(plan, st, ws);
        const bool      fading = is_faded(st);
        const reads     now    = now_read(st);
        reads           first  = now;
        const bin_type* h_now  = now.table;
        if constexpr (k_fades) {
            first = fading ? reads_of(st.held.last) : now;
        }
        const bin_type* h = first.table;
        for (std::size_t o = 0; o < Out; ++o) {
            put(to + o, hop_of(plan, st, ws, first.counts, h, o));
            h += bins_of(first.counts, o);
            if constexpr (k_fades) {
                if (fading) {
                    put_faded(to + o, hop_of(plan, st, ws, now.counts, h_now, o), ws);
                    h_now += bins_of(now.counts, o);
                }
            }
        }
        if constexpr (k_fades) {
            if (fading) { // the design faded from is read no more
                end_fade(st);
            }
        }
    }

    /// The faded hop is out: under `next_hop` the state's view is the design it was faded to.
    void end_fade(state& st) const noexcept {
        if constexpr (k_next) {
            hold_design(st.held.last);
        }
        else {
            st.held.fading = 0;
        }
    }

    design_type m_design;
};


SKETCH4_END_NAMESPACE


namespace catenae {

    template <typename S, std::size_t In, std::size_t Out, std::size_t Hop, sketch4::change Change,
              sketch4::take_up When, sketch4::sum_order Order>
    struct is_stage<sketch4::partitioned_fir<S, In, Out, Hop, Change, When, Order>>
    : std::true_type {};

    /// The stage views its design's table; its state views the backing besides.
    template <typename S, std::size_t In, std::size_t Out, std::size_t Hop, sketch4::change Change,
              sketch4::take_up When, sketch4::sum_order Order>
    struct holds_view<sketch4::partitioned_fir<S, In, Out, Hop, Change, When, Order>>
    : std::true_type {};

    template <typename S, std::size_t In, std::size_t Out, std::size_t Hop>
    struct holds_view<sketch4::partitioned_fir_design<S, In, Out, Hop>> : std::true_type {};

    /// A spec views each path's taps.
    template <typename S, std::size_t In, std::size_t Out>
    struct holds_view<sketch4::partitioned_fir_spec<S, In, Out>> : std::true_type {};

    template <typename T>
    struct holds_view<sketch4::sized_table_view<T>> : std::true_type {};

} // namespace catenae

#endif // CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_FOURTH_PARTITIONED_FIR_SKETCH4_H

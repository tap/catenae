// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/second): the first sketch's partitioned convolution
// revised by what its two reports found, over catenae's public surface, as an author outside the
// library writes a stage (docs/contracts/outside.md). Nothing in the library builds on it;
// README.md says what was changed, and what each change measured.
//
//   sketch2::partitioned_fir_spec<S, In, Out>                    each path's taps, a span of any length
//   sketch2::partitioned_fir_design<S, In, Out, Hop>             a view of the packed table, each path's count
//   sketch2::partitioned_fir<S, In, Out, Hop, Spread, Exchange>  the stage
//   sketch2::sized_table_view<T>                                 a view whose length is a run-time number
//
// The arithmetic, per hop k, is the first sketch's: each input channel i's segment of 2 Hop frames
// is transformed to X_i[k], Hop + 1 bins, into a ring over the oldest; each output channel o's
// frame is the sum of H_io[p] X_i[k - p], bin by bin, and its inverse transform's last Hop samples
// are the output. What is fixed here, and what is new:
//
//   The sum      one order, the first sketch's sum_order::older_first with first_term::overwrites:
//                every partition p >= 1, over i ascending and within i from P_io - 1 down to 1,
//                then partition 0 over i ascending; a sum's first term is written, the rest added.
//   The ring     bins of catenae::complex<storage>, a backing.
//   The table    packed: path after path with no room for the longest, the paths in the order the
//                sum reads them (output after output, an output's inputs ascending), a path's
//                partitions ascending. A path's place is the sum of the counts ahead of it, which
//                the stage accumulates as it walks the paths: the design holds no offsets.
//   The serial   set_design() counts; a state latches the count and the design's view, and a
//                call that finds another makes the spread sums again (Spread), or fades (below).
//   The share    Spread, the older terms due once `count` frames are gathered, in 32-bit
//                arithmetic with no division by a number known only when it runs.
//   The fade     exchange::fade: the hop that completes after a design is set is the old design's
//                sum faded to the new design's, old + (new - old) (n + 1) / Hop, in the kernel.
//   The designer from_spec() in the stage's own type, in place in the table; from_spec_double()
//                is the first sketch's.

#ifndef CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_SECOND_PARTITIONED_FIR_SKETCH2_H
#define CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_SECOND_PARTITIONED_FIR_SKETCH2_H

#include "catenae/fft.h"
#include "catenae/stage.h"

// The sketch's names carry the check level's word and the FFT back ends', as an outside library's
// that holds a transform do (docs/contracts/outside.md).
#define SKETCH2_BEGIN_NAMESPACE                                                                                        \
    namespace sketch2 {                                                                                                \
        inline namespace CATENAE_CHECKS_NAMESPACE {                                                                    \
            inline namespace CATENAE_FFT_NAMESPACE {

#define SKETCH2_END_NAMESPACE                                                                                          \
    }                                                                                                                  \
    }                                                                                                                  \
    }

// 1: the share is stepped, a frame at a time, with no division at all; 0, the default: it is the
// closed form, whose one division is by Spread, a constant of the type, in 32 bits.
#ifndef SKETCH2_SHARE_STEPPED
#define SKETCH2_SHARE_STEPPED 0
#endif

namespace sketch2 {

    using catenae::operator|;

} // namespace sketch2

SKETCH2_BEGIN_NAMESPACE


// The compiled kernel (partitioned_fir_kernel2.cpp), at contraction off and scalar under GCC: h is
// one partition's spectrum, x one input spectrum, y the frame the sum is made in, each `bins`
// values. (c + id)(a + ib) is (ac - bd) + i(ad + bc), each product rounded, then each sum.

/// y[b] = h[b] x[b], for b below `bins`: a sum's first term, which overwrites.
void partitioned_fir_first(catenae::complex<float>* y, const catenae::complex<float>* h,
                           const catenae::complex<float>* x, std::size_t bins) noexcept;
void partitioned_fir_first(catenae::complex<double>* y, const catenae::complex<double>* h,
                           const catenae::complex<double>* x, std::size_t bins) noexcept;

/// y[b] = y[b] + h[b] x[b], for b below `bins`: each product's two parts, then each added to y.
void partitioned_fir_add(catenae::complex<float>* y, const catenae::complex<float>* h, const catenae::complex<float>* x,
                         std::size_t bins) noexcept;
void partitioned_fir_add(catenae::complex<double>* y, const catenae::complex<double>* h,
                         const catenae::complex<double>* x, std::size_t bins) noexcept;

/// The fade of one hop: to[n stride] = old + (new - old) w[n] for n below `hop`, w[n] = (n + 1) / hop
/// in the samples' type, old what to[n stride] holds, new the sample `fresh` holds as an inverse
/// transform leaves it (2n in fresh[n].re, 2n + 1 in fresh[n].im). The difference, its product and
/// the sum are each rounded.
void partitioned_fir_fade(float* to, std::size_t stride, const catenae::complex<float>* fresh,
                          std::size_t hop) noexcept;
void partitioned_fir_fade(double* to, std::size_t stride, const catenae::complex<double>* fresh,
                          std::size_t hop) noexcept;


/// What a design set between calls does to the hop that completes next.
enum class exchange : std::uint8_t {
    step, ///< it is the new design's, whole: the output steps
    fade, ///< it is the old design's sum faded to the new design's over its Hop frames
};

/// What a state compares to see that its configuration's design is another.
enum class latch_by : std::uint8_t {
    serial_and_view, ///< the count of set_design() calls, and the table's address and the counts
    serial_only,     ///< the count alone: for measuring what the view adds (README.md)
};


/// Whether a float or a double is finite, by its bits: no maths library, no comparison.
template <typename T>
bool is_finite(T v) noexcept {
    using fields = catenae::ieee_fields<T>;
    typename fields::bits b{};
    std::memcpy(&b, &v, sizeof b);
    return (b & fields::exponent) != fields::exponent;
}

/// Whether a float or a double is a zero of either sign, by its bits.
template <typename T>
bool is_zero(T v) noexcept {
    using fields = catenae::ieee_fields<T>;
    typename fields::bits b{};
    std::memcpy(&b, &v, sizeof b);
    return (b & fields::magnitude) == 0u;
}


/// a b in `Size`, or its largest value where the product does not fit: a size that saturates is
/// refused by whoever is asked for the storage, where one that wraps is believed. Outside the
/// audio path: it divides.
template <typename Size>
constexpr Size saturating_product(Size a, Size b) noexcept {
    constexpr Size most = std::numeric_limits<Size>::max();
    return a != 0u && b > most / a ? most : static_cast<Size>(a * b);
}

/// a + b in `Size`, or its largest value where the sum does not fit.
template <typename Size>
constexpr Size saturating_sum(Size a, Size b) noexcept {
    constexpr Size most = std::numeric_limits<Size>::max();
    return b > most - a ? most : static_cast<Size>(a + b);
}


/// `terms` as a quotient and a remainder by Spread: made where a design is taken up.
struct share {
    std::uint32_t whole; ///< terms / Spread
    std::uint32_t part;  ///< terms % Spread
};

/// The share of `terms`: one division by Spread, a constant, in 32 bits.
template <std::uint32_t Spread>
constexpr share share_of(std::uint32_t terms) noexcept {
    return share{terms / Spread, terms % Spread};
}

/// The older terms due once `count` frames of a hop are gathered: min(terms, ceil(terms count /
/// Spread)), from the share. whole count is below terms, and part count below Spread squared, at
/// most 2^30 for a hop to 32,768: nothing passes 32 bits, and the one division is by the constant.
template <std::uint32_t Spread>
constexpr std::uint32_t share_due(share s, std::uint32_t terms, std::uint32_t count) noexcept {
    return count >= Spread ? terms : s.whole * count + (s.part * count + (Spread - 1u)) / Spread;
}

/// The same count, stepped: where the share stands after `at` frames.
struct share_steps {
    std::uint32_t acc; ///< (terms at + Spread - 1) % Spread, while `due` is below the terms
    std::uint32_t due; ///< the terms due after `at` frames
    std::uint32_t at;  ///< the frames stepped
};

/// No frame stepped.
template <std::uint32_t Spread>
constexpr share_steps share_steps_start() noexcept {
    return share_steps{Spread - 1u, 0u, 0u};
}

/// Steps the share to `count` frames, an addition a frame and a subtraction a term: no division.
template <std::uint32_t Spread>
constexpr void share_step_to(share_steps& s, std::uint32_t terms, std::uint32_t count) noexcept {
    while (s.at < count) {
        ++s.at;
        if (s.due < terms) {
            s.acc += terms; // below Spread + terms
            while (s.acc >= Spread && s.due < terms) {
                s.acc -= Spread;
                ++s.due;
            }
        }
    }
}


/// Values of `const T` a configuration reads and does not own, their count a number known when
/// it runs: the first sketch's, unchanged.
template <typename T>
class sized_table_view {
    static_assert(!std::is_const<T>::value && !std::is_volatile<T>::value, "sketch: a view of the values' own type");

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

    /// Storage the caller wrote, a designer's among them: writable, so not a temporary of consts.
    explicit constexpr sized_table_view(catenae::span<T> written) noexcept
    : m_values(written.data())
    , m_size(written.size()) {}

    constexpr const T* data() const noexcept {
        return m_values;
    }

    constexpr std::size_t size() const noexcept {
        return m_size;
    }

    constexpr catenae::span<const T> values() const noexcept {
        return catenae::span<const T>(m_values, m_size);
    }

  private:
    const T*    m_values;
    std::size_t m_size;
};


/// What a designer is asked for: each path's taps, path (i, o) at `i * Out + o`, a span of any
/// length and empty for a path that is absent; and the most partitions a state's ring is bound
/// for, 0 for the longest path's own. `partitioned_fir_spec{}` is no path at all: silence.
template <typename S, std::size_t In, std::size_t Out>
struct partitioned_fir_spec {
    using value_type     = catenae::storage_t<S>;
    using responses_type = std::array<catenae::span<const value_type>, In * Out>;

    responses_type responses{};         ///< each path's taps
    std::uint32_t  most_partitions = 0; ///< the ring's spectra a channel; 0, the longest path's

    /// A copy with these responses.
    constexpr partitioned_fir_spec with_responses(const responses_type& value) const noexcept {
        return catenae::with(*this, &partitioned_fir_spec::responses, value);
    }

    /// A copy with this `most_partitions`.
    constexpr partitioned_fir_spec with_most_partitions(std::uint32_t value) const noexcept {
        return catenae::with(*this, &partitioned_fir_spec::most_partitions, value);
    }

    /// A copy with path (i, o)'s taps: one element of a member, so written by hand.
    constexpr partitioned_fir_spec with_response(std::size_t i, std::size_t o,
                                                 catenae::span<const value_type> taps) const noexcept {
        partitioned_fir_spec copy   = *this;
        copy.responses[i * Out + o] = taps;
        return copy;
    }
};


/// The partitions' spectra a partitioned FIR multiplies by, viewed, packed: the sum of the paths'
/// counts spectra of Hop + 1 bins and no more, path after path in the order a hop's sum reads them,
/// output after output and an output's inputs ascending, each path's partitions ascending. Each
/// spectrum is its partition's Hop taps and Hop zeros through the transform of 2 Hop, over Hop
/// (2/N), as fft_fir_design's is. It holds each path's count, the longest of them, and the most
/// partitions a state's ring is bound for.
template <typename S, std::size_t In, std::size_t Out, std::size_t Hop>
class partitioned_fir_design {
    static_assert(std::is_same<S, float>::value || std::is_same<S, double>::value,
                  "sketch: a partitioned FIR is float or double");
    static_assert(In >= 1 && Out >= 1, "sketch: a partitioned FIR has an input and an output");
    static_assert(Hop % 2 == 0 && Hop <= 32768 && catenae::fft_accepts_constant<S>(2 * Hop),
                  "sketch: twice the hop is a length the format's constant FFT plan takes");

  public:
    using value_type   = catenae::storage_t<S>;                         ///< one part of a bin
    using bin_type     = catenae::complex<value_type>;                  ///< one bin
    using spec_type    = partitioned_fir_spec<S, In, Out>;              ///< what from_spec() takes
    using scratch_type = typename catenae::fft_plan<S>::scratch_type;   ///< an entry of the own transform's scratch
    using counts_type  = std::array<std::uint32_t, In * Out>;           ///< each path's partitions, (i, o) at i Out + o

    static constexpr std::size_t hop    = Hop;      ///< frames a hop, and taps a partition
    static constexpr std::size_t length = 2 * Hop;  ///< the transform's N
    static constexpr std::size_t bins   = Hop + 1;  ///< N/2 + 1
    static constexpr std::size_t paths  = In * Out; ///< the matrix

    /// The scratch from_spec() takes: the own transform's, none on the library's own engines.
    static constexpr std::size_t scratch_size = catenae::fft_scratch_size<S>(length);

    /// The complex doubles from_spec_double() works in: one frame, and the double transform's
    /// scratch where its engine takes some.
    static constexpr std::size_t double_workspace_size = bins + catenae::fft_scratch_size<double>(length);

    /// The most terms a design holds: the cursor of a spread sum counts them in 32 bits.
    static constexpr std::uint32_t most_terms = 0x7FFFFFFFu;

    /// The partitions a response of `taps` taps is cut into.
    static constexpr std::size_t partitions_for(std::size_t taps) noexcept {
        return taps / Hop + (taps % Hop != 0 ? 1u : 0u);
    }

    /// The bins a packed table of these counts holds, in `Size`: the largest value where they do
    /// not fit it.
    template <typename Size = std::size_t>
    static constexpr Size table_size(const counts_type& counts) noexcept {
        Size total = 0;
        for (const std::uint32_t count : counts) {
            total = saturating_sum<Size>(total, count > std::numeric_limits<Size>::max()
                                                    ? std::numeric_limits<Size>::max()
                                                    : static_cast<Size>(count));
        }
        return saturating_product<Size>(total, catenae::narrow<Size>(bins));
    }

    /// The bins a packed table holds for responses of these counts of taps: what from_spec()'s
    /// storage is sized by.
    static constexpr std::size_t table_size_for(const std::array<std::size_t, paths>& taps) noexcept {
        std::size_t total = 0;
        for (const std::size_t n : taps) {
            total = saturating_sum<std::size_t>(total, partitions_for(n));
        }
        return saturating_product<std::size_t>(total, bins);
    }

    /// The bins the first sketch's table held for the same counts: every path the longest's room.
    static constexpr std::size_t unpacked_table_size(const counts_type& counts) noexcept {
        std::uint32_t longest = 0;
        for (const std::uint32_t count : counts) {
            longest = count > longest ? count : longest;
        }
        return saturating_product<std::size_t>(saturating_product<std::size_t>(paths, longest), bins);
    }

    /// The spectra a channel's ring holds for `most_partitions`: at least the newest.
    static constexpr std::size_t ring_partitions_for(std::size_t most_partitions) noexcept {
        return most_partitions == 0 ? 1u : most_partitions;
    }

    /// The bins a ring of In channels bound for `most_partitions` holds, in `Size`, saturating.
    template <typename Size = std::size_t>
    static constexpr Size ring_size_for(Size most_partitions) noexcept {
        return saturating_product<Size>(
            saturating_product<Size>(catenae::narrow<Size>(In), most_partitions == 0 ? Size{1} : most_partitions),
            catenae::narrow<Size>(bins));
    }

    /// The design of `spec` in the stage's own type: each partition's Hop taps are written into
    /// its place in `table`, transformed there by `fft_plan<S>` and scaled by 1/Hop in S, so it
    /// takes no workspace, only the transform's scratch where its engine has some, and a float
    /// design links no double. Outside the audio path. It refuses, writing nothing: a tap that is
    /// not finite (`invalid_argument`); a `most_partitions` that is not 0 and is below the longest
    /// path's partitions; a `table` shorter than `table_size(counts)`; and a table, a ring or a
    /// count of terms that does not fit its type (`out_of_range`). A bin that does not fit S is
    /// `out_of_range` too, the table then written in part.
    static catenae::expected<partitioned_fir_design, catenae::status>
    from_spec(const spec_type& spec, catenae::span<bin_type> table,
              catenae::span<scratch_type, scratch_size> scratch) noexcept {
        counts_type           counts{};
        std::uint32_t         longest = 0;
        std::uint32_t         most    = 0;
        catenae::status       refused = catenae::status::invalid_argument;
        if (!survey(spec, table.size(), counts, longest, most, refused)) {
            return catenae::unexpected(refused);
        }
        constexpr auto   plan  = catenae::fft_plan<S>::template of<length>();
        const value_type scale = static_cast<value_type>(Hop); // 2/N as a division: exact at a power of two
        bool             fits  = true;
        bin_type*        slot  = table.data();
        for (std::size_t o = 0; o < Out; ++o) {
            for (std::size_t i = 0; i < In; ++i) {
                const catenae::span<const value_type> taps = spec.responses[i * Out + o];
                for (std::size_t p = 0; p < counts[i * Out + o]; ++p) {
                    for (std::size_t k = 0; k < bins; ++k) {
                        slot[k] = bin_type{};
                    }
                    const value_type* const h = taps.data() + p * Hop;
                    const std::size_t       n = std::min(Hop, taps.size() - p * Hop);
                    for (std::size_t k = 0; k < n; ++k) { // the forward reads {x[2n], x[2n + 1]}
                        if (k % 2 == 0) {
                            slot[k / 2].re = h[k];
                        }
                        else {
                            slot[k / 2].im = h[k];
                        }
                    }
                    if constexpr (scratch_size > 0) {
                        plan.forward(catenae::span<bin_type, bins>(slot, bins), scratch);
                    }
                    else {
                        static_cast<void>(scratch);
                        plan.forward(catenae::span<bin_type, bins>(slot, bins));
                    }
                    for (std::size_t k = 0; k < bins; ++k) {
                        const value_type re = slot[k].re / scale;
                        const value_type im = slot[k].im / scale;
                        fits                = fits && is_finite(re) && is_finite(im);
                        slot[k]             = bin_type{re, im};
                    }
                    slot += bins;
                }
            }
        }
        if (!fits) {
            return catenae::unexpected(catenae::status::out_of_range);
        }
        return partitioned_fir_design(table.data(), counts, most, longest);
    }

    /// The first sketch's designer, into the packed table: each partition through the double
    /// transform in `workspace`, scaled in double and rounded once to S. Its refusals are
    /// from_spec()'s. In float a bin cannot fail to fit: the taps do not overflow a double.
    static catenae::expected<partitioned_fir_design, catenae::status>
    from_spec_double(const spec_type& spec, catenae::span<bin_type> table,
                     catenae::span<catenae::complex<double>, double_workspace_size> workspace) noexcept {
        static_assert(catenae::fft_accepts_constant<double>(length),
                      "sketch: twice the hop is a length the double FFT's constant plan takes");
        using traits = catenae::sample_traits<value_type>;
        counts_type           counts{};
        std::uint32_t         longest = 0;
        std::uint32_t         most    = 0;
        catenae::status       refused = catenae::status::invalid_argument;
        if (!survey(spec, table.size(), counts, longest, most, refused)) {
            return catenae::unexpected(refused);
        }
        constexpr auto plan  = catenae::fft_plan<double>::of<length>();
        const double   scale = static_cast<double>(Hop);
        bool           fits  = true;
        bin_type*      slot  = table.data();
        for (std::size_t o = 0; o < Out; ++o) {
            for (std::size_t i = 0; i < In; ++i) {
                const catenae::span<const value_type> taps = spec.responses[i * Out + o];
                for (std::size_t p = 0; p < counts[i * Out + o]; ++p) {
                    for (catenae::complex<double>& v : workspace) {
                        v = catenae::complex<double>{0.0, 0.0};
                    }
                    const value_type* const h = taps.data() + p * Hop;
                    const std::size_t       n = std::min(Hop, taps.size() - p * Hop);
                    for (std::size_t k = 0; k < n; ++k) {
                        if (k % 2 == 0) {
                            workspace[k / 2].re = static_cast<double>(h[k]);
                        }
                        else {
                            workspace[k / 2].im = static_cast<double>(h[k]);
                        }
                    }
                    if constexpr (double_workspace_size > bins) {
                        plan.forward(workspace.template first<bins>(), workspace.template subspan<bins>());
                    }
                    else {
                        plan.forward(workspace);
                    }
                    for (std::size_t k = 0; k < bins; ++k) {
                        const value_type re = traits::make_coeff(workspace[k].re / scale);
                        const value_type im = traits::make_coeff(workspace[k].im / scale);
                        fits                = fits && is_finite(re) && is_finite(im);
                        slot[k]             = bin_type{re, im};
                    }
                    slot += bins;
                }
            }
        }
        if (!fits) {
            return catenae::unexpected(catenae::status::out_of_range);
        }
        return partitioned_fir_design(table.data(), counts, most, longest);
    }

    /// A design from a packed table made elsewhere, its counts and its `most_partitions`,
    /// checked by the values' bits: the table's length what the counts ask, every part finite,
    /// every partition's DC and Nyquist bins real, and `most_partitions` 0 or at least the longest
    /// path. A table that fails reaches the handler. It reads the bits (`catenae/ieee_fields.h`),
    /// so it is not a constant expression in C++17: from_constant_table() is.
    static partitioned_fir_design from_table(sized_table_view<bin_type> table, const counts_type& counts,
                                             std::uint32_t most_partitions) noexcept {
        const std::uint32_t longest = longest_of(counts);
        const std::size_t   terms   = terms_of(counts);
        bool ok = table.size() == table_size(counts) && table.size() != std::numeric_limits<std::size_t>::max()
                  && (most_partitions == 0 || most_partitions >= longest) && terms <= most_terms;
        for (std::size_t p = 0; ok && p < terms; ++p) {
            const bin_type* const h = table.data() + p * bins;
            for (std::size_t k = 0; k < bins; ++k) {
                ok = ok && is_finite(h[k].re) && is_finite(h[k].im);
            }
            ok = ok && is_zero(h[0].im) && is_zero(h[bins - 1].im);
        }
        catenae::check_always(ok, catenae::check::table_rejected);
        return partitioned_fir_design(table.data(), counts, most_partitions == 0 ? longest : most_partitions, longest);
    }

    /// The same from a table that is a constant, checked by comparisons as the library's table
    /// designs are, none of them an equality: a table that fails does not initialise a constant.
    static constexpr partitioned_fir_design from_constant_table(sized_table_view<bin_type> table,
                                                                const counts_type&         counts,
                                                                std::uint32_t most_partitions) noexcept {
        constexpr value_type most    = std::numeric_limits<value_type>::max();
        const std::uint32_t  longest = longest_of(counts);
        const std::size_t    terms   = terms_of(counts);
        bool ok = table.size() == table_size(counts) && table.size() != std::numeric_limits<std::size_t>::max()
                  && (most_partitions == 0 || most_partitions >= longest) && terms <= most_terms;
        for (std::size_t p = 0; ok && p < terms; ++p) {
            const bin_type* const h = table.data() + p * bins;
            for (std::size_t k = 0; k < bins; ++k) {
                ok = ok && h[k].re <= most && h[k].re >= -most && h[k].im <= most && h[k].im >= -most;
            }
            ok = ok && !(h[0].im < value_type{}) && !(h[0].im > value_type{}) && !(h[bins - 1].im < value_type{})
                 && !(h[bins - 1].im > value_type{});
        }
        catenae::check_always(ok, catenae::check::table_rejected);
        return partitioned_fir_design(table.data(), counts, most_partitions == 0 ? longest : most_partitions, longest);
    }

    /// Path (i, o)'s count of partitions: 0 for a path that is absent.
    constexpr std::uint32_t partitions(std::size_t i, std::size_t o) const noexcept {
        return m_counts[i * Out + o];
    }

    /// Every path's count, path (i, o) at `i * Out + o`.
    constexpr const counts_type& counts() const noexcept {
        return m_counts;
    }

    /// The longest path's count, held: nothing loops for it.
    constexpr std::uint32_t longest_partitions() const noexcept {
        return m_longest;
    }

    /// The most partitions a state is bound for.
    constexpr std::uint32_t most_partitions() const noexcept {
        return m_most;
    }

    /// The sum of every path's count: the products of Hop + 1 bins a hop takes.
    constexpr std::size_t terms() const noexcept {
        return terms_of(m_counts);
    }

    /// The partitions ahead of path (i, o) in the table: the counts of every output before o, and
    /// of o's inputs before i.
    constexpr std::size_t offset(std::size_t i, std::size_t o) const noexcept {
        std::size_t before = 0;
        for (std::size_t oo = 0; oo < Out; ++oo) {
            for (std::size_t ii = 0; ii < In; ++ii) {
                if (oo < o || (oo == o && ii < i)) {
                    before += m_counts[ii * Out + oo];
                }
            }
        }
        return before;
    }

    /// Path (i, o)'s partition p, Hop + 1 bins.
    constexpr const bin_type* partition(std::size_t i, std::size_t o, std::size_t p) const noexcept {
        return m_table + (offset(i, o) + p) * bins;
    }

    /// The table's first bin.
    constexpr const bin_type* data() const noexcept {
        return m_table;
    }

    /// The table, `table_size(counts())` bins.
    constexpr catenae::span<const bin_type> table() const noexcept {
        return catenae::span<const bin_type>(m_table, table_size(m_counts));
    }

    /// Whether `other` views what this design views: the same table and the same counts.
    constexpr bool same_as(const partitioned_fir_design& other) const noexcept {
        bool same = m_table == other.m_table && m_most == other.m_most;
        for (std::size_t path = 0; path < paths; ++path) {
            same = same && m_counts[path] == other.m_counts[path];
        }
        return same;
    }

  private:
    constexpr partitioned_fir_design(const bin_type* table, const counts_type& counts, std::uint32_t most,
                                     std::uint32_t longest) noexcept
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
            sum = saturating_sum<std::size_t>(sum, count);
        }
        return sum;
    }

    /// What both designers ask before they write: the taps finite, the counts, and whether the
    /// table and the ring they ask for exist. @return whether they do; if not, `why` is the refusal.
    static bool survey(const spec_type& spec, std::size_t table_bins, counts_type& counts, std::uint32_t& longest,
                       std::uint32_t& most, catenae::status& why) noexcept {
        bool        finite = true;
        std::size_t terms  = 0;
        for (std::size_t path = 0; path < paths; ++path) {
            const catenae::span<const value_type> taps = spec.responses[path];
            for (const value_type v : taps) {
                finite = finite && is_finite(v);
            }
            const std::size_t count = partitions_for(taps.size());
            terms                   = saturating_sum<std::size_t>(terms, count);
            if (count <= most_terms) {
                counts[path] = catenae::narrow<std::uint32_t>(count);
                longest      = counts[path] > longest ? counts[path] : longest;
            }
        }
        most                     = spec.most_partitions == 0 ? longest : spec.most_partitions;
        const std::size_t needed = table_size(counts);
        const bool        exists = terms <= most_terms && needed != std::numeric_limits<std::size_t>::max()
                            && ring_size_for<std::size_t>(most) != std::numeric_limits<std::size_t>::max();
        const bool        fits   = exists && most >= longest && table_bins >= needed;
        why                      = finite ? catenae::status::out_of_range : catenae::status::invalid_argument;
        return finite && fits;
    }

    const bin_type* m_table;   ///< the caller's table, packed
    counts_type     m_counts;  ///< each path's partitions
    std::uint32_t   m_most;    ///< the ring's spectra a channel
    std::uint32_t   m_longest; ///< the longest path's partitions
};


namespace parts {

    /// The workspace: the frame, and the transforms' scratch where the engine takes some.
    template <typename C, std::size_t Frame, typename Scratch, std::size_t ScratchSize>
    struct frame_workspace {
        std::array<C, Frame>             frame;   ///< a segment, then its bins; or an output's sum, then its samples
        std::array<Scratch, ScratchSize> scratch; ///< the transforms' (`fft_scratch_size`)
    };

    template <typename C, std::size_t Frame, typename Scratch>
    struct frame_workspace<C, Frame, Scratch, 0> {
        std::array<C, Frame> frame; ///< a segment, then its bins; or an output's sum, then its samples
    };

    /// What a state keeps of a design: the count of set_design() calls it was taken up at, and
    /// its view. Step, the view is compared and never read through; in a fade it is read.
    template <typename C, std::size_t Paths>
    struct latch {
        const C*                         table;  ///< the design's table
        std::array<std::uint32_t, Paths> counts; ///< its counts
        std::uint32_t                    serial; ///< the configuration's serial when it was taken up
    };

    /// Where a spread sum stands: its design's older terms and their share, and the next term.
    struct cursor {
        std::uint32_t terms;   ///< the older terms of a hop, held to the ring
        std::uint32_t whole;   ///< terms / Spread
        std::uint32_t part;    ///< terms % Spread
        std::uint32_t done;    ///< the terms of the coming hop summed so far
        std::uint32_t at_o;    ///< the output the next term is of
        std::uint32_t at_i;    ///< its input
        std::uint32_t at_p;    ///< its partition, or 0 before its path is opened
        std::uint32_t at_base; ///< the partitions ahead of that path in the table
        std::uint32_t fresh;   ///< 1 while output `at_o`'s sum has no term
        share_steps   steps;   ///< the share, where it is stepped
    };

    /// The design a state's sums are of (spread), or that made its last completed hop (fade).
    template <typename C, std::size_t Paths, bool Held>
    struct latch_storage {
        latch<C, Paths> made;
    };

    template <typename C, std::size_t Paths>
    struct latch_storage<C, Paths, false> {};

    /// The partial sums of the coming hop, and how far they have come.
    template <typename C, std::size_t Frames, bool Spread>
    struct spread_storage {
        std::array<C, Frames> partial; ///< each output's sum so far, Hop + 1 bins each
        cursor                at;      ///< the next term
    };

    template <typename C, std::size_t Frames>
    struct spread_storage<C, Frames, false> {};

    /// A fade that spreads: the new design's partial sums beside the old design's.
    template <typename C, std::size_t Paths, std::size_t Frames, bool FadeSpread>
    struct fade_storage {
        std::array<C, Frames> partial; ///< the new design's sums so far
        cursor                at;      ///< its next term
        latch<C, Paths>       to;      ///< the design those sums are of
        std::uint32_t         active;  ///< 1 while the coming hop is a fade
    };

    template <typename C, std::size_t Paths, std::size_t Frames>
    struct fade_storage<C, Paths, Frames, false> {};

} // namespace parts


/// An FIR from each of `In` channels to each of `Out`, each path's response of any length, by
/// uniformly partitioned overlap-save in hops of `Hop` frames. `Spread` is where a hop's work
/// falls: 0, all of it on the call that completes the hop; or a count of frames from 1 to Hop by
/// whose arrival every older term of the coming hop has been summed, min(T, ceil(T count / Spread))
/// of the T after `count` frames (Spread = Hop is the proportional rule: no number is chosen).
/// `Exchange` is what a design set between calls does to the hop that completes next.
template <typename S, std::size_t In, std::size_t Out, std::size_t Hop, std::size_t Spread = 0,
          exchange Exchange = exchange::step, latch_by Latch = latch_by::serial_and_view>
class partitioned_fir {
  public:
    using input_port  = catenae::port<S, In>;                    ///< what it reads
    using output_port = catenae::port<S, Out>;                   ///< what it writes
    using design_type = partitioned_fir_design<S, In, Out, Hop>; ///< what it runs
    using spec_type   = typename design_type::spec_type;         ///< what its designer takes
    using value_type  = catenae::storage_t<S>;                   ///< a sample
    using bin_type    = catenae::complex<value_type>;            ///< a bin

  private:
    static constexpr std::size_t   k_bins    = Hop + 1;
    static constexpr std::size_t   k_paths   = In * Out;
    static constexpr bool          k_spreads = Spread != 0;
    static constexpr bool          k_fades   = Exchange == exchange::fade;
    static constexpr bool          k_by_view = Latch == latch_by::serial_and_view;
    static constexpr bool          k_latches = k_spreads || k_fades;
    static constexpr std::uint32_t k_divisor = catenae::narrow<std::uint32_t>(Spread == 0 ? 1 : Spread);
    static constexpr std::size_t   k_scratch = catenae::fft_scratch_size<S>(2 * Hop);
    using scratch_type                       = typename catenae::fft_plan<S>::scratch_type;
    using latch_type                         = parts::latch<bin_type, k_paths>;

    static_assert(Spread <= Hop, "sketch: the frames a hop's older partitions are spread over are at most the hop");
    static_assert(k_by_view || !k_fades, "sketch: a fade reads the design it fades from, so its state holds the view");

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
    static constexpr bool        fades   = k_fades; ///< whether an exchange is faded

    /// What one instance remembers: the view of its backing, the segment, and what it keeps of
    /// a design.
    struct state {
        bin_type*                        ring;     ///< In x bound spectra
        std::uint32_t                    bound;    ///< the spectra a channel
        std::uint32_t                    newest;   ///< the newest spectrum's slot
        std::uint32_t                    count;    ///< the frames in `held`
        std::array<value_type, In * Hop> held;     ///< this hop so far, interleaved
        std::array<value_type, In * Hop> previous; ///< the hop before, by channel
        parts::latch_storage<bin_type, In * Out, k_latches>                              latched; ///< the design taken up
        parts::spread_storage<bin_type, Out * (Hop + 1), k_spreads>                      spread;  ///< the partial sums
        parts::fade_storage<bin_type, In * Out, Out * (Hop + 1), k_spreads && k_fades> fade;    ///< a fade's
    };

    /// What a call needs: one frame, one channel at a time, and the transforms' scratch.
    using workspace = parts::frame_workspace<bin_type, Hop + 1, scratch_type, k_scratch>;

    /// A partitioned FIR running `design`.
    explicit constexpr partitioned_fir(const design_type& design) noexcept
    : m_design(design)
    , m_serial(0) {}

    /// The stage of the design `design_type::from_spec(spec, table, scratch)` makes, in the
    /// stage's own type, or the designer's status. Outside the audio path.
    static catenae::expected<partitioned_fir, catenae::status>
    from_spec(const spec_type& spec, catenae::span<bin_type> table,
              catenae::span<scratch_type, design_type::scratch_size> scratch) noexcept {
        return catenae::made<partitioned_fir>(design_type::from_spec(spec, table, scratch));
    }

    /// The design it runs.
    constexpr const design_type& design() const noexcept {
        return m_design;
    }

    /// A new design, the design of the hop whose last frame arrives after it (step), or the one
    /// that hop is faded to (fade). Between calls only. It counts: the serial is how a state tells
    /// that the table it made sums from may hold other values, though its address is the same.
    constexpr void set_design(const design_type& design) noexcept {
        m_design = design;
        ++m_serial; // modulo 2^32
    }

    /// The count of set_design() calls, modulo 2^32.
    constexpr std::uint32_t serial() const noexcept {
        return m_serial;
    }

    /// The values a ring bound for `most_partitions` holds, saturating.
    static constexpr std::size_t backing_size_for(std::size_t most_partitions) noexcept {
        return design_type::template ring_size_for<std::size_t>(most_partitions);
    }

    /// The values one state's ring holds: In channels of the design's `most_partitions` spectra.
    constexpr std::size_t backing_size() const noexcept {
        return backing_size_for(m_design.most_partitions());
    }

    /// Binds the ring, as many spectra a channel as `ring` holds, and brings it and the state
    /// to rest: silence before, nothing gathered, the configuration's design taken up.
    void reset(state& st, catenae::span<backing_value> ring) const noexcept {
        st       = state{};
        st.ring  = ring.data();
        st.bound = catenae::narrow<std::uint32_t>(ring.size() / (In * k_bins));
        catenae::check_audit(st.bound >= 1u, catenae::check::invariant);
        for (backing_value& v : ring) {
            v = backing_value{};
        }
        if constexpr (k_latches) {
            st.latched.made = latch_of_design();
        }
        if constexpr (k_spreads) {
            aim(st, primary(st), st.spread.at);
        }
    }

    /// The frames into the hop; each hop, when its last frame arrives, out whole.
    std::size_t run(state& st, workspace& ws, catenae::span<const value_type> in,
                    catenae::span<value_type> out) const noexcept {
        const std::size_t frames = in.size() / In;
        catenae::check_audit(st.ring != nullptr && st.bound >= 1u, catenae::check::invariant);
        catenae::check_audit(st.count < Hop && st.newest < st.bound, catenae::check::invariant);
        catenae::check_audit(out.size() >= outputs_for(st, frames) * Out, catenae::check::index_out_of_range);
        take_design(st);
        const value_type* from    = in.data();
        value_type* const to      = out.data();
        std::size_t       count   = st.count;
        std::size_t       left    = frames;
        std::size_t       written = 0;
        while (left > 0) {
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
                    advance(st, primary(st), st.spread.at, st.spread.partial.data(), due(st.spread.at, count));
                    if constexpr (k_fades) {
                        if (st.fade.active != 0u) {
                            advance(st, current(), st.fade.at, st.fade.partial.data(), due(st.fade.at, count));
                        }
                    }
                }
            }
        }
        st.count = catenae::narrow<std::uint32_t>(count);
        return written;
    }

    /// Whether the state reads the configuration's design alone: false from a design set until
    /// the hop faded to it is out, while the design before is still read, and its table must
    /// stand. Step, always true: nothing reads a design after another is set.
    bool settled(const state& st) const noexcept {
        bool result = true;
        if constexpr (k_fades) {
            result = same_view(st.latched.made);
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

    /// (P + 1) Hop - 1, P the design's longest path in partitions: the last hop whose sum reads a
    /// segment that holds a sample written. Saturating.
    std::size_t tail_frames() const noexcept {
        const std::size_t hops = saturating_sum<std::size_t>(m_design.longest_partitions(), 1u);
        return saturating_product<std::size_t>(hops, Hop) - 1u;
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
            result = share_due<k_divisor>(share_of<k_divisor>(terms), terms, catenae::narrow<std::uint32_t>(count));
        }
        else {
            static_cast<void>(count);
        }
        return result;
    }

  private:
    /// The configuration's design, as the sums read it.
    source current() const noexcept {
        return source{m_design.data(), m_design.counts().data()};
    }

    /// The design a hop's own sum is of: the configuration's; in a fade, the one the state holds,
    /// which made the last completed hop.
    source primary(const state& st) const noexcept {
        source result = current();
        if constexpr (k_fades) {
            result = source{st.latched.made.table, st.latched.made.counts.data()};
        }
        else {
            static_cast<void>(st);
        }
        return result;
    }

    /// The configuration's design, as a state keeps it.
    latch_type latch_of_design() const noexcept {
        return latch_type{m_design.data(), m_design.counts(), m_serial};
    }

    /// Whether a latch views what the configuration's design views.
    bool same_view(const latch_type& held) const noexcept {
        bool same = held.table == m_design.data();
        for (std::size_t path = 0; path < k_paths; ++path) {
            same = same && held.counts[path] == m_design.counts()[path];
        }
        return same;
    }

    /// Whether a latch is the configuration's design as it was last set: the serial, and the
    /// view unless the stage latches by the serial alone.
    bool same_design(const latch_type& held) const noexcept {
        bool same = held.serial == m_serial;
        if constexpr (k_by_view) {
            same = same && same_view(held);
        }
        return same;
    }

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

    /// One term of a sum into y: written, or added.
    static void term(bin_type* y, const bin_type* h, const bin_type* x, bool first) noexcept {
        if (first) {
            partitioned_fir_first(y, h, x, k_bins);
        }
        else {
            partitioned_fir_add(y, h, x, k_bins);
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
#if !SKETCH2_SHARE_STEPPED
            const share s = share_of<k_divisor>(terms);
            c.whole       = s.whole;
            c.part        = s.part;
#endif
            c.terms = terms;
        }
        c.done    = 0;
        c.at_o    = 0;
        c.at_i    = 0;
        c.at_p    = 0;
        c.at_base = 0;
        c.fresh   = 1;
        c.steps   = share_steps_start<k_divisor>();
    }

    /// Spread: the terms summed by the time `count` frames of the hop are gathered, a function
    /// of the count and the design alone: all of them from `Spread` frames on.
    static std::uint32_t due(parts::cursor& c, std::size_t count) noexcept {
#if SKETCH2_SHARE_STEPPED
        share_step_to<k_divisor>(c.steps, c.terms, catenae::narrow<std::uint32_t>(count));
        return c.steps.due;
#else
        return share_due<k_divisor>(share{c.whole, c.part}, c.terms, catenae::narrow<std::uint32_t>(count));
#endif
    }

    /// The design as the state last took it up, against the configuration's.
    ///
    /// Step and spread: the partial sums are of one design; another empties them, and the terms
    /// already due are made again on the call that sees it. Fade: a design whose view is the
    /// one held is the same table set again, and nothing is faded (where the stage spreads, its
    /// sums are made again if a set_design() was counted: the table may have been written again
    /// in place); any other is faded to at the hop that completes next, and where the stage
    /// spreads, its sums are begun beside the old design's, and begun again if yet another design
    /// is set before that hop is out.
    void take_design(state& st) const noexcept {
        if constexpr (k_fades) {
            if (same_view(st.latched.made)) {
                if constexpr (k_spreads) {
                    if (st.latched.made.serial != m_serial) { // the same table, set again: other values, perhaps
                        aim(st, primary(st), st.spread.at);
                    }
                    st.fade.active = 0;
                }
                st.latched.made.serial = m_serial;
            }
            else {
                if constexpr (k_spreads) {
                    if (st.fade.active == 0u || !same_design(st.fade.to)) {
                        st.fade.active = 1;
                        st.fade.to     = latch_of_design();
                        aim(st, current(), st.fade.at);
                    }
                }
            }
        }
        else {
            if constexpr (k_spreads) {
                if (!same_design(st.latched.made)) {
                    st.latched.made = latch_of_design();
                    aim(st, current(), st.spread.at);
                }
            }
            else {
                static_cast<void>(st);
            }
        }
    }

    /// Spread: sums the coming hop's older terms of `src` into `partial` until `target` of them
    /// are, output after output and an output's inputs ascending, each path from its oldest
    /// partition down to 1: the table's own order of paths, so a path's place is the counts
    /// walked. The coming hop's X[k - p] is the ring's spectrum p - 1 hops behind its newest.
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
    /// spectrum, each output's sum finished and transformed back, out interleaved; in a fade,
    /// the old design's hop written and the new design's faded over it.
    void complete(state& st, workspace& ws, value_type* to) const noexcept {
        constexpr std::size_t half  = Hop / 2;
        constexpr auto        plan  = catenae::fft_plan<S>::template of<2 * Hop>();
        const std::size_t     bound = st.bound;
        const source          was   = primary(st);
        const source          now   = current();
        bool                  fading = false;
        if constexpr (k_fades) {
            fading = !same_view(st.latched.made);
        }
        if constexpr (k_spreads) { // what the earlier calls left: all of it, in one call of a hop
            advance(st, was, st.spread.at, st.spread.partial.data(), st.spread.at.terms);
            if constexpr (k_fades) {
                if (fading) {
                    advance(st, now, st.fade.at, st.fade.partial.data(), st.fade.at.terms);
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
                y = st.spread.partial.data() + o * k_bins;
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
                        z = st.fade.partial.data() + o * k_bins;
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
                    partitioned_fir_fade(to + o, Out, z + half, Hop);
                    base_now += partitions_of(now, o);
                }
            }
        }
        if constexpr (k_fades) {
            if (fading) {
                st.latched.made = latch_of_design(); // the design that made the last completed hop
                if constexpr (k_spreads) {
                    st.fade.active = 0;
                }
            }
        }
        if constexpr (k_spreads) {
            aim(st, primary(st), st.spread.at);
        }
    }

    design_type   m_design;
    std::uint32_t m_serial; ///< the count of set_design() calls, modulo 2^32
};


SKETCH2_END_NAMESPACE


namespace catenae {

    template <typename S, std::size_t In, std::size_t Out, std::size_t Hop, std::size_t Spread,
              sketch2::exchange Exchange, sketch2::latch_by Latch>
    struct is_stage<sketch2::partitioned_fir<S, In, Out, Hop, Spread, Exchange, Latch>> : std::true_type {};

    /// The stage views its design's table; its state views the backing besides.
    template <typename S, std::size_t In, std::size_t Out, std::size_t Hop, std::size_t Spread,
              sketch2::exchange Exchange, sketch2::latch_by Latch>
    struct holds_view<sketch2::partitioned_fir<S, In, Out, Hop, Spread, Exchange, Latch>> : std::true_type {};

    template <typename S, std::size_t In, std::size_t Out, std::size_t Hop>
    struct holds_view<sketch2::partitioned_fir_design<S, In, Out, Hop>> : std::true_type {};

    template <typename T>
    struct holds_view<sketch2::sized_table_view<T>> : std::true_type {};

} // namespace catenae

#endif // CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_SECOND_PARTITIONED_FIR_SKETCH2_H

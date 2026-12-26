// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir): a uniformly partitioned convolution over catenae's
// public surface, written as an author outside the library writes a stage (docs/contracts/outside.md):
// overlap-save, the response cut into partitions of one hop, the partitions'
// spectra a table in storage the caller supplies and the history of input spectra a backing (D67).
// fft_fir is its case of one partition. Nothing in the library builds on it; README.md says what it
// is for and what it found.
//
//   sketch::partitioned_fir_spec<S, In, Out>            each path's taps, a span of any length
//   sketch::partitioned_fir_design<S, In, Out, Hop>     a view of the table, each path's count
//   sketch::partitioned_fir<S, In, Out, Hop, Variant>   the stage; Variant is sketch::variant<...>
//   sketch::sized_table_view<T>                         a view whose length is a run-time number
//
// The arithmetic, per hop k: each input channel i's segment of 2 Hop frames is transformed to
// X_i[k], Hop + 1 bins, and written into a ring over the oldest; each output channel o's frame is
// the sum of H_io[p] X_i[k - p] over the design's partitions, bin by bin, and its inverse
// transform's last Hop samples are the output. The sum's terms are added one partition at a time
// by the compiled kernel (partitioned_fir_kernel.cpp), in an order the variant names:
//
//   sum_order::older_first   every partition p >= 1, over i ascending and within i from P_io - 1
//                            down to 1; then partition 0, over i ascending. The order the spread
//                            placement can keep with Out frames of partial sums.
//   sum_order::by_input      the working design's wording: over i ascending, and within i from
//                            P_io - 1 down to 0. With one input the two are one order.

#ifndef CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_PARTITIONED_FIR_SKETCH_H
#define CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_PARTITIONED_FIR_SKETCH_H

#include "catenae/fft.h"
#include "catenae/stage.h"

// The sketch's names carry the check level's word and the FFT back ends', as an outside library's
// that holds a transform do (docs/contracts/outside.md).
#define SKETCH_BEGIN_NAMESPACE                                                                                         \
    namespace sketch {                                                                                                 \
        inline namespace CATENAE_CHECKS_NAMESPACE {                                                                    \
            inline namespace CATENAE_FFT_NAMESPACE {

#define SKETCH_END_NAMESPACE                                                                                           \
    }                                                                                                                  \
    }                                                                                                                  \
    }

namespace sketch {

    using catenae::operator|;

} // namespace sketch

SKETCH_BEGIN_NAMESPACE


// The compiled kernel (partitioned_fir_kernel.cpp), at contraction off and scalar under GCC: h is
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

/// The same over an input spectrum held as scalars, re then im: x holds 2 `bins` values.
void partitioned_fir_first(catenae::complex<float>* y, const catenae::complex<float>* h, const float* x,
                           std::size_t bins) noexcept;
void partitioned_fir_first(catenae::complex<double>* y, const catenae::complex<double>* h, const double* x,
                           std::size_t bins) noexcept;
void partitioned_fir_add(catenae::complex<float>* y, const catenae::complex<float>* h, const float* x,
                         std::size_t bins) noexcept;
void partitioned_fir_add(catenae::complex<double>* y, const catenae::complex<double>* h, const double* x,
                         std::size_t bins) noexcept;


/// The order a hop's sum is made in (the file's opening comment).
enum class sum_order : std::uint8_t {
    older_first, ///< every partition p >= 1, then partition 0
    by_input,    ///< each input's partitions, oldest to newest, one input after another
};

/// What the backing holds.
enum class ring_form : std::uint8_t {
    bins,    ///< `catenae::complex<storage>`: the forward runs in the ring's slot
    scalars, ///< `storage`, re then im: the forward runs in the workspace and is copied in
};

/// How a hop's sum starts.
enum class first_term : std::uint8_t {
    overwrites, ///< the first term is written, as fft_fir's product is
    from_zero,  ///< the frame is zeroed and every term added
};


/// The sketch's choices, so that each is measured beside the others. `Spread` is where a hop's
/// work falls: 0, all of it on the call that completes the hop, as fft_fir; or a count of frames
/// from 1 to Hop - 1, by whose arrival every partition p >= 1 of the coming hop has been summed, a
/// share after each call that is a function of the frames gathered alone.
template <std::size_t Spread = 0, sum_order Order = sum_order::older_first, ring_form Ring = ring_form::bins,
          first_term First = first_term::overwrites>
struct variant {
    static constexpr std::size_t spread = Spread;
    static constexpr sum_order   order  = Order;
    static constexpr ring_form   ring   = Ring;
    static constexpr first_term  first  = First;
};


/// Whether a float or a double is finite, by its bits: no maths library.
template <typename T>
bool is_finite(T v) noexcept {
    using fields = catenae::ieee_fields<T>;
    typename fields::bits b{};
    std::memcpy(&b, &v, sizeof b);
    return (b & fields::exponent) != fields::exponent;
}


/// Values of `const T` a configuration reads and does not own, their count a number known when
/// it runs: what `catenae::table_view<T, N>` is with N out of its type. It holds the pointer and
/// the count, and is made as a table_view is: from an lvalue array, or explicitly from storage
/// the caller wrote, never from a temporary, which a `span<const T>` would bind. It promises what
/// a plan made by `fft_plan<S>::from_spec` assumes: the storage outlives every copy of the view
/// and is not written while a copy is in use.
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
/// length and empty for a path that is absent; and the most partitions a state is bound for.
/// `partitioned_fir_spec{}` is no path at all, which is silence.
template <typename S, std::size_t In, std::size_t Out>
struct partitioned_fir_spec {
    using value_type = catenae::storage_t<S>;

    std::array<catenae::span<const value_type>, In * Out> responses{};         ///< each path's taps
    std::uint32_t                                         most_partitions = 0; ///< the ring's spectra a channel

    /// A copy with path (i, o)'s taps.
    constexpr partitioned_fir_spec with_response(std::size_t i, std::size_t o,
                                                 catenae::span<const value_type> taps) const noexcept {
        partitioned_fir_spec copy = *this;
        copy.responses[i * Out + o] = taps;
        return copy;
    }

    /// A copy with this `most_partitions`.
    constexpr partitioned_fir_spec with_most_partitions(std::uint32_t value) const noexcept {
        partitioned_fir_spec copy = *this;
        copy.most_partitions      = value;
        return copy;
    }
};


/// The partitions' spectra a partitioned FIR multiplies by, viewed: In x Out x P spectra of
/// Hop + 1 bins, P the longest path's count, path (i, o)'s partition p at
/// `((i * Out + o) * P + p) * (Hop + 1)`; each path's own count, below which alone the stage
/// reads; and the most partitions a state's ring is bound for. Each spectrum is its partition's
/// Hop taps and Hop zeros through the double transform of 2 Hop, over Hop (2/N), as
/// fft_fir_design's is.
template <typename S, std::size_t In, std::size_t Out, std::size_t Hop>
class partitioned_fir_design {
    static_assert(std::is_same<S, float>::value || std::is_same<S, double>::value,
                  "sketch: a partitioned FIR is float or double");
    static_assert(In >= 1 && Out >= 1, "sketch: a partitioned FIR has an input and an output");
    static_assert(Hop % 2 == 0 && catenae::fft_accepts_constant<S>(2 * Hop),
                  "sketch: twice the hop is a length the format's constant FFT plan takes");
    static_assert(catenae::fft_accepts_constant<double>(2 * Hop),
                  "sketch: twice the hop is a length the double FFT's constant plan takes: the designer's");

  public:
    using value_type = catenae::storage_t<S>;           ///< one part of a bin
    using bin_type   = catenae::complex<value_type>;    ///< one bin
    using spec_type  = partitioned_fir_spec<S, In, Out>; ///< what from_spec() takes

    static constexpr std::size_t hop    = Hop;      ///< frames a hop, and taps a partition
    static constexpr std::size_t length = 2 * Hop;  ///< the transform's N
    static constexpr std::size_t bins   = Hop + 1;  ///< N/2 + 1
    static constexpr std::size_t paths  = In * Out; ///< the matrix

    /// The complex doubles of the caller's from_spec() works in: one frame, and the double
    /// transform's scratch where its engine takes some.
    static constexpr std::size_t workspace_size = bins + catenae::fft_scratch_size<double>(length);

    /// The partitions a response of `taps` taps is cut into.
    static constexpr std::size_t partitions_for(std::size_t taps) noexcept {
        return taps / Hop + (taps % Hop != 0 ? 1u : 0u);
    }

    /// The bins a table holds when its longest path has `partitions` partitions.
    static constexpr std::size_t table_size(std::size_t partitions) noexcept {
        return paths * partitions * bins;
    }

    /// The bins a table holds when its longest response has `taps` taps: what from_spec()'s
    /// storage is sized by.
    static constexpr std::size_t table_size_for(std::size_t taps) noexcept {
        return table_size(partitions_for(taps));
    }

    /// The spectra a channel's ring holds for `most_partitions`: at least the newest.
    static constexpr std::size_t ring_partitions_for(std::size_t most_partitions) noexcept {
        return most_partitions == 0 ? 1u : most_partitions;
    }

    /// The design of `spec`, its table written into `table`, which the design views, through
    /// `workspace`. Outside the audio path. It refuses, writing nothing: a tap that is not
    /// finite (`invalid_argument`); `most_partitions` below the longest path's partitions, and
    /// a `table` shorter than `table_size(longest)` (`out_of_range`). A bin that does not fit S
    /// is `out_of_range` too, the table then written in part. The partitions past a shorter
    /// path's count are left as `table` held them: nothing reads them.
    static catenae::expected<partitioned_fir_design, catenae::status>
    from_spec(const spec_type& spec, catenae::span<bin_type> table,
              catenae::span<catenae::complex<double>, workspace_size> workspace) noexcept {
        using traits = catenae::sample_traits<value_type>;
        std::array<std::uint32_t, paths> counts{};
        std::size_t                      longest = 0;
        for (std::size_t path = 0; path < paths; ++path) {
            const catenae::span<const value_type> taps = spec.responses[path];
            for (const value_type v : taps) {
                if (!is_finite(v)) {
                    return catenae::unexpected(catenae::status::invalid_argument);
                }
            }
            const std::size_t count = partitions_for(taps.size());
            if (count > std::numeric_limits<std::uint32_t>::max()) {
                return catenae::unexpected(catenae::status::out_of_range);
            }
            counts[path] = static_cast<std::uint32_t>(count);
            longest      = std::max(longest, count);
        }
        if (spec.most_partitions < longest || table.size() < table_size(longest)) {
            return catenae::unexpected(catenae::status::out_of_range);
        }
        constexpr auto plan  = catenae::fft_plan<double>::of<length>();
        const double   scale = static_cast<double>(Hop); // 2/N as a division: exact at a power of two
        bool           fits  = true;
        for (std::size_t path = 0; path < paths; ++path) {
            const catenae::span<const value_type> taps = spec.responses[path];
            for (std::size_t p = 0; p < counts[path]; ++p) {
                for (catenae::complex<double>& v : workspace) {
                    v = catenae::complex<double>{0.0, 0.0};
                }
                const value_type* const h = taps.data() + p * Hop;
                const std::size_t       n = std::min(Hop, taps.size() - p * Hop);
                for (std::size_t k = 0; k < n; ++k) { // the forward reads {x[2n], x[2n + 1]}
                    if (k % 2 == 0) {
                        workspace[k / 2].re = static_cast<double>(h[k]);
                    }
                    else {
                        workspace[k / 2].im = static_cast<double>(h[k]);
                    }
                }
                if constexpr (workspace_size > bins) {
                    plan.forward(workspace.template first<bins>(), workspace.template subspan<bins>());
                }
                else {
                    plan.forward(workspace);
                }
                bin_type* const to = table.data() + (path * longest + p) * bins;
                for (std::size_t k = 0; k < bins; ++k) {
                    const value_type re = traits::make_coeff(workspace[k].re / scale);
                    const value_type im = traits::make_coeff(workspace[k].im / scale);
                    fits                = fits && is_finite(re) && is_finite(im);
                    to[k]               = bin_type{re, im};
                }
            }
        }
        if (!fits) {
            return catenae::unexpected(catenae::status::out_of_range);
        }
        return partitioned_fir_design(table.data(), counts, spec.most_partitions);
    }

    /// A design from a table made elsewhere, its counts and its `most_partitions`, checked: the
    /// table's length what the counts ask, every part read finite, every partition's DC and
    /// Nyquist bins real, and `most_partitions` at least the longest path. A table that fails
    /// does not initialise a constant; at run time it reaches the handler.
    static constexpr partitioned_fir_design from_table(sized_table_view<bin_type>              table,
                                                       const std::array<std::uint32_t, paths>& counts,
                                                       std::uint32_t most_partitions) noexcept {
        const partitioned_fir_design made(table.data(), counts, most_partitions);
        const std::size_t            longest = made.longest_partitions();
        bool                         ok      = table.size() == table_size(longest) && most_partitions >= longest;
        for (std::size_t path = 0; ok && path < paths; ++path) {
            for (std::size_t p = 0; p < counts[path]; ++p) {
                const bin_type* const h = table.data() + (path * longest + p) * bins;
                for (std::size_t k = 0; k < bins; ++k) {
                    ok = ok && h[k].re - h[k].re == value_type{} && h[k].im - h[k].im == value_type{};
                }
                ok = ok && h[0].im == value_type{} && h[bins - 1].im == value_type{};
            }
        }
        catenae::check_always(ok, catenae::check::table_rejected);
        return made;
    }

    /// Path (i, o)'s count of partitions: 0 for a path that is absent.
    constexpr std::uint32_t partitions(std::size_t i, std::size_t o) const noexcept {
        return m_counts[i * Out + o];
    }

    /// Every path's count, path (i, o) at `i * Out + o`.
    constexpr const std::array<std::uint32_t, paths>& counts() const noexcept {
        return m_counts;
    }

    /// The longest path's count: the table's partitions a path.
    constexpr std::uint32_t longest_partitions() const noexcept {
        std::uint32_t longest = 0;
        for (const std::uint32_t count : m_counts) {
            longest = count > longest ? count : longest;
        }
        return longest;
    }

    /// The most partitions a state is bound for.
    constexpr std::uint32_t most_partitions() const noexcept {
        return m_most;
    }

    /// The sum of every path's count: the products of Hop + 1 bins a hop takes.
    constexpr std::size_t terms() const noexcept {
        std::size_t sum = 0;
        for (const std::uint32_t count : m_counts) {
            sum += count;
        }
        return sum;
    }

    /// The table's first bin.
    constexpr const bin_type* data() const noexcept {
        return m_table;
    }

    /// The table, `table_size(longest_partitions())` bins.
    constexpr catenae::span<const bin_type> table() const noexcept {
        return catenae::span<const bin_type>(m_table, table_size(longest_partitions()));
    }

    /// Whether `other` is this design: the same table and the same counts.
    constexpr bool same_as(const partitioned_fir_design& other) const noexcept {
        bool same = m_table == other.m_table && m_most == other.m_most;
        for (std::size_t path = 0; path < paths; ++path) {
            same = same && m_counts[path] == other.m_counts[path];
        }
        return same;
    }

  private:
    constexpr partitioned_fir_design(const bin_type* table, const std::array<std::uint32_t, paths>& counts,
                                     std::uint32_t most) noexcept
    : m_table(table)
    , m_counts(counts)
    , m_most(most) {}

    const bin_type*                  m_table;  ///< the caller's table
    std::array<std::uint32_t, paths> m_counts; ///< each path's partitions
    std::uint32_t                    m_most;   ///< the ring's spectra a channel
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

    /// What the spread placement keeps in the state: the partial sums, how far they have come,
    /// and the design they were made with.
    template <typename C, std::size_t Paths, std::size_t Frames, bool Spread>
    struct spread_storage {
        std::array<C, Frames>            partial; ///< each output's sum so far, Hop + 1 bins each
        std::array<std::uint32_t, Paths> counts;  ///< the counts of the design the sums are made with
        const C*                         table;   ///< its table; null before the first call
        std::uint32_t                    done;    ///< the terms of the coming hop summed so far
        std::uint32_t                    at_o;    ///< the output the next term is of
        std::uint32_t                    at_i;    ///< its input
        std::uint32_t                    at_p;    ///< its partition, or 0 before its path is opened
        std::uint32_t                    fresh;   ///< 1 while output `at_o`'s sum has no term
    };

    template <typename C, std::size_t Paths, std::size_t Frames>
    struct spread_storage<C, Paths, Frames, false> {};

} // namespace parts


/// An FIR from each of `In` channels to each of `Out`, each path's response of any length, by
/// uniformly partitioned overlap-save in hops of `Hop` frames.
template <typename S, std::size_t In, std::size_t Out, std::size_t Hop, typename Variant = variant<>>
class partitioned_fir {
  public:
    using input_port  = catenae::port<S, In>;                    ///< what it reads
    using output_port = catenae::port<S, Out>;                   ///< what it writes
    using design_type = partitioned_fir_design<S, In, Out, Hop>; ///< what it runs
    using spec_type   = typename design_type::spec_type;         ///< what its designer takes
    using value_type  = catenae::storage_t<S>;                   ///< a sample
    using bin_type    = catenae::complex<value_type>;            ///< a bin

  private:
    static constexpr std::size_t k_bins       = Hop + 1;
    static constexpr std::size_t k_spread     = Variant::spread;
    static constexpr bool        k_spreads    = k_spread != 0;
    static constexpr bool        k_scalars    = Variant::ring == ring_form::scalars;
    static constexpr bool        k_overwrites = Variant::first == first_term::overwrites;
    static constexpr bool        k_by_input   = Variant::order == sum_order::by_input;
    static constexpr std::size_t k_scratch    = catenae::fft_scratch_size<S>(2 * Hop);
    using scratch_type                        = typename catenae::fft_plan<S>::scratch_type;

    static_assert(k_spread < Hop, "sketch: the frames a hop's older partitions are spread over are below the hop");
    static_assert(!k_spreads || !k_by_input || In == 1,
                  "sketch: spread, an input's older partitions are summed before the inputs ahead of it give "
                  "their newest: with more than one input that is sum_order::older_first");
    static_assert(sizeof(design_type) <= catenae::max_configuration_bytes,
                  "sketch: the design is a configuration, at most 512 bytes");

  public:
    /// One value of the backing: a bin, or one part of one.
    using backing_value = std::conditional_t<k_scalars, value_type, bin_type>;

    static constexpr catenae::ratio rate_ratio{1, 1};                                      ///< 1:1
    static constexpr std::size_t    input_group = Hop;                                     ///< a hop
    static constexpr catenae::ratio max_shortfall{static_cast<std::uint32_t>(Hop - 1), 1}; ///< waiting
    static constexpr catenae::ratio max_lead{0, 1};                                        ///< never ahead
    static constexpr std::size_t    output_quantum    = Hop;                               ///< a hop whole
    static constexpr bool           is_in_place       = false;                             ///< it bursts
    static constexpr bool           has_exact_latency = false; ///< a response's delay is its content

    static constexpr std::size_t inputs  = In;      ///< the input's channels
    static constexpr std::size_t outputs = Out;     ///< the output's channels
    static constexpr std::size_t hop     = Hop;     ///< frames a hop
    static constexpr std::size_t bins    = Hop + 1; ///< bins a spectrum

    /// What one instance remembers: the view of its backing, and the segment.
    struct state {
        backing_value*                                                           ring;     ///< In x bound spectra
        std::uint32_t                                                            bound;    ///< the spectra a channel
        std::uint32_t                                                            newest;   ///< the newest spectrum's slot
        std::uint32_t                                                            count;    ///< the frames in `held`
        std::array<value_type, In * Hop>                                         held;     ///< this hop so far, interleaved
        std::array<value_type, In * Hop>                                         previous; ///< the hop before, by channel
        parts::spread_storage<bin_type, In * Out, Out * (Hop + 1), k_spreads> spread;   ///< the partial sums, if spread
    };

    /// What a call needs: one frame, one channel at a time, and the transforms' scratch.
    using workspace = parts::frame_workspace<bin_type, Hop + 1, scratch_type, k_scratch>;

    /// A partitioned FIR running `design`.
    explicit constexpr partitioned_fir(const design_type& design) noexcept
    : m_design(design) {}

    /// The stage of the design `design_type::from_spec(spec, table, workspace)` makes, or the
    /// designer's status. Outside the audio path.
    static catenae::expected<partitioned_fir, catenae::status>
    from_spec(const spec_type& spec, catenae::span<bin_type> table,
              catenae::span<catenae::complex<double>, design_type::workspace_size> workspace) noexcept {
        return catenae::made<partitioned_fir>(design_type::from_spec(spec, table, workspace));
    }

    /// The design it runs.
    constexpr const design_type& design() const noexcept {
        return m_design;
    }

    /// A new design, applied from the next hop to the history as it stands. Between calls only.
    constexpr void set_design(const design_type& design) noexcept {
        m_design = design;
    }

    /// The values a ring bound for `most_partitions` holds.
    static constexpr std::size_t backing_size_for(std::size_t most_partitions) noexcept {
        return In * design_type::ring_partitions_for(most_partitions) * k_slot;
    }

    /// The values one state's ring holds: In channels of the design's `most_partitions` spectra.
    constexpr std::size_t backing_size() const noexcept {
        return backing_size_for(m_design.most_partitions());
    }

    /// Binds the ring, as many spectra a channel as `ring` holds, and brings it and the state
    /// to rest: silence before, nothing gathered.
    void reset(state& st, catenae::span<backing_value> ring) const noexcept {
        std::memset(&st, 0, sizeof(state));
        st.ring  = ring.data();
        st.bound = catenae::narrow<std::uint32_t>(ring.size() / (In * k_slot));
        for (backing_value& v : ring) {
            v = backing_value{};
        }
    }

    /// The frames into the hop; each hop, when its last frame arrives, out whole.
    std::size_t run(state& st, workspace& ws, catenae::span<const value_type> in,
                    catenae::span<value_type> out) const noexcept {
        const std::size_t frames = in.size() / In;
        if constexpr (k_spreads) {
            relatch(st);
        }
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
                    advance(st, due(st, count));
                }
            }
        }
        st.count = catenae::narrow<std::uint32_t>(count);
        return written;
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
    /// segment that holds a sample written.
    std::size_t tail_frames() const noexcept {
        return (static_cast<std::size_t>(m_design.longest_partitions()) + 1) * Hop - 1;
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
    std::size_t older_terms() const noexcept {
        std::size_t terms = 0;
        for (const std::uint32_t n : m_design.counts()) {
            terms += n >= 2 ? n - 1u : 0u;
        }
        return terms;
    }

    /// Spread, for a state bound for the design: the older terms summed by the time `count`
    /// frames of a hop are gathered, `count` below Hop. Not spread, 0: they wait for the hop.
    std::size_t terms_due(std::size_t count) const noexcept {
        if constexpr (k_spreads) {
            const std::uint64_t terms = older_terms();
            return count >= k_spread ? static_cast<std::size_t>(terms)
                                     : static_cast<std::size_t>((terms * count + k_spread - 1) / k_spread);
        }
        else {
            static_cast<void>(count);
            return 0;
        }
    }

  private:
    /// The backing's values a spectrum takes.
    static constexpr std::size_t k_slot = k_scalars ? 2 * k_bins : k_bins;

    /// Path (i, o)'s partitions, held to the spectra the state's ring holds.
    std::uint32_t held_partitions(const state& st, std::size_t i, std::size_t o) const noexcept {
        const std::uint32_t n = m_design.partitions(i, o);
        return n < st.bound ? n : st.bound;
    }

    /// Input i's spectrum `age` hops behind the newest in the ring: age below the bound.
    static const backing_value* spectrum(const state& st, std::size_t i, std::size_t age) noexcept {
        const std::size_t newest = st.newest;
        const std::size_t slot   = newest >= age ? newest - age : newest + st.bound - age;
        return st.ring + (i * st.bound + slot) * k_slot;
    }

    /// One term of a sum into y: written, or added.
    static void term(bin_type* y, const bin_type* h, const backing_value* x, bool first) noexcept {
        if (first) {
            if constexpr (k_overwrites) {
                partitioned_fir_first(y, h, x, k_bins);
                return;
            }
            else {
                for (std::size_t b = 0; b < k_bins; ++b) {
                    y[b] = bin_type{};
                }
            }
        }
        partitioned_fir_add(y, h, x, k_bins);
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
        if constexpr (k_scratch > 0) {
            return plan.inverse(catenae::span<bin_type, k_bins>(frame, k_bins),
                                catenae::span<scratch_type, k_scratch>(ws.scratch));
        }
        else {
            static_cast<void>(ws);
            return plan.inverse(catenae::span<bin_type, k_bins>(frame, k_bins));
        }
    }

    /// Spread: the terms of every path's partitions p >= 1, held to the ring.
    std::uint32_t older_terms(const state& st) const noexcept {
        std::uint32_t terms = 0;
        for (std::size_t o = 0; o < Out; ++o) {
            terms += older_terms_of(st, o);
        }
        return terms;
    }

    /// The terms of output o's partitions p >= 1.
    std::uint32_t older_terms_of(const state& st, std::size_t o) const noexcept {
        std::uint32_t terms = 0;
        for (std::size_t i = 0; i < In; ++i) {
            const std::uint32_t n = held_partitions(st, i, o);
            terms += n >= 2 ? n - 1u : 0u;
        }
        return terms;
    }

    /// Spread: the terms summed by the time `count` frames of the hop are gathered, a function
    /// of the count and the design alone: all of them from `Spread` frames on.
    std::uint32_t due(const state& st, std::size_t count) const noexcept {
        const std::uint64_t terms = older_terms(st);
        if (count >= k_spread) {
            return static_cast<std::uint32_t>(terms);
        }
        return static_cast<std::uint32_t>((terms * count + k_spread - 1) / k_spread);
    }

    /// Spread: the partial sums are of one design. A design set since they were begun empties
    /// them, and the terms already due are made again on the call that sees it.
    void relatch(state& st) const noexcept {
        if constexpr (k_spreads) {
            bool same = st.spread.table == m_design.data();
            for (std::size_t path = 0; path < In * Out; ++path) {
                same = same && st.spread.counts[path] == m_design.counts()[path];
            }
            if (!same) {
                st.spread.table  = m_design.data();
                st.spread.counts = m_design.counts();
                restart(st);
            }
        }
        else {
            static_cast<void>(st);
        }
    }

    /// Spread: no term of the coming hop summed.
    static void restart(state& st) noexcept {
        if constexpr (k_spreads) {
            st.spread.done  = 0;
            st.spread.at_o  = 0;
            st.spread.at_i  = 0;
            st.spread.at_p  = 0;
            st.spread.fresh = 1;
        }
        else {
            static_cast<void>(st);
        }
    }

    /// Spread: sums the coming hop's older terms until `target` of them are, in the order of
    /// sum_order::older_first, output after output. The coming hop's X[k - p] is the ring's
    /// spectrum p - 1 hops behind its newest.
    void advance(state& st, std::uint32_t target) const noexcept {
        if constexpr (k_spreads) {
            auto&             sp      = st.spread;
            const std::size_t longest = m_design.longest_partitions();
            while (sp.done < target) {
                while (sp.at_p == 0) { // the next path with partitions past its first: there is one
                    const std::uint32_t n = held_partitions(st, sp.at_i, sp.at_o);
                    if (n >= 2) {
                        sp.at_p = n - 1;
                    }
                    else {
                        next_path(st);
                    }
                }
                const bin_type* const h =
                    m_design.data() + ((sp.at_i * Out + sp.at_o) * longest + sp.at_p) * k_bins;
                term(sp.partial.data() + sp.at_o * k_bins, h, spectrum(st, sp.at_i, sp.at_p - 1), sp.fresh != 0);
                sp.fresh = 0;
                --sp.at_p;
                ++sp.done;
                if (sp.at_p == 0) {
                    next_path(st);
                }
            }
        }
        else {
            static_cast<void>(st);
            static_cast<void>(target);
        }
    }

    /// Spread: the cursor to the next path, an output's inputs and then the next output.
    static void next_path(state& st) noexcept {
        if constexpr (k_spreads) {
            auto& sp = st.spread;
            ++sp.at_i;
            if (sp.at_i == In) {
                sp.at_i = 0;
                ++sp.at_o;
                sp.fresh = 1;
            }
        }
        else {
            static_cast<void>(st);
        }
    }

    /// The hop just completed: each input's segment transformed into the ring over its oldest
    /// spectrum, each output's sum finished and transformed back, out interleaved.
    void complete(state& st, workspace& ws, value_type* to) const noexcept {
        constexpr std::size_t half    = Hop / 2;
        constexpr auto        plan    = catenae::fft_plan<S>::template of<2 * Hop>();
        const std::size_t     bound   = st.bound;
        const std::size_t     longest = m_design.longest_partitions();
        if constexpr (k_spreads) {
            advance(st, older_terms(st)); // what the earlier calls left: all of it, in one call of a hop
        }
        const std::size_t slot = st.newest + 1u == bound ? 0u : st.newest + 1u;
        for (std::size_t i = 0; i < In; ++i) {
            backing_value* const    into = st.ring + (i * bound + slot) * k_slot;
            value_type* const       before = st.previous.data() + i * Hop;
            const value_type* const now    = st.held.data() + i; // every In-th
            bin_type*               f      = ws.frame.data();
            if constexpr (!k_scalars) {
                f = into; // the segment gathered and transformed where it is kept
            }
            for (std::size_t n = 0; n < half; ++n) { // {x[2n], x[2n + 1]}, the segment
                f[n]        = bin_type{before[2 * n], before[2 * n + 1]};
                f[half + n] = bin_type{now[2 * n * In], now[(2 * n + 1) * In]};
            }
            for (std::size_t j = 0; j < Hop; ++j) {
                before[j] = now[j * In];
            }
            forward(plan, f, ws);
            if constexpr (k_scalars) {
                for (std::size_t b = 0; b < k_bins; ++b) { // the copy a backing of scalars costs
                    into[2 * b]     = f[b].re;
                    into[2 * b + 1] = f[b].im;
                }
            }
        }
        st.newest = static_cast<std::uint32_t>(slot);
        for (std::size_t o = 0; o < Out; ++o) {
            bin_type* y     = ws.frame.data();
            bool      fresh = true;
            if constexpr (k_spreads) {
                y     = st.spread.partial.data() + o * k_bins;
                fresh = older_terms_of(st, o) == 0;
            }
            else if constexpr (k_by_input) {
                for (std::size_t i = 0; i < In; ++i) {
                    const bin_type* const h = m_design.data() + (i * Out + o) * longest * k_bins;
                    for (std::size_t p = held_partitions(st, i, o); p-- > 0;) {
                        term(y, h + p * k_bins, spectrum(st, i, p), fresh);
                        fresh = false;
                    }
                }
            }
            else {
                for (std::size_t i = 0; i < In; ++i) {
                    const bin_type* const h = m_design.data() + (i * Out + o) * longest * k_bins;
                    for (std::size_t p = held_partitions(st, i, o); p-- > 1;) {
                        term(y, h + p * k_bins, spectrum(st, i, p), fresh);
                        fresh = false;
                    }
                }
            }
            if constexpr (k_spreads || !k_by_input) {
                for (std::size_t i = 0; i < In; ++i) { // partition 0: the spectra just made
                    if (held_partitions(st, i, o) >= 1) {
                        term(y, m_design.data() + (i * Out + o) * longest * k_bins, spectrum(st, i, 0), fresh);
                        fresh = false;
                    }
                }
            }
            if (fresh) { // no path to this output
                for (std::size_t n = 0; n < Hop; ++n) {
                    to[n * Out + o] = value_type{};
                }
                continue;
            }
            const int e = inverse(plan, y, ws); // 2/N, so 2^-e, is in the table
            catenae::check_audit(e == 1, catenae::check::invariant);
            for (std::size_t n = 0; n < half; ++n) { // the segment's last Hop samples
                to[2 * n * Out + o]       = y[half + n].re;
                to[(2 * n + 1) * Out + o] = y[half + n].im;
            }
        }
        if constexpr (k_spreads) {
            restart(st);
        }
    }

    design_type m_design;
};


SKETCH_END_NAMESPACE


namespace catenae {

    template <typename S, std::size_t In, std::size_t Out, std::size_t Hop, typename Variant>
    struct is_stage<sketch::partitioned_fir<S, In, Out, Hop, Variant>> : std::true_type {};

    /// The stage views its design's table; its state views the backing besides.
    template <typename S, std::size_t In, std::size_t Out, std::size_t Hop, typename Variant>
    struct holds_view<sketch::partitioned_fir<S, In, Out, Hop, Variant>> : std::true_type {};

    template <typename S, std::size_t In, std::size_t Out, std::size_t Hop>
    struct holds_view<sketch::partitioned_fir_design<S, In, Out, Hop>> : std::true_type {};

    template <typename T>
    struct holds_view<sketch::sized_table_view<T>> : std::true_type {};

} // namespace catenae

#endif // CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_PARTITIONED_FIR_SKETCH_H

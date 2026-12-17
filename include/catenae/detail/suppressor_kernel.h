/// @file suppressor_kernel.h
/// @brief The residual suppressor's arithmetic between its transforms: its analysis frames, its
/// estimators and gains, its gain filter's taps, its gains' application with the comfort fill, and
/// its receive guard, compiled in the core (src/residual_suppressor.cpp) at contraction off, in
/// float and in double.
//
// Copyright 2026 Timothy Place
//
// In the compiled core and not the header, so that no caller's flags can fuse a multiply-add: with
// the transforms, which are compiled too, a suppressor's output bits are then a function of its
// input and its design alone, on every target whose arithmetic rounds correctly
// (residual_suppressor.h's card). Each function is MuTap's expression as `postfilter.h` writes it in
// its branching form, the one x86-64 builds, at c6ce7a7 (NOTICE.md), associated as it is. A spectrum
// is n/2 + 1 bins held as MuTap's transform gives them, the conjugate of catenae's: bin 0 is DC and
// bin n/2 Nyquist, each with an imaginary part of 0, and every loop across bins runs from bin 0 to
// bin n/2, as MuTap's does.

#ifndef CATENAE_DETAIL_SUPPRESSOR_KERNEL_H
#define CATENAE_DETAIL_SUPPRESSOR_KERNEL_H

#include <cstddef>
#include <cstdint>

#include "catenae/namespace.h"
#include "catenae/residual_suppressor_design.h"
#include "catenae/sample_format.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// One microphone's smoothed spectra and gains, each `bins` long.
    template <typename T>
    struct suppressor_spectra {
        complex<T>*    cross;       ///< D conj(Yhat), smoothed
        T*             mic;         ///< |D|^2, smoothed
        T*             echo;        ///< |Yhat|^2, smoothed
        T*             residual;    ///< |E|^2, smoothed
        T*             leakage;     ///< each bin's leakage, lambda
        T*             gain;        ///< each bin's smoothed gain
        std::uint32_t* certified;   ///< a low bin's consecutive certified hops
        T*             floor_power; ///< |E|^2 smoothed for the noise floor
        T*             minimum;     ///< its minimum over this window
        T*             previous;    ///< over the window before
    };

    /// One microphone's analysis frames: its residual's segment as it is, the microphone's
    /// (residual plus estimate) and the estimate's under the periodic window whose n/2 + 1 values
    /// w[0] to w[n/2] `window` holds, each n values held in a frame of n/2 + 1 bins, the last zeroed.
    template <typename T>
    void suppressor_frames(const T* window, const T* residual, const T* estimate, complex<T>* plain, complex<T>* mic,
                           complex<T>* echo, std::size_t n) noexcept;

    /// The first pass, each bin: the smoothed spectra, the coherence of the microphone with the
    /// estimate, the leakage learned where it certifies the bin, the Wiener gain on the residual
    /// with its floor, the low band's cap and certification, and the gain's attack, release and
    /// snap. @return the explained ratio, the estimate's power summed over the microphone's.
    template <typename T>
    T suppressor_estimate(const complex<T>* mic, const complex<T>* echo, const suppressor_spectra<T>& s,
                          std::size_t bins, const residual_suppressor_numbers<T>& n) noexcept;

    /// The gains as a spectrum, each bin's gain real.
    template <typename T>
    void suppressor_gain_frame(const T* gain, complex<T>* frame, std::size_t bins) noexcept;

    /// The gain filter's taps: of the n values of the gains' impulse response, the 2 hop centred
    /// on its zero, its first at tap 0, and the rest of the frame's n values 0, the last bin zeroed.
    template <typename T>
    void suppressor_taps(const complex<T>* impulse, complex<T>* taps, std::size_t n, std::size_t hop) noexcept;

    /// The third pass, each bin: the residual's spectrum times the filtered gains, the noise floor
    /// by two windows' minimum statistics, and the comfort fill to it, two draws a bin.
    template <typename T>
    void suppressor_apply(complex<T>* residual, const complex<T>* gains, const suppressor_spectra<T>& s,
                          std::uint32_t& noise, std::size_t bins, const residual_suppressor_numbers<T>& n) noexcept;

    /// The minimum statistics' windows rotated: this window's minima the previous, this one's
    /// restarted.
    template <typename T>
    void suppressor_rotate(T* minimum, T* previous, std::size_t bins) noexcept;

    /// The references' hop power: each reference's `frames` values `stride` apart squared and
    /// summed in order, the references' sums added in order.
    template <typename T>
    T suppressor_power(const T* x, std::size_t frames, std::size_t stride, std::size_t refs) noexcept;

    /// MuTap's receive tracker: the floor falls fast and rises slowly toward the hop's power.
    /// @return whether the hop is receive-active, its power past the ratio times the floor.
    template <typename T>
    bool suppressor_receive(T& floor, T power, T ratio) noexcept;

    /// The guard's gain a hop on, halfway to its target.
    template <typename T>
    T suppressor_guard_step(T guard, T target) noexcept;

// The two formats compiled in src/residual_suppressor.cpp, declared so that no image instantiates
// one of its own; nothing else is compiled.
/// Each function above in T, declared (undefined after use).
#define CATENAE_SUPPRESSOR_EXTERN(T)                                                                                   \
    extern template void suppressor_frames<T>(const T*, const T*, const T*, complex<T>*, complex<T>*, complex<T>*,     \
                                              std::size_t) noexcept;                                                   \
    extern template T    suppressor_estimate<T>(const complex<T>*, const complex<T>*, const suppressor_spectra<T>&,    \
                                                std::size_t, const residual_suppressor_numbers<T>&) noexcept;          \
    extern template void suppressor_gain_frame<T>(const T*, complex<T>*, std::size_t) noexcept;                        \
    extern template void suppressor_taps<T>(const complex<T>*, complex<T>*, std::size_t, std::size_t) noexcept;        \
    extern template void suppressor_apply<T>(complex<T>*, const complex<T>*, const suppressor_spectra<T>&,             \
                                             std::uint32_t&, std::size_t,                                              \
                                             const residual_suppressor_numbers<T>&) noexcept;                          \
    extern template void suppressor_rotate<T>(T*, T*, std::size_t) noexcept;                                           \
    extern template T    suppressor_power<T>(const T*, std::size_t, std::size_t, std::size_t) noexcept;                \
    extern template bool suppressor_receive<T>(T&, T, T) noexcept;                                                     \
    extern template T    suppressor_guard_step<T>(T, T) noexcept;

    CATENAE_SUPPRESSOR_EXTERN(float)
    CATENAE_SUPPRESSOR_EXTERN(double)

#undef CATENAE_SUPPRESSOR_EXTERN

} // namespace detail


CATENAE_END_NAMESPACE

#endif // CATENAE_DETAIL_SUPPRESSOR_KERNEL_H

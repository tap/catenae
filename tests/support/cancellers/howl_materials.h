/// @file howl_materials.h
/// @brief The howl guard's loop materials: a held note, a chord and speech, each at unit RMS, and
/// their names.
//
// Copyright 2026 Timothy Place
//
// Carried from MuTap's tests/support/howl_materials.h at c6ce7a7 (NOTICE.md), as much of it as the
// guard's loop rows play: `voiced`, a held 300 Hz note (`voiced_near_end` at 160 frames); `music`,
// an A major chord (`music_near_end`); and `speech` (`ar_near_end`), each closed_loop.h's, so that a
// material here is MuTap's of the same name and seed. MuTap's nine others are its detector's
// false-trip battery's, which the library's own detector brings.

#ifndef CATENAE_TESTS_SUPPORT_CANCELLERS_HOWL_MATERIALS_H
#define CATENAE_TESTS_SUPPORT_CANCELLERS_HOWL_MATERIALS_H

#include <cstddef>
#include <vector>

#include "cancellers/closed_loop.h"

namespace catenae_test {

    namespace cancellers {

        /// What a singer sings.
        enum class howl_material {
            voiced, ///< a held note at 300 Hz
            music,  ///< a low chord of A major
            speech, ///< white noise through the speech-like envelope
        };


        /// Its name, as MuTap's rows print it.
        inline const char* howl_material_name(howl_material m) {
            switch (m) {
            case howl_material::voiced:
                return "voiced";
            case howl_material::music:
                return "music";
            case howl_material::speech:
                return "speech";
            }
            return "?";
        }


        /// n frames of material m at `seed`.
        inline std::vector<double> howl_material_signal(howl_material m, std::size_t n, unsigned seed) {
            switch (m) {
            case howl_material::voiced:
                return voiced_near_end<double>(n, seed, 160);
            case howl_material::music:
                return music_near_end<double>(n, seed);
            case howl_material::speech:
                return ar_near_end<double>(n, seed);
            }
            return std::vector<double>(n, 0.0);
        }

    } // namespace cancellers

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_CANCELLERS_HOWL_MATERIALS_H

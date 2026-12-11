/// @file catenae.h
/// @brief Everything: every public header of the library in one include.
///
/// One include in place of a list, for a program that uses the library: every header of
/// `include/catenae/`, this one apart, and none of `catenae/detail/`, which is the library's own.
/// `scripts/check_umbrella.py` fails the build when one is missing or one is named that is not
/// there. It costs about a third of a second a translation unit over `chain.h` alone (GCC 13,
/// `-fsyntax-only`: 0.57 s against 0.25 s); a table is in the image only where a stage that reads
/// it is used.
///
/// | Contract |                                                                                             |
/// |----------|---------------------------------------------------------------------------------------------|
/// | For      | a program that uses the library: one include in place of a list                             |
/// | Brings   | every header of `include/catenae/` but this one, kept whole by `scripts/check_umbrella.py`  |
/// | Costs    | about a third of a second a translation unit over `chain.h` alone (GCC 13, `-fsyntax-only`) |
/// | Not      | `catenae/detail/`, which is the library's own                                               |
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_CATENAE_H
#define CATENAE_CATENAE_H

#include "catenae/agc.h"
#include "catenae/agc_design.h"
#include "catenae/analyzer_traits.h"
#include "catenae/async.h"
#include "catenae/async_bank.h"
#include "catenae/async_servo.h"
#include "catenae/autocorrelation.h"
#include "catenae/biquad.h"
#include "catenae/biquad_design.h"
#include "catenae/bridge.h"
#include "catenae/bridge_chain.h"
#include "catenae/bridge_tables.h"
#include "catenae/chain.h"
#include "catenae/check.h"
#include "catenae/compiler.h"
#include "catenae/compressor.h"
#include "catenae/convert.h"
#include "catenae/cross_correlation.h"
#include "catenae/delay.h"
#include "catenae/detect.h"
#include "catenae/dither.h"
#include "catenae/dynamics_design.h"
#include "catenae/emit.h"
#include "catenae/expander.h"
#include "catenae/expected.h"
#include "catenae/fed_by.h"
#include "catenae/feeding.h"
#include "catenae/fft.h"
#include "catenae/fft_fir.h"
#include "catenae/fft_fir_design.h"
#include "catenae/fir.h"
#include "catenae/fir_design.h"
#include "catenae/fwd.h"
#include "catenae/gain.h"
#include "catenae/generator_traits.h"
#include "catenae/guard_band.h"
#include "catenae/handoff.h"
#include "catenae/iir_cascade.h"
#include "catenae/iir_halfband.h"
#include "catenae/iir_phase.h"
#include "catenae/iir_tables.h"
#include "catenae/iir_thirdband.h"
#include "catenae/impulse_train.h"
#include "catenae/interleave.h"
#include "catenae/junction_traits.h"
#include "catenae/limiter.h"
#include "catenae/loudness_design.h"
#include "catenae/loudness_meter.h"
#include "catenae/made.h"
#include "catenae/mailbox.h"
#include "catenae/map.h"
#include "catenae/mix.h"
#include "catenae/named.h"
#include "catenae/namespace.h"
#include "catenae/narrow.h"
#include "catenae/noise.h"
#include "catenae/nyquist_tables.h"
#include "catenae/octaves_to_frequency.h"
#include "catenae/offset.h"
#include "catenae/one_to_one.h"
#include "catenae/oscillator.h"
#include "catenae/overlay.h"
#include "catenae/oversample.h"
#include "catenae/pack.h"
#include "catenae/parallel.h"
#include "catenae/peak_meter.h"
#include "catenae/phasor.h"
#include "catenae/pink_noise.h"
#include "catenae/planar_section.h"
#include "catenae/port.h"
#include "catenae/ppm_design.h"
#include "catenae/ppm_meter.h"
#include "catenae/profile.h"
#include "catenae/ramped_biquad.h"
#include "catenae/ratio.h"
#include "catenae/rational_chain.h"
#include "catenae/resample.h"
#include "catenae/rms_meter.h"
#include "catenae/sample_format.h"
#include "catenae/sample_traits.h"
#include "catenae/sanitize.h"
#include "catenae/span.h"
#include "catenae/stage.h"
#include "catenae/stage_traits.h"
#include "catenae/steady.h"
#include "catenae/stft.h"
#include "catenae/svf.h"
#include "catenae/svf_controlled_design.h"
#include "catenae/svf_design.h"
#include "catenae/table_view.h"
#include "catenae/tap.h"
#include "catenae/tone.h"
#include "catenae/true_peak_meter.h"
#include "catenae/unit.h"
#include "catenae/unpack.h"
#include "catenae/version.h"
#include "catenae/window.h"
#include "catenae/wire.h"
#include "catenae/with.h"

#endif // CATENAE_CATENAE_H

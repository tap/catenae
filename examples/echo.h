/// @file echo.h
/// @brief The echo example's chains (guide: Echo): a call's far end and microphone in, its send
/// out, through the canceller and the residual suppressor behind it, at 16 kHz and at 48 kHz.
//
// Copyright 2026 Timothy Place
//
// The designs are echo_tables.h's, so nothing here runs a designer: an image of these chains links
// no software double. The hop is 256 frames, 16 ms at 16 kHz and 5.3 ms at 48 kHz.

#ifndef CATENAE_EXAMPLES_ECHO_H
#define CATENAE_EXAMPLES_ECHO_H

#include "catenae/chain.h"
#include "echo_tables.h"

namespace example {

    // ANCHOR: chain
    /// A wideband call's echo path: the canceller takes the far end and the microphone, a frame of
    /// two, and writes the far end, the residual and its estimate of the echo; the suppressor takes
    /// those three and writes the send, one value a frame.
    inline constexpr auto echo_path = echo_canceller_16k{canceller_16k} | echo_suppressor{suppressor_16k};
    using echo_path_t               = decltype(echo_path);
    // ANCHOR_END: chain

    /// The canceller alone at 16 kHz, its suppressor taken away: the far end, the residual and the
    /// estimate, for what the suppressor adds.
    inline constexpr auto echo_canceller = catenae::chain(echo_canceller_16k{canceller_16k});
    using echo_canceller_t               = decltype(echo_canceller);

    /// The same path at 48 kHz, a full-band call or a conference room's.
    inline constexpr auto echo_path_48k = echo_canceller_48k{canceller_48k} | echo_suppressor{suppressor_48k};
    using echo_path_48k_t               = decltype(echo_path_48k);

    static_assert(echo_path_t::rate_ratio == catenae::ratio{1, 1});
    static_assert(catenae::stage_traits<echo_path_t>::input_port::values_per_frame == 2);
    static_assert(catenae::stage_traits<echo_path_t>::output_port::values_per_frame == 1);

} // namespace example

#endif // CATENAE_EXAMPLES_ECHO_H

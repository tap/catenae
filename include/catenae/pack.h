/// @file pack.h
/// @brief `pack`: the native format a chain carries, written to the wire in a format's byte order and packing.
///
/// `pack<Format, Ch>` writes each native sample in one of `wire.h`'s formats, named by their width,
/// packing and byte order: `q15` as 16 bits, `q31` as 24 or 32. Byte order and packing exist only
/// at a chain's edges: a wire port is the output of a `pack` and of nothing else, so a chain that
/// ends with one fills the bytes the caller passes. Each format's loop over every sample is
/// compiled once, in `src/wire.cpp`.
///
/// | Contract   |                                                                                                  |
/// |------------|--------------------------------------------------------------------------------------------------|
/// | Ports      | `port<Format::native, Ch>` in, `wire_port<Format, Ch>` out: `q15` to 16 bits, `q31` to 24 and 32 |
/// | Ratio      | 1:1, input group 1 (frame-synchronous); not in place, the two ports differ                       |
/// | Configured | by nothing: the format and the channel count are its type                                        |
/// | State      | none (`rests_at_zero`)                                                                           |
/// | Workspace  | none                                                                                             |
/// | Latency    | exactly 0                                                                                        |
/// | Tail       | 0 frames                                                                                         |
/// | Formats    | `wire.h`'s ten                                                                                   |
/// | Rounding   | `q31` to 24 bits once, half up (add 2^7, floor), as `convert` narrows; every other format exact  |
/// | Saturation | 24 bits at their limits: `q31` of 0x7FFFFF80 and above is 24 bits' maximum                       |
/// | Unused     | a 24-in-32 word's unused byte: the sign's extension (LSB-justified) or zero (MSB-justified)      |
/// | Limits     | none                                                                                             |
///
/// Its requirements, @reqref{CAT-PACK-001} and @reqref{CAT-PACK-002}, are in
/// `requirements/pack.sdoc`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_PACK_H
#define CATENAE_PACK_H

#include "catenae/stage.h"
#include "catenae/wire.h"

CATENAE_BEGIN_NAMESPACE


/// `Ch` channels of native samples, written in wire format `Format`.
template <typename Format, std::size_t Ch>
class pack : public one_to_one_immediate {
    static_assert(wire::is_format<Format>::value, "catenae: pack writes a wire format (catenae/wire.h)");

  public:
    using input_port  = port<typename Format::native, Ch>; ///< what it reads
    using output_port = wire_port<Format, Ch>;             ///< the bytes it writes

    static constexpr bool is_in_place   = false;
    static constexpr bool rests_at_zero = true; ///< it remembers nothing

    /// Nothing.
    struct state {};

    using workspace = no_workspace; ///< nothing

    /// Every sample of every frame.
    std::size_t run(state&, workspace&, typename input_port::input_view in,
                    typename output_port::output_view out) const noexcept {
        detail::wire_pack<Format>(in.data(), out.data(), in.size());
        return in.size() / Ch;
    }
};


template <typename Format, std::size_t Ch>
struct is_stage<pack<Format, Ch>> : std::true_type {};


CATENAE_END_NAMESPACE

#endif // CATENAE_PACK_H

/// @file unpack.h
/// @brief `unpack`: samples off the wire, in their format's byte order and packing, into a chain's native format.
///
/// `unpack<Format, Ch>` reads samples in one of `wire.h`'s formats, named by their width, packing
/// and byte order, and writes each as its native format: a 16-bit sample as `q15`, a 24- or 32-bit
/// one as `q31`, 24 bits at its top. Byte order and packing exist only at a chain's edges: a wire
/// port is the input of an `unpack` and of nothing else, so a chain that begins with one takes the
/// bytes the caller passes and carries native samples inside. Each format's loop over every sample
/// is compiled once, in `src/wire.cpp`.
///
/// | Contract   |                                                                                                  |
/// |------------|--------------------------------------------------------------------------------------------------|
/// | Ports      | `wire_port<Format, Ch>` in, `port<Format::native, Ch>` out: 16 bits to `q15`, 24 and 32 to `q31` |
/// | Ratio      | 1:1, input group 1 (frame-synchronous); not in place, the two ports differ                       |
/// | Configured | by nothing: the format and the channel count are its type                                        |
/// | State      | none (`rests_at_zero`)                                                                           |
/// | Workspace  | none                                                                                             |
/// | Latency    | exactly 0                                                                                        |
/// | Tail       | 0 frames                                                                                         |
/// | Formats    | `wire.h`'s ten; every value exact, a 24-in-32 word's unused byte ignored                         |
/// | Limits     | none                                                                                             |
///
/// Its requirements, @reqref{CAT-UNPACK-001} and @reqref{CAT-UNPACK-002}, are in
/// `requirements/unpack.sdoc`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_UNPACK_H
#define CATENAE_UNPACK_H

#include "catenae/stage.h"
#include "catenae/wire.h"

CATENAE_BEGIN_NAMESPACE


/// `Ch` channels of samples in wire format `Format`, as their native format.
template <typename Format, std::size_t Ch>
class unpack : public one_to_one_immediate {
    static_assert(wire::is_format<Format>::value, "catenae: unpack reads a wire format (catenae/wire.h)");

  public:
    using input_port  = wire_port<Format, Ch>;             ///< the bytes it reads
    using output_port = port<typename Format::native, Ch>; ///< what it writes

    static constexpr bool is_in_place   = false;
    static constexpr bool rests_at_zero = true; ///< it remembers nothing

    /// Nothing.
    struct state {};

    using workspace = no_workspace; ///< nothing

    /// Every sample of every frame.
    std::size_t run(state&, workspace&, typename input_port::input_view in,
                    typename output_port::output_view out) const noexcept {
        const std::size_t samples = in.size() / Format::bytes_per_sample;
        detail::wire_unpack<Format>(in.data(), out.data(), samples);
        return samples / Ch;
    }
};


template <typename Format, std::size_t Ch>
struct is_stage<unpack<Format, Ch>> : std::true_type {};


CATENAE_END_NAMESPACE

#endif // CATENAE_UNPACK_H

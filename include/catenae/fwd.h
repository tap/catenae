/// @file fwd.h
/// @brief How a consumer forward-declares a catenae type.
///
/// Every name of catenae is declared in an inline namespace that carries the build's check level
/// (`catenae/namespace.h`), so a declaration written as `namespace catenae { class span; }` would
/// name another entity. A consumer includes this header instead. It is also the one place that
/// gives each template its default arguments; the defining headers include it.
///
/// | Contract |                                                                                          |
/// |----------|------------------------------------------------------------------------------------------|
/// | Declares | the vocabulary, the ports, the traits, the chain, `steady`, `parallel` and the junctions |
/// | Defaults | each template's default arguments, given here once                                       |
/// | Defines  | `dynamic_extent`, and the enums `layout` and `align`, which those defaults name          |
///
/// Its requirement, @reqref{CAT-FWD-001}, is in `requirements/fwd.sdoc`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_FWD_H
#define CATENAE_FWD_H

#include <cstddef>
#include <cstdint>

#include "catenae/namespace.h"

CATENAE_BEGIN_NAMESPACE


/// The extent of a span whose size is known only at run time.
inline constexpr std::size_t dynamic_extent = SIZE_MAX;
template <typename T, std::size_t Extent = dynamic_extent>
class span;

enum class check : std::uint8_t;
enum class [[nodiscard]] status : std::uint8_t;
template <typename E>
class unexpected;
template <typename T, typename E>
class expected;

struct ratio;
template <std::uint32_t Up, std::uint32_t Down>
struct ratio_t;
template <typename T>
struct holds_view;
template <typename T, std::size_t N>
class table_view;
template <typename Storage, int F>
struct fixed;
template <typename T>
struct complex;


/// How an audio port's channels lie in memory.
enum class layout : std::uint8_t {
    interleaved, ///< one frame after another, each Ch samples
    planar,      ///< Ch spans, one per channel
};


enum class signal_kind : std::uint8_t;
template <typename S, std::size_t Ch, layout L = layout::interleaved>
struct port;
template <typename S, std::size_t Ch, std::size_t Bins>
struct spectrum;
template <typename Format, std::size_t Ch>
struct wire_port;
template <typename Format, typename Unit>
struct control_port;
namespace unit {

    struct frequency;
    struct octaves;
    struct level;
    struct phase;

} // namespace unit


template <typename... Entries>
struct control_list;
template <typename Stage, typename Port>
struct control_at;

struct no_workspace;
struct stage_latency;
template <typename T>
struct is_stage;
template <typename T>
struct is_chain;
template <typename T>
struct is_size_exempt;
template <typename T>
struct stage_traits;

enum class clocks : std::uint8_t;
struct junction_latency;
template <typename T>
struct is_junction;
template <typename T>
struct junction_traits;

template <typename T>
struct is_analyzer;
template <typename T>
struct analyzer_traits;

enum class tail : std::uint8_t;
template <typename State, typename Workspace>
struct memory;
template <std::size_t Chunk, typename... Stages>
class chain_body;
template <typename... Stages>
class chain;
template <std::size_t Chunk, typename... Stages>
class chunked_chain;
template <typename Config>
class steady;


/// How `parallel` aligns its two arms' latencies, and `multiband_of` its bands'.
enum class align : std::uint8_t {
    by_type,   ///< a delay the types size, in the arm or the band that is ahead
    by_caller, ///< none: the caller places a delay in one
};


template <typename A, typename B, align Align = align::by_type>
class parallel;

template <typename S, std::size_t Ch, std::size_t Capacity, std::size_t Target, std::size_t Push>
class handoff;
struct handoff_report;
template <typename T>
class mailbox;
template <typename T>
class exchange;
template <std::size_t N>
class exchange_slots;
template <typename Chain>
struct feeding_scratch;
template <typename Chain>
struct fed_by_memory;
template <typename Chain, std::size_t MaxRequest>
struct fed_by_scratch;


CATENAE_END_NAMESPACE

#endif // CATENAE_FWD_H

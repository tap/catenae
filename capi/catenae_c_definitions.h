/// @file catenae_c_definitions.h
/// @brief The C ABI's definitions (PLAN.md section 7.5): what each kind of manifest row exports,
/// for the files that define a notebook's section.
//
// Copyright 2026 Timothy Place
//
// A notebook's file (capi/<notebook>.cpp) describes each entry of its section in namespace
// catenae_c_types, as a struct named for the entry:
//
//   using type = ...;                      the chain or junction
//   static type shipped() noexcept;        its configuration as the library ships it
//   static catenae::expected<type, catenae::status> <maker>(parameters...) noexcept;     (M rows)
//   static constexpr catenae_c_design_layout <maker>_layout() noexcept;                  (D rows)
//   static catenae::expected<type, catenae::status> <maker>(void* table, std::size_t table_size,
//       void* scratch, std::size_t scratch_size, parameters...) noexcept;                (D rows)
//   static void set_<parameter>(type&, value) noexcept;                                 (P rows)
//   static void <reader>(const type&, const catenae::state_of<type>&, value*) noexcept;  (R rows)
//   static void <event>(const type&, catenae::state_of<type>&) noexcept;                (E rows)
//   static std::size_t call(const type&, catenae::state_of<type>&, catenae::workspace_of<type>&,
//       in span, out span, control, control_values...) noexcept;                       (K rows)
//   template <typename Sources, typename Handle>
//   static std::size_t play(const type&, catenae::state_of<type>&, catenae::workspace_of<type>&,
//       in span, out span, Sources&, ticks, const Handle&, control, control_values...) noexcept;
//                                                                                        (Q rows)
//
// A K row's call gives each control, its values already checked, to the stage it drives with its
// unit, as control<Stage, Unit>(values); its count is the call's frames. An E row's event reaches
// its stage through the chain and each holder, as a C++ caller's does, and calls the stage's event
// on that stage's part of the state.
//
// then expands its section with the CATENAE_C_DEFINE_ macros below. Each check is a status, and
// the library's boundary checks then hold, so at the boundary level its handler is never reached
// from C. At the audit level the library's own audit checks are made behind them, for every kind
// of row, and a call that fails one reaches the handler. Among them: a control or a key over the
// call's output; a backing over the call's buffers or, at its init, over the row's state; a state
// never initialised; a backing's size that its configuration changed since its init; and a call
// of a row that holds a recursive stage on a thread whose flush-to-zero is not the build's. No
// status names them: a C caller keeps them.

#ifndef CATENAE_CAPI_CATENAE_C_DEFINITIONS_H
#define CATENAE_CAPI_CATENAE_C_DEFINITIONS_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <new>
#include <type_traits>

#include "catenae/chain.h"
#include "catenae/expected.h"
#include "catenae/frame_clock.h"
#include "catenae/midi.h"
#include "catenae/play.h"
#include "catenae/span.h"
#include "catenae_c_abi.h"

// A second library's definitions file includes its own header and defines CATENAE_C_PREFIX, its
// prefix, before this one; catenae's own files define neither, and are catenae's.
#ifndef CATENAE_C_PREFIX
#include "catenae_c.h"
#define CATENAE_C_PREFIX catenae_c_
#endif

namespace catenae_c_detail {

    // catenae::status is the C ABI's first four codes.
    static_assert(static_cast<int>(catenae::status::invalid_argument) == CATENAE_C_INVALID_ARGUMENT
                      && static_cast<int>(catenae::status::out_of_range) == CATENAE_C_OUT_OF_RANGE
                      && static_cast<int>(catenae::status::unsupported) == CATENAE_C_UNSUPPORTED
                      && static_cast<int>(catenae::status::size_mismatch) == CATENAE_C_WRONG_SIZE,
                  "catenae_c: the first four codes are catenae::status's");

    /// The C type of a port's values: a wire format's bytes are uint8_t in C.
    template <typename V>
    struct c_value {
        using type = V;
    };

    template <>
    struct c_value<std::byte> {
        using type = std::uint8_t;
    };

    template <typename V>
    using c_value_t = typename c_value<V>::type;

    template <typename T>
    bool aligned(const void* p) noexcept {
        return reinterpret_cast<std::uintptr_t>(p) % alignof(T) == 0; // an address's alignment (DEV-016)
    }

    /// Storage of at least sizeof(T), aligned for it.
    inline catenae_c_status storage_for(const void* p, std::size_t size, std::size_t need,
                                        std::size_t alignment) noexcept {
        if (p == nullptr) {
            return CATENAE_C_NULL;
        }
        if (size < need) {
            return CATENAE_C_WRONG_SIZE;
        }
        if (reinterpret_cast<std::uintptr_t>(p) % alignment != 0) { // DEV-016
            return CATENAE_C_MISALIGNED;
        }
        return CATENAE_C_OK;
    }

    /// A configuration the caller holds: one made in its storage by configuration_copy or a
    /// maker, passed with the exact size this target gives it.
    template <typename T>
    catenae_c_status configuration(const void* p, std::size_t size, const T*& out) noexcept {
        if (p == nullptr) {
            return CATENAE_C_NULL;
        }
        if (size != sizeof(T)) {
            return CATENAE_C_WRONG_SIZE;
        }
        if (!aligned<T>(p)) {
            return CATENAE_C_MISALIGNED;
        }
        out = std::launder(static_cast<const T*>(p));
        return CATENAE_C_OK;
    }

    template <typename T>
    catenae_c_status configuration(void* p, std::size_t size, T*& out) noexcept {
        const T*               c = nullptr;
        const catenae_c_status r = catenae_c_detail::configuration(static_cast<const void*>(p), size, c);
        out                      = r == CATENAE_C_OK ? std::launder(static_cast<T*>(p)) : nullptr;
        return r;
    }

    /// A state or workspace in the caller's storage: at least its size, aligned for it.
    template <typename T>
    catenae_c_status storage(void* p, std::size_t size, T*& out) noexcept {
        const catenae_c_status r = storage_for(p, size, sizeof(T), alignof(T));
        out                      = r == CATENAE_C_OK ? static_cast<T*>(p) : nullptr;
        return r;
    }

    template <typename T>
    catenae_c_status storage(const void* p, std::size_t size, const T*& out) noexcept {
        const catenae_c_status r = storage_for(p, size, sizeof(T), alignof(T));
        out                      = r == CATENAE_C_OK ? static_cast<const T*>(p) : nullptr;
        return r;
    }

    /// A made configuration constructed in the caller's storage, or the reason it was not made.
    template <typename T>
    catenae_c_status emplace(void* dst, std::size_t size, const catenae::expected<T, catenae::status>& made) noexcept {
        const catenae_c_status r = storage_for(dst, size, sizeof(T), alignof(T));
        if (r != CATENAE_C_OK) {
            return r;
        }
        if (!made) {
            return static_cast<catenae_c_status>(made.error());
        }
        ::new (dst) T(*made);
        return CATENAE_C_OK;
    }

    // Chains.

    template <typename E>
    void chain_layout(catenae_c_layout* layout) noexcept {
        using T = typename E::type;
        if (layout != nullptr) {
            *layout = catenae_c_layout{sizeof(T),
                                       alignof(T),
                                       sizeof(catenae::state_of<T>),
                                       alignof(catenae::state_of<T>),
                                       sizeof(catenae::workspace_of<T>),
                                       alignof(catenae::workspace_of<T>),
                                       0,
                                       0};
        }
    }

    template <typename E>
    catenae_c_status configuration_copy(void* dst, std::size_t size) noexcept {
        using T                  = typename E::type;
        const catenae_c_status r = storage_for(dst, size, sizeof(T), alignof(T));
        if (r == CATENAE_C_OK) {
            ::new (dst) T(E::shipped());
        }
        return r;
    }

    template <typename E>
    catenae_c_status chain_init(const void* configuration_p, std::size_t configuration_size, void* state_p,
                                std::size_t state_size) noexcept {
        using T                  = typename E::type;
        const T*              c  = nullptr;
        catenae::state_of<T>* st = nullptr;
        catenae_c_status      r  = catenae_c_detail::configuration(configuration_p, configuration_size, c);
        if (r == CATENAE_C_OK) {
            r = catenae_c_detail::storage(state_p, state_size, st);
        }
        if (r == CATENAE_C_OK) {
            c->reset(*st);
        }
        return r;
    }

    template <typename E>
    catenae_c_status outputs_for(const void* configuration_p, std::size_t configuration_size, const void* state_p,
                                 std::size_t state_size, std::size_t frames, std::size_t* outputs) noexcept {
        using T                        = typename E::type;
        const T*                    c  = nullptr;
        const catenae::state_of<T>* st = nullptr;
        catenae_c_status            r  = catenae_c_detail::configuration(configuration_p, configuration_size, c);
        if (r == CATENAE_C_OK) {
            r = catenae_c_detail::storage(state_p, state_size, st);
        }
        if (r == CATENAE_C_OK && outputs == nullptr) {
            r = CATENAE_C_NULL;
        }
        if (r == CATENAE_C_OK) {
            *outputs = c->outputs_for(*st, frames);
        }
        return r;
    }

    template <typename E>
    catenae_c_status process(const void* configuration_p, std::size_t configuration_size, void* state_p,
                             std::size_t state_size, void* workspace_p, std::size_t workspace_size, const void* in,
                             std::size_t in_values, void* out, std::size_t out_values, std::size_t* written) noexcept {
        using T                          = typename E::type;
        using in_value                   = typename T::input_port::value_type;
        using out_value                  = typename T::output_port::value_type;
        constexpr std::size_t     in_ch  = T::input_port::values_per_frame;
        constexpr std::size_t     out_ch = T::output_port::values_per_frame;
        const T*                  c      = nullptr;
        catenae::state_of<T>*     st     = nullptr;
        catenae::workspace_of<T>* ws     = nullptr;
        catenae_c_status          r      = catenae_c_detail::configuration(configuration_p, configuration_size, c);
        if (r == CATENAE_C_OK) {
            r = catenae_c_detail::storage(state_p, state_size, st);
        }
        if (r == CATENAE_C_OK) {
            r = catenae_c_detail::storage(workspace_p, workspace_size, ws);
        }
        if (r != CATENAE_C_OK) {
            return r;
        }
        if ((in == nullptr && in_values != 0) || (out == nullptr && out_values != 0) || written == nullptr) {
            return CATENAE_C_NULL;
        }
        if (in_values % in_ch != 0) {
            return CATENAE_C_NOT_WHOLE_FRAMES;
        }
        if (out_values / out_ch < c->outputs_for(*st, in_values / in_ch)) {
            return CATENAE_C_OUTPUT_TOO_SMALL;
        }
        const catenae::span<const in_value> in_view(static_cast<const in_value*>(in), in_values);
        const catenae::span<out_value>      out_view(static_cast<out_value*>(out), out_values);
        *written = c->process(*st, *ws, in_view, out_view) * out_ch;
        return CATENAE_C_OK;
    }

    /// Whether each control, a pointer and its count, has the call's frames: a count that is not
    /// the frames is CATENAE_C_CONTROL_LENGTH, a null pointer with values CATENAE_C_NULL.
    inline catenae_c_status controls_checked(std::size_t) noexcept {
        return CATENAE_C_OK;
    }

    template <typename V, typename... Rest>
    catenae_c_status controls_checked(std::size_t frames, const V* values, std::size_t count,
                                      const Rest&... rest) noexcept {
        if (values == nullptr && count != 0) {
            return CATENAE_C_NULL;
        }
        if (count != frames) {
            return CATENAE_C_CONTROL_LENGTH;
        }
        return catenae_c_detail::controls_checked(frames, rest...);
    }

    /// A chain with controls: process's checks, then each control's, then the entry's call.
    template <typename E, typename... Controls>
    catenae_c_status process_controlled(const void* configuration_p, std::size_t configuration_size, void* state_p,
                                        std::size_t state_size, void* workspace_p, std::size_t workspace_size,
                                        const void* in, std::size_t in_values, void* out, std::size_t out_values,
                                        std::size_t* written, const Controls&... controls) noexcept {
        using T                          = typename E::type;
        using in_value                   = typename T::input_port::value_type;
        using out_value                  = typename T::output_port::value_type;
        constexpr std::size_t     in_ch  = T::input_port::values_per_frame;
        constexpr std::size_t     out_ch = T::output_port::values_per_frame;
        const T*                  c      = nullptr;
        catenae::state_of<T>*     st     = nullptr;
        catenae::workspace_of<T>* ws     = nullptr;
        catenae_c_status          r      = catenae_c_detail::configuration(configuration_p, configuration_size, c);
        if (r == CATENAE_C_OK) {
            r = catenae_c_detail::storage(state_p, state_size, st);
        }
        if (r == CATENAE_C_OK) {
            r = catenae_c_detail::storage(workspace_p, workspace_size, ws);
        }
        if (r != CATENAE_C_OK) {
            return r;
        }
        if ((in == nullptr && in_values != 0) || (out == nullptr && out_values != 0) || written == nullptr) {
            return CATENAE_C_NULL;
        }
        if (in_values % in_ch != 0) {
            return CATENAE_C_NOT_WHOLE_FRAMES;
        }
        const std::size_t frames = in_values / in_ch;
        r                        = catenae_c_detail::controls_checked(frames, controls...);
        if (r != CATENAE_C_OK) {
            return r;
        }
        if (out_values / out_ch < c->outputs_for(*st, frames)) {
            return CATENAE_C_OUTPUT_TOO_SMALL;
        }
        const catenae::span<const in_value> in_view(static_cast<const in_value*>(in), in_values);
        const catenae::span<out_value>      out_view(static_cast<out_value*>(out), out_values);
        *written = E::call(*c, *st, *ws, in_view, out_view, controls...) * out_ch;
        return CATENAE_C_OK;
    }

    /// A chain whose stage takes a key: process's checks, then the key's, then each control's, then
    /// the entry's call. A key whose count is not the call's frames times its values a frame is
    /// CATENAE_C_KEY_LENGTH, a null pointer with values CATENAE_C_NULL.
    template <typename E, std::size_t KeyValues, typename K, typename... Controls>
    catenae_c_status process_keyed(const void* configuration_p, std::size_t configuration_size, void* state_p,
                                   std::size_t state_size, void* workspace_p, std::size_t workspace_size,
                                   const void* in, std::size_t in_values, void* out, std::size_t out_values,
                                   std::size_t* written, const K* key, std::size_t key_values,
                                   const Controls&... controls) noexcept {
        using T                          = typename E::type;
        using in_value                   = typename T::input_port::value_type;
        using out_value                  = typename T::output_port::value_type;
        constexpr std::size_t     in_ch  = T::input_port::values_per_frame;
        constexpr std::size_t     out_ch = T::output_port::values_per_frame;
        const T*                  c      = nullptr;
        catenae::state_of<T>*     st     = nullptr;
        catenae::workspace_of<T>* ws     = nullptr;
        catenae_c_status          r      = catenae_c_detail::configuration(configuration_p, configuration_size, c);
        if (r == CATENAE_C_OK) {
            r = catenae_c_detail::storage(state_p, state_size, st);
        }
        if (r == CATENAE_C_OK) {
            r = catenae_c_detail::storage(workspace_p, workspace_size, ws);
        }
        if (r != CATENAE_C_OK) {
            return r;
        }
        if ((in == nullptr && in_values != 0) || (out == nullptr && out_values != 0) || written == nullptr
            || (key == nullptr && key_values != 0)) {
            return CATENAE_C_NULL;
        }
        if (in_values % in_ch != 0) {
            return CATENAE_C_NOT_WHOLE_FRAMES;
        }
        const std::size_t frames = in_values / in_ch;
        if (key_values != frames * KeyValues) {
            return CATENAE_C_KEY_LENGTH;
        }
        r = catenae_c_detail::controls_checked(frames, controls...);
        if (r != CATENAE_C_OK) {
            return r;
        }
        if (out_values / out_ch < c->outputs_for(*st, frames)) {
            return CATENAE_C_OUTPUT_TOO_SMALL;
        }
        const catenae::span<const in_value> in_view(static_cast<const in_value*>(in), in_values);
        const catenae::span<out_value>      out_view(static_cast<out_value*>(out), out_values);
        *written = E::call(*c, *st, *ws, in_view, out_view, key, key_values, controls...) * out_ch;
        return CATENAE_C_OK;
    }

    /// Whether a keyed entry's key is its manifest row's: the key port of the stage it enters.
    template <typename E, typename Key, std::size_t KeyValues>
    constexpr bool key_row() noexcept {
        using port = typename E::key_stage::key_port;
        static_assert(std::is_same<c_value_t<typename port::value_type>, Key>::value,
                      "catenae_c: a key's type is its manifest row's");
        static_assert(port::values_per_frame == KeyValues, "catenae_c: a key's values a frame are its manifest row's");
        return true;
    }

    /// Whether the backings a row's init takes, each a pointer and a count, are the chain's in
    /// order: as many, each pointer to its backing's values.
    template <typename List, typename... Args>
    struct backings_match : std::false_type {};

    template <>
    struct backings_match<catenae::backing_list<>> : std::true_type {};

    template <typename Entry, typename... Entries, typename V, typename... Rest>
    struct backings_match<catenae::backing_list<Entry, Entries...>, V*, std::size_t, Rest...>
    : std::integral_constant<bool, std::is_same<c_value_t<typename Entry::value_type>, V>::value
                                       && backings_match<catenae::backing_list<Entries...>, Rest...>::value> {};

    /// Each backing's pointer and count against the size its configuration gives it: a null
    /// pointer with values CATENAE_C_NULL, fewer values than its size CATENAE_C_BACKING_LENGTH.
    template <std::size_t N>
    catenae_c_status backings_checked(const std::array<std::size_t, N>&, std::size_t) noexcept {
        return CATENAE_C_OK;
    }

    template <std::size_t N, typename V, typename... Rest>
    catenae_c_status backings_checked(const std::array<std::size_t, N>& sizes, std::size_t i, V* values,
                                      std::size_t count, Rest... rest) noexcept {
        if (values == nullptr && count != 0) {
            return CATENAE_C_NULL;
        }
        if (count < sizes[i]) {
            return CATENAE_C_BACKING_LENGTH;
        }
        return catenae_c_detail::backings_checked(sizes, i + 1, rest...);
    }

    /// A chain that holds a backing: the configuration and state checked, then each backing
    /// against its size, then the entry's reset over them.
    template <typename E, typename... Backings>
    catenae_c_status init_backed(const void* configuration_p, std::size_t configuration_size, void* state_p,
                                 std::size_t state_size, Backings... backings) noexcept {
        using T = typename E::type;
        static_assert(backings_match<typename catenae::stage_traits<T>::backings, Backings...>::value,
                      "catenae_c: a backed row's init takes each of its chain's backings, in order");
        const T*              c  = nullptr;
        catenae::state_of<T>* st = nullptr;
        catenae_c_status      r  = catenae_c_detail::configuration(configuration_p, configuration_size, c);
        if (r == CATENAE_C_OK) {
            r = catenae_c_detail::storage(state_p, state_size, st);
        }
        if (r == CATENAE_C_OK) {
            r = catenae_c_detail::backings_checked(c->backing_sizes(), 0, backings...);
        }
        if (r == CATENAE_C_OK) {
            E::reset(*c, *st, backings...);
        }
        return r;
    }

    /// Each backing's size for a configuration, as many as the chain has.
    template <typename E>
    catenae_c_status backing_sizes(const void* configuration_p, std::size_t configuration_size, std::size_t* sizes,
                                   std::size_t count) noexcept {
        using T                = typename E::type;
        const T*         c     = nullptr;
        catenae_c_status r     = catenae_c_detail::configuration(configuration_p, configuration_size, c);
        constexpr auto   total = catenae::stage_traits<T>::backings::size;
        if (r == CATENAE_C_OK && sizes == nullptr && count != 0) {
            r = CATENAE_C_NULL;
        }
        if (r == CATENAE_C_OK && count != total) {
            r = CATENAE_C_WRONG_SIZE;
        }
        if (r == CATENAE_C_OK) {
            const auto each = c->backing_sizes();
            for (std::size_t i = 0; i < total; ++i) {
                sizes[i] = each[i];
            }
        }
        return r;
    }

    /// Whether a chain entry's types and sizes are its manifest row's.
    template <typename E, typename In, std::size_t InValues, typename Out, std::size_t OutValues, std::size_t Ccap,
              std::size_t Calign, std::size_t Scap, std::size_t Salign, std::size_t Wcap, std::size_t Walign>
    constexpr bool chain_row() noexcept {
        using T = typename E::type;
        static_assert(std::is_same<c_value_t<typename T::input_port::value_type>, In>::value,
                      "catenae_c: a chain's input type is its manifest row's");
        static_assert(std::is_same<c_value_t<typename T::output_port::value_type>, Out>::value,
                      "catenae_c: a chain's output type is its manifest row's");
        static_assert(T::input_port::values_per_frame == InValues && T::output_port::values_per_frame == OutValues,
                      "catenae_c: a chain's values a frame are its manifest row's");
        static_assert(sizeof(T) <= Ccap && alignof(T) <= Calign,
                      "catenae_c: a configuration fits its manifest capacity and alignment");
        static_assert(sizeof(catenae::state_of<T>) <= Scap && alignof(catenae::state_of<T>) <= Salign,
                      "catenae_c: a state fits its manifest capacity and alignment");
        static_assert(sizeof(catenae::workspace_of<T>) <= Wcap && alignof(catenae::workspace_of<T>) <= Walign,
                      "catenae_c: a workspace fits its manifest capacity and alignment");
        return true;
    }

    // Junctions.

    template <typename E>
    void junction_layout(catenae_c_layout* layout) noexcept {
        using T = typename E::type;
        if (layout != nullptr) {
            *layout = catenae_c_layout{
                sizeof(T), alignof(T), sizeof(catenae::state_of<T>),    alignof(catenae::state_of<T>),
                0,         0,          sizeof(typename T::report_type), alignof(typename T::report_type)};
        }
    }

    template <typename E>
    catenae_c_status push(const void* configuration_p, std::size_t configuration_size, void* state_p,
                          std::size_t state_size, const void* in, std::size_t in_values,
                          std::size_t* accepted) noexcept {
        using T                  = typename E::type;
        using value              = typename T::sink_port::value_type;
        constexpr std::size_t ch = T::sink_port::values_per_frame;
        const T*              c  = nullptr;
        catenae::state_of<T>* st = nullptr;
        catenae_c_status      r  = catenae_c_detail::configuration(configuration_p, configuration_size, c);
        if (r == CATENAE_C_OK) {
            r = catenae_c_detail::storage(state_p, state_size, st);
        }
        if (r != CATENAE_C_OK) {
            return r;
        }
        if ((in == nullptr && in_values != 0) || accepted == nullptr) {
            return CATENAE_C_NULL;
        }
        if (in_values % ch != 0) {
            return CATENAE_C_NOT_WHOLE_FRAMES;
        }
        if (in_values / ch > T::largest_push) {
            return CATENAE_C_TOO_LONG;
        }
        *accepted = c->push(*st, catenae::span<const value>(static_cast<const value*>(in), in_values)) * ch;
        return CATENAE_C_OK;
    }

    template <typename E>
    catenae_c_status pull(const void* configuration_p, std::size_t configuration_size, void* state_p,
                          std::size_t state_size, void* out, std::size_t out_values, std::size_t* real) noexcept {
        using T                  = typename E::type;
        using value              = typename T::source_port::value_type;
        constexpr std::size_t ch = T::source_port::values_per_frame;
        const T*              c  = nullptr;
        catenae::state_of<T>* st = nullptr;
        catenae_c_status      r  = catenae_c_detail::configuration(configuration_p, configuration_size, c);
        if (r == CATENAE_C_OK) {
            r = catenae_c_detail::storage(state_p, state_size, st);
        }
        if (r != CATENAE_C_OK) {
            return r;
        }
        if ((out == nullptr && out_values != 0) || real == nullptr) {
            return CATENAE_C_NULL;
        }
        if (out_values % ch != 0) {
            return CATENAE_C_NOT_WHOLE_FRAMES;
        }
        if (out_values / ch > T::largest_pull) {
            return CATENAE_C_TOO_LONG;
        }
        *real = c->pull(*st, catenae::span<value>(static_cast<value*>(out), out_values)) * ch;
        return CATENAE_C_OK;
    }

    template <typename E>
    catenae_c_status report(const void* configuration_p, std::size_t configuration_size, const void* state_p,
                            std::size_t state_size, void* out, std::size_t out_size) noexcept {
        using T                        = typename E::type;
        using report_t                 = typename T::report_type;
        const T*                    c  = nullptr;
        const catenae::state_of<T>* st = nullptr;
        catenae_c_status            r  = catenae_c_detail::configuration(configuration_p, configuration_size, c);
        if (r == CATENAE_C_OK) {
            r = catenae_c_detail::storage(state_p, state_size, st);
        }
        if (r == CATENAE_C_OK) {
            r = storage_for(out, out_size, sizeof(report_t), alignof(report_t));
        }
        if (r == CATENAE_C_OK) {
            ::new (out) report_t(c->report(*st));
        }
        return r;
    }

    /// Whether a junction entry's types and sizes are its manifest row's.
    template <typename E, typename V, std::size_t Values, std::size_t Ccap, std::size_t Calign, std::size_t Scap,
              std::size_t Salign, std::size_t Rcap, std::size_t Ralign>
    constexpr bool junction_row() noexcept {
        using T = typename E::type;
        static_assert(std::is_same<c_value_t<typename T::sink_port::value_type>, V>::value
                          && std::is_same<c_value_t<typename T::source_port::value_type>, V>::value,
                      "catenae_c: a junction's value type is its manifest row's");
        static_assert(T::sink_port::values_per_frame == Values && T::source_port::values_per_frame == Values,
                      "catenae_c: a junction's values a frame are its manifest row's");
        static_assert(sizeof(T) <= Ccap && alignof(T) <= Calign,
                      "catenae_c: a configuration fits its manifest capacity and alignment");
        static_assert(sizeof(catenae::state_of<T>) <= Scap && alignof(catenae::state_of<T>) <= Salign,
                      "catenae_c: a state fits its manifest capacity and alignment");
        static_assert(sizeof(typename T::report_type) <= Rcap && alignof(typename T::report_type) <= Ralign,
                      "catenae_c: a report fits its manifest capacity and alignment");
        return true;
    }

    // Setters, readers and table designs.

    template <typename E, typename V, void (*Set)(typename E::type&, V) noexcept>
    catenae_c_status set(void* configuration_p, std::size_t configuration_size, V value) noexcept {
        typename E::type*      c = nullptr;
        const catenae_c_status r = catenae_c_detail::configuration(configuration_p, configuration_size, c);
        if (r == CATENAE_C_OK) {
            Set(*c, value);
        }
        return r;
    }

    template <typename E, typename V, std::size_t Count,
              void (*Read)(const typename E::type&, const catenae::state_of<typename E::type>&, V*) noexcept>
    catenae_c_status read(const void* configuration_p, std::size_t configuration_size, const void* state_p,
                          std::size_t state_size, V* out, std::size_t out_count) noexcept {
        using T                        = typename E::type;
        const T*                    c  = nullptr;
        const catenae::state_of<T>* st = nullptr;
        catenae_c_status            r  = catenae_c_detail::configuration(configuration_p, configuration_size, c);
        if (r == CATENAE_C_OK) {
            r = catenae_c_detail::storage(state_p, state_size, st);
        }
        if (r == CATENAE_C_OK && out == nullptr) {
            r = CATENAE_C_NULL;
        }
        if (r == CATENAE_C_OK && out_count != Count) {
            r = CATENAE_C_WRONG_SIZE;
        }
        if (r == CATENAE_C_OK) {
            Read(*c, *st, out);
        }
        return r;
    }

    /// An event: the configuration and the state checked, then the entry's event on the state.
    template <typename E, void (*Event)(const typename E::type&, catenae::state_of<typename E::type>&) noexcept>
    catenae_c_status send(const void* configuration_p, std::size_t configuration_size, void* state_p,
                          std::size_t state_size) noexcept {
        using T                  = typename E::type;
        const T*              c  = nullptr;
        catenae::state_of<T>* st = nullptr;
        catenae_c_status      r  = catenae_c_detail::configuration(configuration_p, configuration_size, c);
        if (r == CATENAE_C_OK) {
            r = catenae_c_detail::storage(state_p, state_size, st);
        }
        if (r == CATENAE_C_OK) {
            Event(*c, *st);
        }
        return r;
    }

    /// Whether a table design's caller storage is its layout's: present, as large, as aligned.
    inline catenae_c_status design_storage(const catenae_c_design_layout& layout, const void* table,
                                           std::size_t table_size, const void* scratch,
                                           std::size_t scratch_size) noexcept {
        catenae_c_status r = storage_for(table, table_size, layout.table_size, layout.table_align);
        if (r == CATENAE_C_OK && layout.scratch_size != 0) {
            r = storage_for(scratch, scratch_size, layout.scratch_size, layout.scratch_align);
        }
        return r;
    }

    // Chains played from a MIDI queue.

    /// A played row's state: the chain's, and beside it the frame clock's design and state, the
    /// queue, the parser's and the translation's states, and the packets applied late.
    template <typename T, std::size_t Capacity>
    struct played_state {
        catenae::state_of<T>                          chain;       ///< the chain's
        catenae::frame_clock_design                   clock;       ///< the frame clock's design, made at init
        catenae::frame_clock_state                    clock_state; ///< the clock's shared words
        typename catenae::midi_queue<Capacity>::state queue;       ///< the queue's
        catenae::byte_parser_state                    parser;      ///< the producer's parser's
        catenae::translator_state                     translator;  ///< the producer's translation's
        std::uint32_t                                 late;        ///< packets applied after their frame
    };

    template <typename E, std::size_t Capacity>
    using played_state_of = played_state<typename E::type, Capacity>;

    template <typename E, std::size_t Capacity>
    void played_layout(catenae_c_layout* layout) noexcept {
        using T = typename E::type;
        using S = played_state_of<E, Capacity>;
        if (layout != nullptr) {
            *layout = catenae_c_layout{sizeof(T),
                                       alignof(T),
                                       sizeof(S),
                                       alignof(S),
                                       sizeof(catenae::workspace_of<T>),
                                       alignof(catenae::workspace_of<T>),
                                       0,
                                       0};
        }
    }

    /// The configuration and a played state, checked.
    template <typename E, std::size_t Capacity>
    catenae_c_status played_storage(const void* configuration_p, std::size_t configuration_size, void* state_p,
                                    std::size_t state_size, const typename E::type*& c,
                                    played_state_of<E, Capacity>*& st) noexcept {
        catenae_c_status r = catenae_c_detail::configuration(configuration_p, configuration_size, c);
        if (r == CATENAE_C_OK) {
            r = catenae_c_detail::storage(state_p, state_size, st);
        }
        return r;
    }

    /// Reset: the chain's state, the queue emptied and its dropped count 0, the parser and the
    /// translation at rest, the late count 0, and the frame clock made from its spec, no buffer yet
    /// published. A spec from_spec() refuses is its status, returned before anything is reset: the
    /// row is as it was.
    template <typename E, std::size_t Capacity>
    catenae_c_status played_init(const void* configuration_p, std::size_t configuration_size, void* state_p,
                                 std::size_t state_size, std::uint32_t ticks_numerator, std::uint32_t ticks_denominator,
                                 std::uint32_t latency_frames) noexcept {
        const typename E::type*       c  = nullptr;
        played_state_of<E, Capacity>* st = nullptr;
        const catenae_c_status r = catenae_c_detail::played_storage<E, Capacity>(configuration_p, configuration_size,
                                                                                 state_p, state_size, c, st);
        if (r != CATENAE_C_OK) {
            return r;
        }
        const auto clock = catenae::frame_clock_design::from_spec(
            catenae::frame_clock_spec{ticks_numerator, ticks_denominator, latency_frames});
        if (!clock) {
            return static_cast<catenae_c_status>(clock.error());
        }
        c->reset(st->chain);
        st->clock       = *clock;
        st->clock_state = catenae::frame_clock_state{};
        st->queue       = typename catenae::midi_queue<Capacity>::state{};
        st->parser      = catenae::byte_parser_state{};
        st->translator  = catenae::translator_state{};
        st->late        = 0u;
        return CATENAE_C_OK;
    }

    template <typename E, std::size_t Capacity>
    catenae_c_status played_outputs_for(const void* configuration_p, std::size_t configuration_size,
                                        const void* state_p, std::size_t state_size, std::size_t frames,
                                        std::size_t* outputs) noexcept {
        using T                                = typename E::type;
        const T*                            c  = nullptr;
        const played_state_of<E, Capacity>* st = nullptr;
        catenae_c_status                    r = catenae_c_detail::configuration(configuration_p, configuration_size, c);
        if (r == CATENAE_C_OK) {
            r = catenae_c_detail::storage(state_p, state_size, st);
        }
        if (r == CATENAE_C_OK && outputs == nullptr) {
            r = CATENAE_C_NULL;
        }
        if (r == CATENAE_C_OK) {
            *outputs = c->outputs_for(st->chain, frames);
        }
        return r;
    }

    /// `play`: process's checks, a null handler with the null buffers, then each control's, the
    /// output's room, and last a call longer than the clock's latency refused; then the entry's call
    /// with the handler. A state never initialised has a latency of 0, so a call with frames that
    /// passes the earlier checks is refused there with CATENAE_C_CALL_ABOVE_LATENCY, at either
    /// level. A call of no frames is not refused: at the audit level it reaches the handler by the
    /// chain's check of its state. Nothing else is promised of one. The controls are passed on as the
    /// caller's own pointers, so what the handler writes from its frame on is what the chain reads.
    /// The late count moves after the call: read inside the handler, it does not yet count the
    /// call's own.
    template <typename E, std::size_t Capacity, typename... Controls>
    catenae_c_status played_process(const void* configuration_p, std::size_t configuration_size, void* state_p,
                                    std::size_t state_size, void* workspace_p, std::size_t workspace_size,
                                    const void* in, std::size_t in_values, void* out, std::size_t out_values,
                                    std::size_t* written, std::uint32_t ticks, catenae_c_handler handler, void* user,
                                    const Controls&... controls) noexcept {
        using T                              = typename E::type;
        using in_value                       = typename T::input_port::value_type;
        using out_value                      = typename T::output_port::value_type;
        constexpr std::size_t         in_ch  = T::input_port::values_per_frame;
        constexpr std::size_t         out_ch = T::output_port::values_per_frame;
        const T*                      c      = nullptr;
        played_state_of<E, Capacity>* st     = nullptr;
        catenae::workspace_of<T>*     ws     = nullptr;
        catenae_c_status r = catenae_c_detail::played_storage<E, Capacity>(configuration_p, configuration_size, state_p,
                                                                           state_size, c, st);
        if (r == CATENAE_C_OK) {
            r = catenae_c_detail::storage(workspace_p, workspace_size, ws);
        }
        if (r != CATENAE_C_OK) {
            return r;
        }
        if ((in == nullptr && in_values != 0) || (out == nullptr && out_values != 0) || written == nullptr
            || handler == nullptr) {
            return CATENAE_C_NULL;
        }
        if (in_values % in_ch != 0) {
            return CATENAE_C_NOT_WHOLE_FRAMES;
        }
        const std::size_t frames = in_values / in_ch;
        r                        = catenae_c_detail::controls_checked(frames, controls...);
        if (r != CATENAE_C_OK) {
            return r;
        }
        if (out_values / out_ch < c->outputs_for(st->chain, frames)) {
            return CATENAE_C_OUTPUT_TOO_SMALL;
        }
        if (frames > st->clock.latency_frames) {
            return CATENAE_C_CALL_ABOVE_LATENCY;
        }
        const catenae::frame_clock          clock{st->clock};
        catenae::sources<Capacity>          src{&clock, &st->clock_state, {&st->queue}, 0u};
        const catenae::span<const in_value> in_view(static_cast<const in_value*>(in), in_values);
        const catenae::span<out_value>      out_view(static_cast<out_value*>(out), out_values);
        const auto                          handle = [handler, user](const catenae::packet& p, std::size_t frame) {
            handler(user, p.words.data(), frame);
        };
        *written = E::play(*c, st->chain, *ws, in_view, out_view, src, ticks, handle, controls...) * out_ch;
        st->late += src.late;
        return CATENAE_C_OK;
    }

    /// One packet translated where it is MIDI 1.0's channel voice, stamped at `ticks` and pushed; a
    /// packet the queue has no room for is dropped and counted. The row's one translation holds one
    /// group's state, so its MIDI 1.0 packets are of one group; what the translation holds or does
    /// not pass (a type 2 packet that is no channel voice message) is queued nowhere.
    template <std::size_t Capacity, typename S>
    void stamp_and_push(S& st, const catenae::packet& p, std::uint32_t ticks) noexcept {
        const catenae::frame_clock clock{st.clock};
        catenae::translator{}.feed(st.translator, p, [&st, &clock, ticks](const catenae::packet& q) {
            static_cast<void>(catenae::midi_queue<Capacity>{}.push(
                st.queue, catenae::stamped{q, clock.stamp(st.clock_state, ticks)}));
        });
    }

    /// The producer's: each byte parsed, each packet translated, stamped at `ticks` and pushed.
    template <typename E, std::size_t Capacity>
    catenae_c_status played_feed(const void* configuration_p, std::size_t configuration_size, void* state_p,
                                 std::size_t state_size, const std::uint8_t* bytes, std::size_t count,
                                 std::uint32_t ticks) noexcept {
        const typename E::type*       c  = nullptr;
        played_state_of<E, Capacity>* st = nullptr;
        const catenae_c_status r = catenae_c_detail::played_storage<E, Capacity>(configuration_p, configuration_size,
                                                                                 state_p, state_size, c, st);
        if (r != CATENAE_C_OK) {
            return r;
        }
        if (bytes == nullptr && count != 0) {
            return CATENAE_C_NULL;
        }
        for (std::size_t i = 0; i < count; ++i) {
            catenae::byte_parser{}.feed(st->parser, bytes[i], [st, ticks](const catenae::packet& p) {
                catenae_c_detail::stamp_and_push<Capacity>(*st, p, ticks);
            });
        }
        return CATENAE_C_OK;
    }

    /// The producer's: a packet's four words, translated, stamped at `ticks` and pushed.
    template <typename E, std::size_t Capacity>
    catenae_c_status played_push(const void* configuration_p, std::size_t configuration_size, void* state_p,
                                 std::size_t state_size, const std::uint32_t* words, std::uint32_t ticks) noexcept {
        const typename E::type*       c  = nullptr;
        played_state_of<E, Capacity>* st = nullptr;
        const catenae_c_status r = catenae_c_detail::played_storage<E, Capacity>(configuration_p, configuration_size,
                                                                                 state_p, state_size, c, st);
        if (r != CATENAE_C_OK) {
            return r;
        }
        if (words == nullptr) {
            return CATENAE_C_NULL;
        }
        catenae_c_detail::stamp_and_push<Capacity>(*st, catenae::packet{{words[0], words[1], words[2], words[3]}},
                                                   ticks);
        return CATENAE_C_OK;
    }

    /// The queue's count of packets dropped, which either thread may read, or of packets applied
    /// late, a plain word the audio thread writes and reads.
    template <typename E, std::size_t Capacity, bool Late>
    catenae_c_status played_count(void* state_p, std::size_t state_size, std::uint32_t* count) noexcept {
        played_state_of<E, Capacity>* st = nullptr;
        const catenae_c_status        r  = catenae_c_detail::storage(state_p, state_size, st);
        if (r != CATENAE_C_OK) {
            return r;
        }
        if (count == nullptr) {
            return CATENAE_C_NULL;
        }
        *count = Late ? st->late : catenae::midi_queue<Capacity>{}.dropped(st->queue);
        return CATENAE_C_OK;
    }

    /// Whether a played entry's types and sizes are its manifest row's.
    template <typename E, typename In, std::size_t InValues, typename Out, std::size_t OutValues, std::size_t Ccap,
              std::size_t Calign, std::size_t Scap, std::size_t Salign, std::size_t Wcap, std::size_t Walign,
              std::size_t Capacity>
    constexpr bool played_row() noexcept {
        using T = typename E::type;
        using S = played_state_of<E, Capacity>;
        static_assert(std::is_same<c_value_t<typename T::input_port::value_type>, In>::value
                          && std::is_same<c_value_t<typename T::output_port::value_type>, Out>::value,
                      "catenae_c: a played chain's types are its manifest row's");
        static_assert(T::input_port::values_per_frame == InValues && T::output_port::values_per_frame == OutValues,
                      "catenae_c: a played chain's values a frame are its manifest row's");
        static_assert(sizeof(T) <= Ccap && alignof(T) <= Calign,
                      "catenae_c: a configuration fits its manifest capacity and alignment");
        static_assert(sizeof(S) <= Scap && alignof(S) <= Salign,
                      "catenae_c: a played state fits its manifest capacity and alignment");
        static_assert(sizeof(catenae::workspace_of<T>) <= Wcap && alignof(catenae::workspace_of<T>) <= Walign,
                      "catenae_c: a workspace fits its manifest capacity and alignment");
        return true;
    }

} // namespace catenae_c_detail


/// The functions of one chain row, and the checks that its entry is the row's.
#define CATENAE_C_DEFINE_CHAIN(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap, walign,     \
                               share)                                                                                  \
    static_assert(catenae_c_detail::chain_row<catenae_c_types::name, in_type, in_vpf, out_type, out_vpf, ccap, calign, \
                                              scap, salign, wcap, walign>(),                                           \
                  #name);                                                                                              \
    static_assert(std::is_same<catenae::workspace_of<catenae_c_types::name::type>,                                     \
                               catenae::workspace_of<catenae_c_types::share::type>>::value,                            \
                  "catenae_c: " #name " shares a workspace only with an entry of its workspace type");                 \
    void CATENAE_C_CAT(CATENAE_C_PREFIX, name##_layout)(catenae_c_layout * layout) {                                   \
        catenae_c_detail::chain_layout<catenae_c_types::name>(layout);                                                 \
    }                                                                                                                  \
    catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_configuration_copy)(void* dst, size_t dst_size) {          \
        return catenae_c_detail::configuration_copy<catenae_c_types::name>(dst, dst_size);                             \
    }                                                                                                                  \
    catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_init)(                                                     \
        const void* configuration, size_t configuration_size, void* state, size_t state_size) {                        \
        return catenae_c_detail::chain_init<catenae_c_types::name>(configuration, configuration_size, state,           \
                                                                   state_size);                                        \
    }                                                                                                                  \
    catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_outputs_for)(                                              \
        const void* configuration, size_t configuration_size, const void* state, size_t state_size, size_t frames,     \
        size_t* outputs) {                                                                                             \
        return catenae_c_detail::outputs_for<catenae_c_types::name>(configuration, configuration_size, state,          \
                                                                    state_size, frames, outputs);                      \
    }                                                                                                                  \
    catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_process)(                                                  \
        const void* configuration, size_t configuration_size, void* state, size_t state_size, void* workspace,         \
        size_t workspace_size, const in_type* in, size_t in_values, out_type* out, size_t out_values,                  \
        size_t* written) {                                                                                             \
        return catenae_c_detail::process<catenae_c_types::name>(configuration, configuration_size, state, state_size,  \
                                                                workspace, workspace_size, in, in_values, out,         \
                                                                out_values, written);                                  \
    }

/// The functions of one row of a chain with controls: an X row's, its process taking the controls.
#define CATENAE_C_DEFINE_CONTROLLED(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap,        \
                                    walign, share, controls, control_args)                                             \
    static_assert(catenae_c_detail::chain_row<catenae_c_types::name, in_type, in_vpf, out_type, out_vpf, ccap, calign, \
                                              scap, salign, wcap, walign>(),                                           \
                  #name);                                                                                              \
    static_assert(std::is_same<catenae::workspace_of<catenae_c_types::name::type>,                                     \
                               catenae::workspace_of<catenae_c_types::share::type>>::value,                            \
                  "catenae_c: " #name " shares a workspace only with an entry of its workspace type");                 \
    void CATENAE_C_CAT(CATENAE_C_PREFIX, name##_layout)(catenae_c_layout * layout) {                                   \
        catenae_c_detail::chain_layout<catenae_c_types::name>(layout);                                                 \
    }                                                                                                                  \
    catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_configuration_copy)(void* dst, size_t dst_size) {          \
        return catenae_c_detail::configuration_copy<catenae_c_types::name>(dst, dst_size);                             \
    }                                                                                                                  \
    catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_init)(                                                     \
        const void* configuration, size_t configuration_size, void* state, size_t state_size) {                        \
        return catenae_c_detail::chain_init<catenae_c_types::name>(configuration, configuration_size, state,           \
                                                                   state_size);                                        \
    }                                                                                                                  \
    catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_outputs_for)(                                              \
        const void* configuration, size_t configuration_size, const void* state, size_t state_size, size_t frames,     \
        size_t* outputs) {                                                                                             \
        return catenae_c_detail::outputs_for<catenae_c_types::name>(configuration, configuration_size, state,          \
                                                                    state_size, frames, outputs);                      \
    }                                                                                                                  \
    catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_process)(                                                  \
        const void* configuration, size_t configuration_size, void* state, size_t state_size, void* workspace,         \
        size_t workspace_size, const in_type* in, size_t in_values, out_type* out, size_t out_values, size_t* written, \
        CATENAE_C_UNWRAP controls) {                                                                                   \
        return catenae_c_detail::process_controlled<catenae_c_types::name>(                                            \
            configuration, configuration_size, state, state_size, workspace, workspace_size, in, in_values, out,       \
            out_values, written, CATENAE_C_UNWRAP control_args);                                                       \
    }

/// The functions of one row of a chain whose stage takes a key: an X row's, its process taking the
/// key and then each control.
#define CATENAE_C_DEFINE_KEYED(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap, walign,     \
                               share, key_type, key_vpf, inputs, input_args)                                           \
    static_assert(catenae_c_detail::chain_row<catenae_c_types::name, in_type, in_vpf, out_type, out_vpf, ccap, calign, \
                                              scap, salign, wcap, walign>(),                                           \
                  #name);                                                                                              \
    static_assert(catenae_c_detail::key_row<catenae_c_types::name, key_type, key_vpf>(), #name);                       \
    static_assert(std::is_same<catenae::workspace_of<catenae_c_types::name::type>,                                     \
                               catenae::workspace_of<catenae_c_types::share::type>>::value,                            \
                  "catenae_c: " #name " shares a workspace only with an entry of its workspace type");                 \
    void CATENAE_C_CAT(CATENAE_C_PREFIX, name##_layout)(catenae_c_layout * layout) {                                   \
        catenae_c_detail::chain_layout<catenae_c_types::name>(layout);                                                 \
    }                                                                                                                  \
    catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_configuration_copy)(void* dst, size_t dst_size) {          \
        return catenae_c_detail::configuration_copy<catenae_c_types::name>(dst, dst_size);                             \
    }                                                                                                                  \
    catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_init)(                                                     \
        const void* configuration, size_t configuration_size, void* state, size_t state_size) {                        \
        return catenae_c_detail::chain_init<catenae_c_types::name>(configuration, configuration_size, state,           \
                                                                   state_size);                                        \
    }                                                                                                                  \
    catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_outputs_for)(                                              \
        const void* configuration, size_t configuration_size, const void* state, size_t state_size, size_t frames,     \
        size_t* outputs) {                                                                                             \
        return catenae_c_detail::outputs_for<catenae_c_types::name>(configuration, configuration_size, state,          \
                                                                    state_size, frames, outputs);                      \
    }                                                                                                                  \
    catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_process)(                                                  \
        const void* configuration, size_t configuration_size, void* state, size_t state_size, void* workspace,         \
        size_t workspace_size, const in_type* in, size_t in_values, out_type* out, size_t out_values, size_t* written, \
        CATENAE_C_UNWRAP inputs) {                                                                                     \
        return catenae_c_detail::process_keyed<catenae_c_types::name, key_vpf>(                                        \
            configuration, configuration_size, state, state_size, workspace, workspace_size, in, in_values, out,       \
            out_values, written, CATENAE_C_UNWRAP input_args);                                                         \
    }

/// The functions of one row of a chain that holds a backing: an X row's, its init taking each
/// backing, and the backings' sizes.
#define CATENAE_C_DEFINE_BACKED(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap, walign,    \
                                share, backings, backing_args)                                                         \
    static_assert(catenae_c_detail::chain_row<catenae_c_types::name, in_type, in_vpf, out_type, out_vpf, ccap, calign, \
                                              scap, salign, wcap, walign>(),                                           \
                  #name);                                                                                              \
    static_assert(std::is_same<catenae::workspace_of<catenae_c_types::name::type>,                                     \
                               catenae::workspace_of<catenae_c_types::share::type>>::value,                            \
                  "catenae_c: " #name " shares a workspace only with an entry of its workspace type");                 \
    void CATENAE_C_CAT(CATENAE_C_PREFIX, name##_layout)(catenae_c_layout * layout) {                                   \
        catenae_c_detail::chain_layout<catenae_c_types::name>(layout);                                                 \
    }                                                                                                                  \
    catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_configuration_copy)(void* dst, size_t dst_size) {          \
        return catenae_c_detail::configuration_copy<catenae_c_types::name>(dst, dst_size);                             \
    }                                                                                                                  \
    catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_init)(const void* configuration,                           \
                                                                  size_t configuration_size, void* state,              \
                                                                  size_t state_size, CATENAE_C_UNWRAP backings) {      \
        return catenae_c_detail::init_backed<catenae_c_types::name>(configuration, configuration_size, state,          \
                                                                    state_size, CATENAE_C_UNWRAP backing_args);        \
    }                                                                                                                  \
    catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_outputs_for)(                                              \
        const void* configuration, size_t configuration_size, const void* state, size_t state_size, size_t frames,     \
        size_t* outputs) {                                                                                             \
        return catenae_c_detail::outputs_for<catenae_c_types::name>(configuration, configuration_size, state,          \
                                                                    state_size, frames, outputs);                      \
    }                                                                                                                  \
    catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_process)(                                                  \
        const void* configuration, size_t configuration_size, void* state, size_t state_size, void* workspace,         \
        size_t workspace_size, const in_type* in, size_t in_values, out_type* out, size_t out_values,                  \
        size_t* written) {                                                                                             \
        return catenae_c_detail::process<catenae_c_types::name>(configuration, configuration_size, state, state_size,  \
                                                                workspace, workspace_size, in, in_values, out,         \
                                                                out_values, written);                                  \
    }                                                                                                                  \
    catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_backing_sizes)(                                            \
        const void* configuration, size_t configuration_size, size_t* sizes, size_t count) {                           \
        return catenae_c_detail::backing_sizes<catenae_c_types::name>(configuration, configuration_size, sizes,        \
                                                                      count);                                          \
    }

/// The functions of one row of a chain that holds a backing and whose stage takes a control: a B
/// row's init and backings' sizes, and a K row's process.
#define CATENAE_C_DEFINE_BACKED_CONTROLLED(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap, \
                                           walign, share, backings, backing_args, controls, control_args)              \
    static_assert(catenae_c_detail::chain_row<catenae_c_types::name, in_type, in_vpf, out_type, out_vpf, ccap, calign, \
                                              scap, salign, wcap, walign>(),                                           \
                  #name);                                                                                              \
    static_assert(std::is_same<catenae::workspace_of<catenae_c_types::name::type>,                                     \
                               catenae::workspace_of<catenae_c_types::share::type>>::value,                            \
                  "catenae_c: " #name " shares a workspace only with an entry of its workspace type");                 \
    void CATENAE_C_CAT(CATENAE_C_PREFIX, name##_layout)(catenae_c_layout * layout) {                                   \
        catenae_c_detail::chain_layout<catenae_c_types::name>(layout);                                                 \
    }                                                                                                                  \
    catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_configuration_copy)(void* dst, size_t dst_size) {          \
        return catenae_c_detail::configuration_copy<catenae_c_types::name>(dst, dst_size);                             \
    }                                                                                                                  \
    catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_init)(const void* configuration,                           \
                                                                  size_t configuration_size, void* state,              \
                                                                  size_t state_size, CATENAE_C_UNWRAP backings) {      \
        return catenae_c_detail::init_backed<catenae_c_types::name>(configuration, configuration_size, state,          \
                                                                    state_size, CATENAE_C_UNWRAP backing_args);        \
    }                                                                                                                  \
    catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_outputs_for)(                                              \
        const void* configuration, size_t configuration_size, const void* state, size_t state_size, size_t frames,     \
        size_t* outputs) {                                                                                             \
        return catenae_c_detail::outputs_for<catenae_c_types::name>(configuration, configuration_size, state,          \
                                                                    state_size, frames, outputs);                      \
    }                                                                                                                  \
    catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_process)(                                                  \
        const void* configuration, size_t configuration_size, void* state, size_t state_size, void* workspace,         \
        size_t workspace_size, const in_type* in, size_t in_values, out_type* out, size_t out_values, size_t* written, \
        CATENAE_C_UNWRAP controls) {                                                                                   \
        return catenae_c_detail::process_controlled<catenae_c_types::name>(                                            \
            configuration, configuration_size, state, state_size, workspace, workspace_size, in, in_values, out,       \
            out_values, written, CATENAE_C_UNWRAP control_args);                                                       \
    }                                                                                                                  \
    catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_backing_sizes)(                                            \
        const void* configuration, size_t configuration_size, size_t* sizes, size_t count) {                           \
        return catenae_c_detail::backing_sizes<catenae_c_types::name>(configuration, configuration_size, sizes,        \
                                                                      count);                                          \
    }

/// The functions of one row of a chain played from a MIDI queue: an X row's, its init taking the
/// frame clock's spec and its process `play`, and the producer's feed and push, the queue's
/// dropped count and the late count.
#define CATENAE_C_DEFINE_PLAYED(name, in_type, in_vpf, out_type, out_vpf, ccap, calign, scap, salign, wcap, walign,    \
                                share, capacity, controls, control_args)                                               \
    static_assert(catenae_c_detail::played_row<catenae_c_types::name, in_type, in_vpf, out_type, out_vpf, ccap,        \
                                               calign, scap, salign, wcap, walign, capacity>(),                        \
                  #name);                                                                                              \
    static_assert(std::is_same<catenae::workspace_of<catenae_c_types::name::type>,                                     \
                               catenae::workspace_of<catenae_c_types::share::type>>::value,                            \
                  "catenae_c: " #name " shares a workspace only with an entry of its workspace type");                 \
    void CATENAE_C_CAT(CATENAE_C_PREFIX, name##_layout)(catenae_c_layout * layout) {                                   \
        catenae_c_detail::played_layout<catenae_c_types::name, capacity>(layout);                                      \
    }                                                                                                                  \
    catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_configuration_copy)(void* dst, size_t dst_size) {          \
        return catenae_c_detail::configuration_copy<catenae_c_types::name>(dst, dst_size);                             \
    }                                                                                                                  \
    catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_init)(                                                     \
        const void* configuration, size_t configuration_size, void* state, size_t state_size,                          \
        uint32_t ticks_numerator, uint32_t ticks_denominator, uint32_t latency_frames) {                               \
        return catenae_c_detail::played_init<catenae_c_types::name, capacity>(                                         \
            configuration, configuration_size, state, state_size, ticks_numerator, ticks_denominator, latency_frames); \
    }                                                                                                                  \
    catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_outputs_for)(                                              \
        const void* configuration, size_t configuration_size, const void* state, size_t state_size, size_t frames,     \
        size_t* outputs) {                                                                                             \
        return catenae_c_detail::played_outputs_for<catenae_c_types::name, capacity>(                                  \
            configuration, configuration_size, state, state_size, frames, outputs);                                    \
    }                                                                                                                  \
    catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_process)(                                                  \
        const void* configuration, size_t configuration_size, void* state, size_t state_size, void* workspace,         \
        size_t workspace_size, const in_type* in, size_t in_values, out_type* out, size_t out_values, size_t* written, \
        uint32_t ticks, catenae_c_handler handler, void* user, CATENAE_C_UNWRAP controls) {                            \
        return catenae_c_detail::played_process<catenae_c_types::name, capacity>(                                      \
            configuration, configuration_size, state, state_size, workspace, workspace_size, in, in_values, out,       \
            out_values, written, ticks, handler, user, CATENAE_C_UNWRAP control_args);                                 \
    }                                                                                                                  \
    catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_feed)(                                                     \
        const void* configuration, size_t configuration_size, void* state, size_t state_size, const uint8_t* bytes,    \
        size_t count, uint32_t ticks) {                                                                                \
        return catenae_c_detail::played_feed<catenae_c_types::name, capacity>(configuration, configuration_size,       \
                                                                              state, state_size, bytes, count, ticks); \
    }                                                                                                                  \
    catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX,                                                                   \
                                   name##_push)(const void* configuration, size_t configuration_size, void* state,     \
                                                size_t state_size, const uint32_t words[4], uint32_t ticks) {          \
        return catenae_c_detail::played_push<catenae_c_types::name, capacity>(configuration, configuration_size,       \
                                                                              state, state_size, words, ticks);        \
    }                                                                                                                  \
    catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_dropped)(void* state, size_t state_size,                   \
                                                                     uint32_t* count) {                                \
        return catenae_c_detail::played_count<catenae_c_types::name, capacity, false>(state, state_size, count);       \
    }                                                                                                                  \
    catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_late)(void* state, size_t state_size, uint32_t* count) {   \
        return catenae_c_detail::played_count<catenae_c_types::name, capacity, true>(state, state_size, count);        \
    }

/// The functions of one junction row, and the checks that its entry is the row's.
#define CATENAE_C_DEFINE_JUNCTION(name, value_type, vpf, ccap, calign, scap, salign, rcap, ralign)                     \
    static_assert(catenae_c_detail::junction_row<catenae_c_types::name, value_type, vpf, ccap, calign, scap, salign,   \
                                                 rcap, ralign>(),                                                      \
                  #name);                                                                                              \
    void CATENAE_C_CAT(CATENAE_C_PREFIX, name##_layout)(catenae_c_layout * layout) {                                   \
        catenae_c_detail::junction_layout<catenae_c_types::name>(layout);                                              \
    }                                                                                                                  \
    catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_configuration_copy)(void* dst, size_t dst_size) {          \
        return catenae_c_detail::configuration_copy<catenae_c_types::name>(dst, dst_size);                             \
    }                                                                                                                  \
    catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_init)(                                                     \
        const void* configuration, size_t configuration_size, void* state, size_t state_size) {                        \
        return catenae_c_detail::chain_init<catenae_c_types::name>(configuration, configuration_size, state,           \
                                                                   state_size);                                        \
    }                                                                                                                  \
    catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_push)(                                                     \
        const void* configuration, size_t configuration_size, void* state, size_t state_size, const value_type* in,    \
        size_t in_values, size_t* accepted) {                                                                          \
        return catenae_c_detail::push<catenae_c_types::name>(configuration, configuration_size, state, state_size, in, \
                                                             in_values, accepted);                                     \
    }                                                                                                                  \
    catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX,                                                                   \
                                   name##_pull)(const void* configuration, size_t configuration_size, void* state,     \
                                                size_t state_size, value_type* out, size_t out_values, size_t* real) { \
        return catenae_c_detail::pull<catenae_c_types::name>(configuration, configuration_size, state, state_size,     \
                                                             out, out_values, real);                                   \
    }                                                                                                                  \
    catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_report)(                                                   \
        const void* configuration, size_t configuration_size, const void* state, size_t state_size, void* report,      \
        size_t report_size) {                                                                                          \
        return catenae_c_detail::report<catenae_c_types::name>(configuration, configuration_size, state, state_size,   \
                                                               report, report_size);                                   \
    }

/// A configuration made from numbers, in the caller's storage.
#define CATENAE_C_DEFINE_MAKER(name, maker, params, args)                                                              \
    catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_##maker)(void* configuration, size_t configuration_size,   \
                                                                     CATENAE_C_UNWRAP params) {                        \
        return catenae_c_detail::emplace(configuration, configuration_size,                                            \
                                         catenae_c_types::name::maker(CATENAE_C_UNWRAP args));                         \
    }

/// A table design: its storage's layout, and the configuration made over the caller's table.
#define CATENAE_C_DEFINE_DESIGN(name, maker, tcap, talign, wcap, walign, params, args)                                 \
    static_assert(catenae_c_types::name::maker##_layout().table_size <= (tcap)                                         \
                      && catenae_c_types::name::maker##_layout().table_align <= (talign)                               \
                      && catenae_c_types::name::maker##_layout().scratch_size <= (wcap)                                \
                      && catenae_c_types::name::maker##_layout().scratch_align <= (walign),                            \
                  "catenae_c: " #name "'s " #maker " table and scratch fit their manifest capacities");                \
    void CATENAE_C_CAT(CATENAE_C_PREFIX, name##_##maker##_layout)(catenae_c_design_layout * layout) {                  \
        if (layout != nullptr) {                                                                                       \
            *layout = catenae_c_types::name::maker##_layout();                                                         \
        }                                                                                                              \
    }                                                                                                                  \
    catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_##maker)(                                                  \
        void* table, size_t table_size, void* scratch, size_t scratch_size, void* configuration,                       \
        size_t configuration_size, CATENAE_C_UNWRAP params) {                                                          \
        const catenae_c_status checked = catenae_c_detail::design_storage(catenae_c_types::name::maker##_layout(),     \
                                                                          table, table_size, scratch, scratch_size);   \
        if (checked != CATENAE_C_OK) {                                                                                 \
            return checked;                                                                                            \
        }                                                                                                              \
        return catenae_c_detail::emplace(                                                                              \
            configuration, configuration_size,                                                                         \
            catenae_c_types::name::maker(table, table_size, scratch, scratch_size, CATENAE_C_UNWRAP args));            \
    }

/// A parameter, set between calls.
#define CATENAE_C_DEFINE_SETTER(name, parameter, value_type)                                                           \
    catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_set_##parameter)(                                          \
        void* configuration, size_t configuration_size, value_type value) {                                            \
        return catenae_c_detail::set<catenae_c_types::name, value_type, &catenae_c_types::name::set_##parameter>(      \
            configuration, configuration_size, value);                                                                 \
    }

/// A result read from the entry's state.
#define CATENAE_C_DEFINE_READER(name, reader, value_type, count)                                                       \
    catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_##reader)(                                                 \
        const void* configuration, size_t configuration_size, const void* state, size_t state_size, value_type* out,   \
        size_t out_count) {                                                                                            \
        return catenae_c_detail::read<catenae_c_types::name, value_type, count, &catenae_c_types::name::reader>(       \
            configuration, configuration_size, state, state_size, out, out_count);                                     \
    }

/// An event sent to the entry's state.
#define CATENAE_C_DEFINE_EVENT(name, event)                                                                            \
    catenae_c_status CATENAE_C_CAT(CATENAE_C_PREFIX, name##_##event)(                                                  \
        const void* configuration, size_t configuration_size, void* state, size_t state_size) {                        \
        return catenae_c_detail::send<catenae_c_types::name, &catenae_c_types::name::event>(                           \
            configuration, configuration_size, state, state_size);                                                     \
    }

/// Every row of a notebook's section.
#define CATENAE_C_DEFINE_SECTION(section)                                                                              \
    section(CATENAE_C_DEFINE_CHAIN, CATENAE_C_DEFINE_JUNCTION, CATENAE_C_DEFINE_MAKER, CATENAE_C_DEFINE_DESIGN,        \
            CATENAE_C_DEFINE_SETTER, CATENAE_C_DEFINE_READER, CATENAE_C_DEFINE_CONTROLLED, CATENAE_C_DEFINE_KEYED,     \
            CATENAE_C_DEFINE_BACKED, CATENAE_C_DEFINE_BACKED_CONTROLLED, CATENAE_C_DEFINE_PLAYED,                      \
            CATENAE_C_DEFINE_EVENT)

#endif // CATENAE_CAPI_CATENAE_C_DEFINITIONS_H

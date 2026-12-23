// Copyright 2026 Timothy Place
// Compare client spellings independently. None of the trial names is part of GRIN.
#include <cstdio>
#include <utility>

#include "grin/remote.h"
#include "grin/space.h"

namespace {
#if defined(TRIAL_ACCESS)
    enum class access : unsigned { read = 1, write = 2, observe = 4 };
    constexpr access operator|(access a, access b) noexcept {
        return static_cast<access>(static_cast<unsigned>(a) | static_cast<unsigned>(b));
    }
    template <std::size_t N>
    constexpr auto control(const char (&part)[N], access flags) noexcept {
        const auto has = [flags](access flag) { return (flags | flag) == flags; };
        return grin::leaf(part, "f", grin::operation::parameter, has(access::read), has(access::write),
                          has(access::observe));
    }
    constexpr auto voice = grin::group("synth", control("gain", access::read | access::write | access::observe));
    static_assert(!control("meter", access::read | access::observe).entries[0].writable);
#else
    constexpr auto voice = grin::group("synth", grin::leaf("gain", "f", grin::operation::parameter, true, true, true));
#endif
    constexpr grin::declared<voice> declared_voice{};
    constexpr auto&                 gain_node = voice.entries[0];
    static_assert(gain_node.readable && gain_node.writable && gain_node.observable);

#if defined(TRIAL_PATH)
    // Expand into an exact-size array suitable for method's C++17 reference argument.
    template <auto& Table, std::size_t Slot, class Sequence>
    struct writer;
    template <auto& Table, std::size_t Slot, std::size_t... I>
    struct writer<Table, Slot, std::index_sequence<I...>> {
        static_assert(Table.valid());
        static constexpr auto& entry = Table.entries[Slot];
        static_assert(entry.role == grin::operation::parameter && entry.writable && entry.used == 1
                      && entry.tags[0] == 'f');
        static constexpr grin::byte path[] = {entry.address.data[I]..., 0};
        using type                         = grin::method<path, float>;
    };
    template <auto& Table, std::size_t Slot>
    using fader = typename writer<Table, Slot, std::make_index_sequence<Table.entries[Slot].address.used>>::type;
    using gain  = fader<voice, 0>;
#else
    constexpr grin::byte gain_path[] = "/synth/gain";
    using gain                       = grin::method<gain_path, float>;
#endif
    constexpr grin::parameter spec{declared_voice.nodes[0].path, grin::unit::linear, 0.F, 1.F, 1.F,
                                   grin::range_policy::reject,   gain_node.writable};
    static_assert(grin::equal(gain::path, spec.path));

#if defined(TRIAL_INTENT)
    // Optional application vocabulary. Set requires a value. Get and watch take none.
    struct request {
        grin::intent kind;
        float        value;
    };
    constexpr request get() noexcept {
        return {grin::intent::get, 0.F};
    }
    constexpr request set(float value) noexcept {
        return {grin::intent::set, value};
    }
    constexpr request watch() noexcept {
        return {grin::intent::watch, 0.F};
    }
#endif

    bool emit(grin::bytes packet) {
        return std::fwrite(packet.data, 1, packet.size, stdout) == packet.size;
    }
} // namespace

int main() {
    grin::byte          wire[64]{};
    grin::bytes         packet{};
    const grin::storage dest{wire, sizeof wire};
    if (!gain::write(dest, packet, 0.5F) || !emit(packet)) {
        return 1;
    }
    grin::remote<3> controller{{7, 1}};
    grin::ticket    sent{};
#if defined(TRIAL_INTENT)
    const auto submit = [&](request operation) {
        return controller.submit(operation.kind, spec, operation.value, 1, 9, dest, packet, sent) == grin::outcome::ok
               && emit(packet);
    };
    if (!submit(get()) || !submit(set(0.5F)) || !submit(watch())) {
#else
    const auto submit = [&](grin::intent kind, float value) {
        return controller.submit(kind, spec, value, 1, 9, dest, packet, sent) == grin::outcome::ok && emit(packet);
    };
    if (!submit(grin::intent::get, 0.F) || !submit(grin::intent::set, 0.5F) || !submit(grin::intent::watch, 0.F)) {
#endif
        return 2;
    }
    return sent.id == 3 && !std::fflush(stdout) ? 0 : 3;
}

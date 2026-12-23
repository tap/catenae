// Copyright 2026 Timothy Place
#include "grin/space.h"
namespace {
    using namespace grin;
    constexpr auto editable = access::read | access::write | access::observe;
    constexpr auto gain     = leaf("gain", "f", operation::parameter, editable);
    constexpr auto reset    = leaf("reset", "", operation::invoke, access::write);
    constexpr auto meter    = leaf("peak", "f", operation::observation, access::read | access::observe);
    constexpr bool permissions() {
        for (unsigned mask = 0; mask < 256; ++mask) {
            const auto flags   = static_cast<access>(mask);
            const auto param   = leaf("gain", "f", operation::parameter, flags);
            const auto invoke  = leaf("reset", "", operation::invoke, flags);
            const auto observe = leaf("peak", "f", operation::observation, flags);
            if (param.valid() != (mask > 0 && mask < 8) || invoke.valid() != (mask == 2)
                || observe.valid() != (mask == 1 || mask == 4 || mask == 5)) {
                return false;
            }
            if (mask > 0 && mask < 8) {
                const auto& n = param.entries[0];
                if (n.readable != ((mask & 1U) != 0) || n.writable != ((mask & 2U) != 0)
                    || n.observable != ((mask & 4U) != 0)) {
                    return false;
                }
            }
        }
        return true;
    }
    static_assert((access::read | access::read) == access::read);
    constexpr auto legacy = leaf("gain", "f", operation::parameter, true, true, true);
    static_assert(legacy.valid() && legacy.entries[0].observable && legacy.entries[0].writable
                  && legacy.entries[0].readable);
    constexpr auto           rack = indexed<16>("channel", 1, compose(gain, reset, group("meters", meter)));
    constexpr declared<rack> published{};
    constexpr byte           peak[] = "/channel/16/meters/peak";
    static_assert(published.count == 48 && equal(published.nodes[47].path, {peak, sizeof(peak) - 1}));
    static_assert(compose().valid() && group("empty").valid());
    constexpr auto bad_space = compose(gain, gain);
    static_assert(!bad_space.valid());
    static_assert(!group("a/b", gain).valid());
    static_assert(!indexed<2>("x", 0xffffffffU, gain).valid());
    static_assert(!leaf("reset", "", operation::invoke, true, true, false).valid());
    constexpr char missing_nul[] = {'f', 'i'};
    constexpr auto truncated     = leaf("gain", missing_nul, operation::parameter, true, true, true);
    static_assert(!truncated.complete && !truncated.valid());
    static_assert(!group("synth", truncated).valid());
    constexpr auto incomplete = group("a/b", compose());
    static_assert(!incomplete.complete && incomplete.count == 0);
    constexpr auto panel =
        group("panel", gain, reset, meter, leaf("pair", "i[fFfF]", operation::invoke, access::write));
    using fader           = writer_for<panel, 0>;
    using clear           = writer_for<panel, 1>;
    using pair_writer     = writer_for<panel, 3>;
    using channel         = writer_for<rack, 45>;
    constexpr byte last[] = "/channel/16/gain";
    static_assert(equal(channel::path, {last, sizeof last - 1}));
    static_assert(fader::describe().role == operation::parameter && clear::describe().role == operation::invoke);
    static_assert(pair_writer::describe().signature.size == 7 && fader::size == 20 && clear::size == 20);
    constexpr byte address[] = "/panel/pair";
    using row                = std::tuple<float, bool>;
    using pairs              = std::array<row, 2>;
    using explicit_writer    = method<address, std::int32_t, pairs>;
    static_assert(pair_writer::size == explicit_writer::size && pair_writer::size == 36);
    bool exercise_writers() {
        byte        left[pair_writer::size]{}, right[explicit_writer::size]{};
        bytes       a{}, b{};
        const pairs values{row{1.F, true}, row{0.5F, false}};
        if (!pair_writer::write({left, sizeof left}, a, std::int32_t{17}, values)
            || !explicit_writer::write({right, sizeof right}, b, std::int32_t{17}, values) || a.size != sizeof left
            || !equal(a, b)) {
            return false;
        }
        if (pair_writer::write({left, sizeof left - 1}, a, std::int32_t{23}, values) || !equal(a, b)) {
            return false;
        }
        return clear::write({left, sizeof left}, a) && a.size == clear::size
               && channel::write({right, sizeof right}, b, 0.5F) && b.size == channel::size;
    }
#ifdef GRIN_READ_ONLY
    static_assert(writer_for<panel, 2>::size > 0);
#endif
#ifdef GRIN_BAD_SLOT
    static_assert(writer_for<panel, 4>::size > 0);
#endif
#ifdef GRIN_DYNAMIC_TAG
    constexpr auto text_input = leaf("label", "s", operation::parameter, access::write);
    static_assert(writer_for<text_input, 0>::size > 0);
#endif
#ifdef GRIN_WRONG_TYPE
    int wrong_type() {
        byte  data[fader::size]{};
        bytes packet{};
        return fader::write({data, sizeof data}, packet, std::int32_t{1}) ? 0 : 1;
    }
#endif
#ifdef GRIN_NEGATIVE
    constexpr auto              invalid = compose(gain, gain);
    constexpr declared<invalid> duplicate{};
#endif
} // namespace
int main() {
    if (!permissions() || !exercise_writers()) {
        return 9;
    }
    registry<2> live{};
    const auto  rogue = leaf("gain", "f", static_cast<operation>(255), true, true, false);
    if (rogue.valid() || live.publish(rogue.entries.data(), 1)) {
        return 6;
    }
    registry<2>::lease previous{}, current{};
    if (live.acquire(previous) || !live.publish(gain) || !live.acquire(previous)) {
        return 1;
    }
    auto partial     = gain;
    partial.complete = false;
    if (live.publish(truncated) || live.publish(truncated.entries.data(), 1) || live.publish(partial)
        || live.publish(incomplete) || live.publish(rack) || live.publish(bad_space)
        || live.generation() != previous.generation()) {
        return 7;
    }
    if (!live.publish(reset.entries.data(), 1) || !live.acquire(current)
        || previous.generation() == live.generation()) {
        return 2;
    }
    if (!previous.at(0) || !previous.at(0)->observable || !current.at(0) || current.at(0)->observable
        || live.publish(nullptr, 0)) {
        return 3;
    }
    previous.release();
    const auto bad = compose(meter, meter);
    if (live.publish(bad.entries.data(), 2) || live.generation() != current.generation()) {
        return 4;
    }
    if (!live.publish(nullptr, 0) || current.at(1) || current.size() != 1) {
        return 5;
    }
    current.release();
    if (!live.publish(compose()) || live.generation() != 4) {
        return 8;
    }
    return 0;
}

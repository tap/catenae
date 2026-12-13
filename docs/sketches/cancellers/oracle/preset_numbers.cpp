// Copyright 2026 Timothy Place

// Throwaway evidence for docs/design/cancellers.md, section 12.7: the numbers the two echo presets
// make at a hop of 256, catenae's canceller and suppressor designs beside MuTap's aec_chain_preset at
// c6ce7a7, at 48 and 16 kHz in float and double, each field that a preset rescales from its
// calibration hop. catenae's designers work in the stage's type and MuTap's preset in double, its
// result cast. Built and run by preset_numbers.sh.

#include <cstddef>
#include <cstdio>
#include <type_traits>

#include "catenae/canceller_design.h"
#include "catenae/residual_suppressor_design.h"

#define private public
#include "mutap/postfilter.h"
#undef private

namespace {

    const char* same(bool b) {
        return b ? "" : "  <- differs";
    }


    template <typename S>
    void show(double fs, std::size_t taps) {
        const auto c = catenae::canceller_design<S, 1, 1, 256>::from_spec(
            catenae::canceller_spec<S, 1, 1>::echo(static_cast<S>(fs)));
        const auto s = catenae::residual_suppressor_design<S, 256>::from_spec(
            catenae::residual_suppressor_spec<S>::echo(static_cast<S>(fs), 256));
        if (!c.has_value() || !s.has_value()) {
            std::printf("a design refused at %.0f Hz\n", fs);
            return;
        }
        const auto  m  = tap::mu::aec_chain_preset<S>(256, taps / 256, fs);
        const auto& cn = c->numbers();
        const auto& sn = s->numbers();
        const char* f  = std::is_same<S, float>::value ? "float" : "double";
        std::printf("%s at %.0f Hz, catenae / MuTap:\n", f, fs);
        std::printf("  noise_smoothing   %a / %a%s\n", static_cast<double>(cn.noise_smoothing),
                    static_cast<double>(m.canceller.noise_smoothing),
                    same(cn.noise_smoothing == m.canceller.noise_smoothing));
        std::printf("  rescue_hold       %lu / %lu%s\n", static_cast<unsigned long>(cn.rescue_hold),
                    static_cast<unsigned long>(m.rescue_hold_blocks), same(cn.rescue_hold == m.rescue_hold_blocks));
        std::printf("  rescue_cooldown   %lu / %lu%s\n", static_cast<unsigned long>(cn.rescue_cooldown),
                    static_cast<unsigned long>(m.rescue_cooldown_blocks),
                    same(cn.rescue_cooldown == m.rescue_cooldown_blocks));
        std::printf("  shadow_hold       %lu / %lu%s\n", static_cast<unsigned long>(cn.shadow_hold),
                    static_cast<unsigned long>(m.shadow_hold_blocks), same(cn.shadow_hold == m.shadow_hold_blocks));
        if (std::is_same<S, float>::value) {
            std::printf("  narrowband_hold   %lu / %lu%s\n", static_cast<unsigned long>(cn.narrowband_hold),
                        static_cast<unsigned long>(m.canceller.narrowband_hold_blocks),
                        same(cn.narrowband_hold == m.canceller.narrowband_hold_blocks));
        }
        std::printf("  leakage_smoothing %a / %a%s\n", static_cast<double>(sn.leakage_smoothing),
                    static_cast<double>(m.postfilter.leakage_smoothing),
                    same(sn.leakage_smoothing == m.postfilter.leakage_smoothing));
        std::printf("  gain_attack       %a / %a%s\n", static_cast<double>(sn.gain_attack),
                    static_cast<double>(m.postfilter.gain_attack), same(sn.gain_attack == m.postfilter.gain_attack));
        std::printf("  gain_release      %a / %a%s\n", static_cast<double>(sn.gain_release),
                    static_cast<double>(m.postfilter.gain_release), same(sn.gain_release == m.postfilter.gain_release));
        std::printf("  floor_smoothing   %a / %a%s\n", static_cast<double>(sn.floor_smoothing),
                    static_cast<double>(m.postfilter.floor_smoothing),
                    same(sn.floor_smoothing == m.postfilter.floor_smoothing));
        std::printf("  floor_window      %lu / %lu%s\n", static_cast<unsigned long>(sn.floor_window),
                    static_cast<unsigned long>(m.postfilter.floor_window),
                    same(sn.floor_window == m.postfilter.floor_window));
    }

} // namespace


int main() {
    // MuTap's setup_48k() and setup_16k(): a hop of 256 and taps of 2048 and 1024.
    show<float>(48000.0, 2048);
    show<double>(48000.0, 2048);
    show<float>(16000.0, 1024);
    show<double>(16000.0, 1024);
    const float  ratio_f = (256.0F / 16000.0F) / (256.0F / 48000.0F);
    const double ratio_d = (256.0 / 16000.0) / (256.0 / 48000.0);
    std::printf("the ratio of a hop at 16 kHz to the calibration hop: %a in float, %a in double\n",
                static_cast<double>(ratio_f), ratio_d);
    return 0;
}

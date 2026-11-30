// Copyright 2026 Timothy Place and the catenae contributors
//
// The table generator for bridge (PLAN.md 3.3, 12): writes include/catenae/bridge_tables.h, the
// eight designs of bridge's four profiles in its two directions, as constants.
//
// Each design is SampleRateTap's design_prototype (bridge/include/tap/sr/bridge/design.h at
// 4496888): DspTap's Kaiser-windowed sinc (include/tap/dsp/kaiser.h at 4b30a02, its
// design_prototype over bessel_i0, kaiser_beta and sinc; Kaiser 1974, J. O. Smith's band-limited
// interpolation), L T taps at the L-times rate, the cutoff midway between the profile's passband
// edge and the output's Nyquist frequency over the input rate, then each of the L polyphase
// branches multiplied by the reciprocal of its sum. The header holds the low half of the branches,
// ceil(L / 2) rows of T taps each, tap-reversed, as SampleRateTap's phase table stores them: phase
// p of the upper half is row L - 1 - p read backward. NOTICE.md records the sources.
//
// The pins (the passband edges, the stopbands, the taps per phase) are the library's
// (catenae/detail/bridge_pins.h). The values carry glibc's sine; the header was written on the
// hosted Linux build, and CTest compares what this writes with what is committed.
//
//   catenae_tablegen_bridge include/catenae/bridge_tables.h
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "catenae/detail/bridge_pins.h"

namespace {

    constexpr double      k_pi           = 3.141592653589793; // std::numbers::pi
    constexpr std::size_t k_column_limit = 120;

    // DspTap's kaiser.h at 4b30a02: the window's Bessel function, its parameter and the sinc.
    double bessel_i0(double x) {
        const double half_x = 0.5 * x;
        double       term   = 1.0;
        double       sum    = 1.0;
        for (int k = 1; k < 1000; ++k) {
            const double r = half_x / static_cast<double>(k);
            term *= r * r;
            sum += term;
            if (term < 1e-21 * sum) {
                break;
            }
        }
        return sum;
    }

    double kaiser_beta(double atten_db) {
        if (atten_db > 50.0) {
            return 0.1102 * (atten_db - 8.7);
        }
        if (atten_db > 21.0) {
            return 0.5842 * std::pow(atten_db - 21.0, 0.4) + 0.07886 * (atten_db - 21.0);
        }
        return 0.0;
    }

    double sinc(double x) {
        if (std::abs(x) < 1e-12) {
            return 1.0;
        }
        const double px = k_pi * x;
        return std::sin(px) / px;
    }

    /// DspTap's design_prototype: the windowed sinc at num_phases times the rate, scaled to sum to
    /// num_phases; the window's second half its first half's values.
    void design_prototype(std::vector<double>& h, std::size_t num_phases, double cutoff_norm, double beta) {
        const std::size_t n       = h.size();
        const double      center  = 0.5 * static_cast<double>(n - 1);
        const double      i0_beta = bessel_i0(beta);
        double            sum     = 0.0;
        for (std::size_t i = 0; i < n; ++i) {
            const std::size_t mirror = n - 1 - i;
            if (mirror < i) {
                h[i] = h[mirror];
                continue;
            }
            const double u = (static_cast<double>(i) - center) / center;
            h[i]           = bessel_i0(beta * std::sqrt(std::max(0.0, 1.0 - u * u)));
        }
        for (std::size_t i = 0; i < n; ++i) {
            const double t = (static_cast<double>(i) - center) / static_cast<double>(num_phases);
            const double w = h[i] / i0_beta;
            h[i]           = cutoff_norm * sinc(cutoff_norm * t) * w;
            sum += h[i];
        }
        const double gain = static_cast<double>(num_phases) / sum;
        for (double& v : h) {
            v *= gain;
        }
    }

    /// One design: a direction and a profile's numbers.
    struct key {
        std::size_t   up;             ///< L
        std::size_t   down;           ///< M
        std::size_t   taps;           ///< T, taps per phase
        unsigned      attenuation_db; ///< A
        std::uint32_t passband_hz;    ///< the passband edge
        const char*   why;            ///< the comment above it
    };

    /// SampleRateTap's design_prototype<D, 0> and the phase table's stored half: ceil(L / 2) rows of
    /// T taps, row p holding branch p tap-reversed.
    std::vector<double> stored_rows(const key& k) {
        const bool          up      = k.up > k.down;
        const double        in_hz   = up ? 44100.0 : 48000.0;
        const double        stop_hz = up ? 24000.0 : 22050.0;
        const double        cutoff  = (static_cast<double>(k.passband_hz) + stop_hz) / in_hz;
        const double        beta    = kaiser_beta(static_cast<double>(k.attenuation_db));
        const std::size_t   l       = k.up;
        const std::size_t   t_n     = k.taps;
        std::vector<double> h(l * t_n);
        design_prototype(h, l, cutoff, beta);
        for (std::size_t ph = 0; ph < l; ++ph) {
            double sum = 0.0;
            for (std::size_t t = 0; t < t_n; ++t) {
                sum += h[t * l + ph];
            }
            const double gain = 1.0 / sum;
            for (std::size_t t = 0; t < t_n; ++t) {
                h[t * l + ph] *= gain;
            }
        }
        const std::size_t   stored = (l + 1) / 2;
        std::vector<double> rows(stored * t_n);
        for (std::size_t ph = 0; ph < stored; ++ph) {
            for (std::size_t t = 0; t < t_n; ++t) {
                rows[ph * t_n + (t_n - 1 - t)] = h[t * l + ph];
            }
        }
        return rows;
    }

    /// words in `per` columns, each left-aligned at its widest entry, at the indent.
    std::vector<std::string> layout(const std::vector<std::string>& words, std::size_t per, std::size_t indent) {
        std::vector<std::size_t> widths(per, 0);
        for (std::size_t i = 0; i < words.size(); ++i) {
            widths[i % per] = std::max(widths[i % per], words[i].size());
        }
        std::vector<std::string> lines;
        for (std::size_t i = 0; i < words.size(); i += per) {
            std::string       line(indent, ' ');
            const std::size_t end = std::min(words.size(), i + per);
            for (std::size_t j = i; j < end; ++j) {
                line += words[j];
                if (j + 1 < end) {
                    line += std::string(widths[j - i] + 1 - words[j].size(), ' ');
                }
            }
            lines.push_back(line);
        }
        return lines;
    }

    std::size_t widest(const std::vector<std::string>& lines) {
        std::size_t w = 0;
        for (const std::string& l : lines) {
            w = std::max(w, l.size());
        }
        return w;
    }

    /// clang-format's columns: the most that fit its 120, then of the layouts with that many lines
    /// the fewest columns.
    std::vector<std::string> columns(const std::vector<std::string>& words, std::size_t indent) {
        std::size_t most = 1;
        for (std::size_t c = 1; c <= words.size(); ++c) {
            if (widest(layout(words, c, indent)) <= k_column_limit) {
                most = c;
            }
        }
        const std::size_t rows = (words.size() + most - 1) / most;
        std::size_t       per  = most;
        for (std::size_t c = most; c >= 1; --c) {
            if ((words.size() + c - 1) / c == rows) {
                per = c;
            }
        }
        return layout(words, per, indent);
    }

    /// The comment wrapped within the column limit as clang-format leaves it.
    std::string comment(const std::string& text, const char* indent) {
        std::string out;
        std::string line = std::string(indent) + "///";
        std::size_t at   = 0;
        while (at < text.size()) {
            std::size_t next       = text.find(' ', at);
            next                   = next == std::string::npos ? text.size() : next;
            const std::string word = text.substr(at, next - at);
            if (line.size() + 1 + word.size() > k_column_limit
                && line.find(' ', std::string(indent).size() + 3) != std::string::npos) {
                out += line + "\n";
                line = std::string(indent) + "///";
            }
            line += " " + word;
            at = next + 1;
        }
        return out + line + "\n";
    }

    std::string specialisation(const key& k) {
        const std::vector<double> rows   = stored_rows(k);
        const std::size_t         stored = (k.up + 1) / 2;
        char                      line[200];
        std::string               s;
        s += comment(k.why, "        ");
        s += "        template <>\n";
        std::snprintf(line, sizeof line, "        struct bridge_design<%zu, %zu, %zu, %u> {\n", k.up, k.down, k.taps,
                      k.attenuation_db);
        s += line;
        s += "            /// L, the phases: the output rate over the input's in lowest terms, its numerator.\n";
        std::snprintf(line, sizeof line, "            static constexpr std::size_t up = %zu;\n", k.up);
        s += line;
        s += "            /// M, the input frames a superblock of L outputs consumes.\n";
        std::snprintf(line, sizeof line, "            static constexpr std::size_t down = %zu;\n", k.down);
        s += line;
        s += "            /// T, the taps of each phase: the prototype is L T long.\n";
        std::snprintf(line, sizeof line, "            static constexpr std::size_t taps_per_phase = %zu;\n", k.taps);
        s += line;
        s += "            /// The stopband the design was made for, in dB.\n";
        std::snprintf(line, sizeof line, "            static constexpr unsigned attenuation_db = %u;\n",
                      k.attenuation_db);
        s += line;
        s += "            /// The passband edge, in Hz at 44.1 <-> 48 kHz.\n";
        std::snprintf(line, sizeof line, "            static constexpr std::uint32_t passband_hz = %u;\n",
                      static_cast<unsigned>(k.passband_hz));
        s += line;
        s += "            /// ceil(L / 2), the rows stored: phase p >= stored_rows is row L - 1 - p read backward.\n";
        std::snprintf(line, sizeof line, "            static constexpr std::size_t stored_rows = %zu;\n", stored);
        s += line;
        std::snprintf(line, sizeof line,
                      "            /// Row p, taps p + t L for t = T - 1 down to 0 (the oldest sample's first), in "
                      "double.\n");
        s += line;
        std::snprintf(line, sizeof line, "            static constexpr std::array<double, %zu> rows = {{\n",
                      rows.size());
        s += line;
        std::vector<std::string> words;
        for (const double v : rows) {
            std::snprintf(line, sizeof line, "%a,", v);
            words.emplace_back(line);
        }
        for (const std::string& l : columns(words, 16)) {
            s += l + "\n";
        }
        s += "            }};\n";
        s += "        };\n";
        return s;
    }

    const char* const k_head = R"(/// @file bridge_tables.h
/// @brief bridge's designs, as constants: generated by tools/tablegen, never edited by hand
/// (PLAN.md 3.3, 12).
///
/// | Contract  |                                                                                  |
/// |-----------|----------------------------------------------------------------------------------|
/// | A design  | `bridge_design<Up, Down, TapsPerPhase, AttenuationDb>`: L/M 160/147 or 147/160,   |
/// |           | the four profiles' (`catenae/detail/bridge_pins.h`), eight in all                |
/// | Prototype | SampleRateTap's: DspTap's Kaiser-windowed sinc, L T taps at L times the input   |
/// |           | rate, the cutoff midway between the passband edge and the output's Nyquist      |
/// |           | frequency, each branch then times the reciprocal of its sum (unity at DC)       |
/// | Rows      | the low half of the branches, ceil(L / 2) rows of T taps, each tap-reversed; a  |
/// |           | phase of the upper half is its partner's row read backward                      |
/// | Keys      | only what the generator wrote exists; any other key does not compile             |
/// | Values    | in hexadecimal: every bit, from the hosted Linux build (glibc's sin)             |
/// | Rationale | D37, PLAN.md 3.3, 12; CF finding F15 (a design keyed by its numbers)             |
///
/// @req{CAT-BRIDGE-TABLES-001} The rows are SampleRateTap's phase table's at 4496888 in double,
/// bit for bit, in each direction at every profile.
// Copyright 2026 Timothy Place and the catenae contributors
//
// Generated by tools/tablegen/bridge_tables.cpp; regenerate with
//   catenae_tablegen_bridge include/catenae/bridge_tables.h
#ifndef CATENAE_BRIDGE_TABLES_H
#define CATENAE_BRIDGE_TABLES_H

#include <array>
#include <cstddef>
#include <cstdint>

#include "catenae/detail/abi.h"

namespace catenae {
    inline namespace CATENAE_ABI {

        namespace detail {
            template <std::size_t Up, std::size_t Down, std::size_t TapsPerPhase, unsigned AttenuationDb>
            inline constexpr bool k_no_bridge_table = false;
        } // namespace detail

        /// @brief bridge's design at L/M = Up/Down of TapsPerPhase taps a phase for AttenuationDb: a
        /// table the generator wrote, or no such type.
        template <std::size_t Up, std::size_t Down, std::size_t TapsPerPhase, unsigned AttenuationDb>
        struct bridge_design {
            static_assert(detail::k_no_bridge_table<Up, Down, TapsPerPhase, AttenuationDb>,
                          "catenae: no generated bridge table at this ratio, length and attenuation: a design is a "
                          "type tools/tablegen wrote");
        };
)";

    const char* const k_tail = R"(    } // namespace CATENAE_ABI
} // namespace catenae

#endif // CATENAE_BRIDGE_TABLES_H
)";

} // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::fprintf(stderr, "usage: catenae_tablegen_bridge include/catenae/bridge_tables.h\n");
        return 1;
    }
    using catenae::detail::bridge_profile_pins;
    struct named {
        const char*                name;
        const bridge_profile_pins& pins;
    };
    const named profiles[] = {{"super_economy", catenae::detail::k_super_economy_bridge},
                              {"economy", catenae::detail::k_economy_bridge},
                              {"balanced", catenae::detail::k_balanced_bridge},
                              {"transparent", catenae::detail::k_transparent_bridge}};
    std::string out        = k_head;
    for (const bool up : {true, false}) {
        for (const named& p : profiles) {
            key k{};
            k.up             = up ? 160 : 147;
            k.down           = up ? 147 : 160;
            k.taps           = up ? p.pins.taps_up : p.pins.taps_down;
            k.attenuation_db = p.pins.attenuation_db;
            k.passband_hz    = p.pins.passband_hz;
            char why[200];
            std::snprintf(why, sizeof why, "%s going %s (%s): %u dB, flat to %u Hz, %zu taps a phase, %zu rows stored.",
                          p.name, up ? "up" : "down", up ? "44.1 to 48 kHz" : "48 to 44.1 kHz", k.attenuation_db,
                          static_cast<unsigned>(k.passband_hz), k.taps, (k.up + 1) / 2);
            k.why = why;
            out += "\n";
            out += specialisation(k);
        }
    }
    out += k_tail;
    std::FILE* f = std::fopen(argv[1], "w");
    if (f == nullptr) {
        std::fprintf(stderr, "cannot write %s\n", argv[1]);
        return 1;
    }
    std::fputs(out.c_str(), f);
    return std::fclose(f) == 0 ? 0 : 1;
}

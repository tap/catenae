// Copyright 2026 Timothy Place
//
// The table generator for the recursive designs (PLAN.md 3.3, 12): writes include/catenae/iir_tables.h.
// The nonlinear half-bands and the guard band's Chebyshev II are computed here by DspTap's closed
// forms (iir_design.h, over cx_math.h, both carried), which DspTap evaluates at compile time and
// C++17 cannot; the near-linear half-bands and the guard band FIRs are DspTap's committed rows,
// carried (iir_carried.h). The third-bands are catenae's own (D57): the nonlinear ones found by the
// designer of iir_thirdband_design.h over the same math, the near-linear ones committed rows
// (iir_thirdband_rows.h, which tools/reference/make_iir_thirdband_rows.py writes). The frequency
// shifter's Hilbert pair is a nonlinear half-band by the same closed form, rotated. Every value is
// written in hexadecimal, so every bit is.
//
//   catenae_tablegen_iir include/catenae/iir_tables.h

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <limits>
#include <string>
#include <vector>

#include "cx_math.h"
#include "iir_carried.h"
#include "iir_design.h"
#include "iir_numbers.h"
#include "iir_thirdband_design.h"
#include "iir_thirdband_rows.h"

namespace {

    namespace tg = catenae_tablegen;

    /// The four profiles' numbers (catenae/profile.h): A, and the passband p = num / den.
    struct spec {
        int         stop_db;
        int         pass_num;
        int         pass_den;
        const char* profile;
    };

    constexpr spec k_specs[] = {
        {70, 1, 3, "super_economy"}, {70, 3, 8, "economy"}, {70, 19, 48, "balanced"}, {120, 5, 12, "transparent"}};
    constexpr int k_divisors[] = {1, 2, 4, 8};

    /// The guard band settings' Chebyshev II and FIR orders (SampleRateTap's guard_band.h: the lowest odd
    /// order whose worst guard band alias is at most -A/2 behind each half-band kind).
    struct guard_spec {
        int stop_db;
        int pass_num;
        int pass_den;
        int order;
    };

    constexpr guard_spec k_guard[] = {{70, 1, 3, 5},   {70, 1, 3, 7},   {70, 3, 8, 7},
                                      {70, 19, 48, 7}, {120, 5, 12, 7}, {120, 5, 12, 11}};

    std::string hex(double v) {
        char buf[64];
        std::snprintf(buf, sizeof buf, "%a", v);
        return buf;
    }

    void values(std::FILE* f, const double* v, std::size_t n, const char* what) {
        std::size_t widest = 0;
        for (std::size_t i = 0; i < n; ++i) {
            const std::size_t w = hex(v[i]).size() + 1;
            widest              = w > widest ? w : widest;
        }
        for (std::size_t i = 0; i < n; ++i) {
            const std::string entry = hex(v[i]) + ",";
            std::fprintf(f, "        %-*s // %s[%zu]\n", static_cast<int>(widest), entry.c_str(), what, i);
        }
    }

    /// A std::array<std::size_t, 4> member on one line: float, double, Q15 and Q31.
    void per_format(std::FILE* f, const char* doc, const char* name, const std::size_t (&v)[4]) {
        std::fprintf(f,
                     "\n    /// %s\n"
                     "    static constexpr std::array<std::size_t, 4> %s = {{%zu, %zu, %zu, %zu}};\n",
                     doc, name, v[0], v[1], v[2], v[3]);
    }

    /// A double member, in hexadecimal.
    void number(std::FILE* f, const char* doc, const char* name, double v) {
        std::fprintf(f, "\n    /// %s\n    static constexpr double %s = %s;\n", doc, name, hex(v).c_str());
    }

    void nonlinear(std::FILE* f) {
        std::fprintf(f, "// ---- The nonlinear (elliptic) two-path half-bands: Gazsi's closed form ----\n\n");
        for (const spec& s : k_specs) {
            for (const int d : k_divisors) {
                const tg::nonlinear_halfband_design x = tg::design_nonlinear_halfband(
                    s.stop_db, static_cast<double>(s.pass_num) / static_cast<double>(s.pass_den), d);
                std::fprintf(f,
                             "/// %s at design divisor %d: order %d, %zu allpass coefficients.\n"
                             "template <>\n"
                             "struct nonlinear_halfband_design<%d, %d, %d, %d> {\n"
                             "    /// N, odd.\n"
                             "    static constexpr int order = %d;\n"
                             "\n    /// (N - 1) / 2.\n"
                             "    static constexpr std::size_t count = %zu;\n"
                             "\n    /// The passband edge over the higher rate.\n"
                             "    static constexpr double f_pass = %s;\n"
                             "\n    /// The closed form's attenuation.\n"
                             "    static constexpr double stopband_db = %s;\n"
                             "\n    /// Ascending: even indices path 0's sections, odd indices path 1's.\n"
                             "    static constexpr std::array<double, %zu> coefficients = {{\n",
                             s.profile, d, x.order, x.count, s.stop_db, s.pass_num, s.pass_den, d, x.order, x.count,
                             hex(x.f_pass).c_str(), hex(x.stopband_db).c_str(), x.count);
                values(f, x.coefficients.data(), x.count, "a");
                std::fprintf(f, "    }};\n");
                // SampleRateTap's numbers: the passband p / d of the lower rate; a decimator's delay
                // at f (cycles per output frame) is tau(f / 2) / 2, an interpolator's tau(f).
                const double pass =
                    static_cast<double>(s.pass_num) / static_cast<double>(s.pass_den) / static_cast<double>(d);
                const auto tau = [&x](double fh) { return tg::nonlinear_group_delay(x, fh); };
                number(f, "The group delay at DC, in high-rate samples.", "group_delay_dc", tau(0.0));
                number(f, "Its largest stray over the passband, in a decimator's output frames.", "deviation_down",
                       tg::deviation_from_dc([&tau](double fo) { return tau(fo / 2.0) / 2.0; }, pass, 256));
                number(f, "The same in an interpolator's output frames.", "deviation_up",
                       tg::deviation_from_dc(tau, pass / 2.0, 256));
                const double      r        = x.coefficients[x.count - 1];
                const std::size_t flush[4] = {
                    tg::floating_flush_frames<float>(r, x.count), tg::floating_flush_frames<double>(r, x.count),
                    tg::fixed_first_order_frames<tg::q15>(x), tg::fixed_first_order_frames<tg::q31>(x)};
                per_format(f, "Path frames to an exactly zero state, in float, double, Q15 and Q31.", "flush_path",
                           flush);
                std::vector<tg::allpass_path> paths(2);
                for (std::size_t i = 0; i < x.count; ++i) {
                    paths[i % 2].first.push_back(x.coefficients[i]);
                }
                std::fprintf(f,
                             "\n    /// Path frames after which any input within full scale leaves 120 dB below it.\n"
                             "    static constexpr std::size_t practical_path = %zu;\n};\n\n\n",
                             tg::practical_path_frames(paths, r, 0));
            }
        }
    }

    void near_linear(std::FILE* f) {
        std::fprintf(f, "// ---- The near-linear two-path half-bands: DspTap's committed designs ----\n\n");
        for (const tg::carried_near_linear& r : tg::carried_near_linear_rows) {
            const char* name = "";
            for (const spec& s : k_specs) {
                name =
                    s.stop_db == r.stop_db && s.pass_num == r.pass_num && s.pass_den == r.pass_den ? s.profile : name;
            }
            std::fprintf(f,
                         "/// %s at design divisor %d: order %d, a delay of %d path samples.\n"
                         "template <>\n"
                         "struct near_linear_halfband_design<%d, %d, %d, %d> {\n"
                         "    /// N: multiplies per decimated output.\n"
                         "    static constexpr int order = %d;\n"
                         "\n    /// K, path 0's delay in path samples.\n"
                         "    static constexpr int delay = %d;\n"
                         "\n    /// Attained on 16384 points.\n"
                         "    static constexpr double stopband_db = %s;\n"
                         "\n    /// Over the passband, high-rate samples.\n"
                         "    static constexpr double delay_deviation = %s;\n"
                         "\n    /// The largest, in path samples.\n"
                         "    static constexpr double pole_radius = %s;\n"
                         "\n    /// (c1, c2) per second-order section by pole radius, then c1 of the first-order one.\n"
                         "    static constexpr std::array<double, %zu> sections = {{\n",
                         name, r.divisor, r.order, r.delay, r.stop_db, r.pass_num, r.pass_den, r.divisor, r.order,
                         r.delay, hex(r.stopband_db).c_str(), hex(r.delay_deviation).c_str(),
                         hex(r.pole_radius).c_str(), r.section_values);
            values(f, r.sections, r.section_values, "c");
            std::fprintf(f, "    }};\n");
            const auto        sections = static_cast<std::size_t>(r.order / 2 + r.order % 2);
            const std::size_t flush[4] = {
                tg::floating_flush_frames<float>(r.pole_radius, sections),
                tg::floating_flush_frames<double>(r.pole_radius, sections),
                2 * tg::fixed_near_linear_decay(r.sections, r.order, tg::k_state_frac_bits[tg::q15]),
                2 * tg::fixed_near_linear_decay(r.sections, r.order, tg::k_state_frac_bits[tg::q31])};
            per_format(f,
                       "Path frames to an exactly zero state, the delay path's aside, in float, double, Q15 and Q31.",
                       "flush_path", flush);
            const auto delay = static_cast<std::size_t>(r.delay);
            // Moved in, not copied from a list, which GCC 13 at C++20 and 23 reads as out of bounds.
            std::vector<tg::allpass_path> paths;
            paths.push_back(tg::near_linear_path(0, r.sections, static_cast<std::size_t>(r.order)));
            std::fprintf(f,
                         "\n    /// Path frames after which any input within full scale leaves 120 dB below it, the\n"
                         "    /// delay path's aside.\n"
                         "    static constexpr std::size_t practical_path = %zu;\n};\n\n\n",
                         tg::practical_path_frames(paths, r.pole_radius, delay));
        }
    }

    /// The nonlinear third-bands. False when a key has no design within the designer's counts.
    bool thirdband(std::FILE* f) {
        std::fprintf(f, "// ---- The nonlinear three-path third-bands: the generator's own designer ----\n\n");
        for (const spec& s : k_specs) {
            for (const int d : k_divisors) {
                const double pass = static_cast<double>(s.pass_num) / static_cast<double>(s.pass_den);
                const tg::nonlinear_thirdband_design x = tg::design_nonlinear_thirdband(s.stop_db, pass, d);
                if (x.count == 0) {
                    std::fprintf(stderr, "no third-band of up to %zu coefficients for %s at divisor %d\n",
                                 tg::k_max_thirdband_coefficients, s.profile, d);
                    return false;
                }
                std::fprintf(f,
                             "/// %s at design divisor %d: %zu allpass coefficients, the fewest that hold %d dB.\n"
                             "template <>\n"
                             "struct nonlinear_thirdband_design<%d, %d, %d, %d> {\n"
                             "    /// The coefficients of the three paths together.\n"
                             "    static constexpr std::size_t count = %zu;\n"
                             "\n    /// The sections of path 0, of path 1 and of path 2.\n"
                             "    static constexpr std::array<std::size_t, 3> split = {{%zu, %zu, %zu}};\n"
                             "\n    /// The passband edge over the higher rate.\n"
                             "    static constexpr double f_pass = %s;\n"
                             "\n    /// Attained on %zu points of the stopband 1/3 +- f_pass.\n"
                             "    static constexpr double stopband_db = %s;\n"
                             "\n    /// Path after path, each path's ascending.\n"
                             "    static constexpr std::array<double, %zu> coefficients = {{\n",
                             s.profile, d, x.count, s.stop_db + static_cast<int>(tg::k_iir_design_margin_db), s.stop_db,
                             s.pass_num, s.pass_den, d, x.count, x.path_size(0), x.path_size(1), x.path_size(2),
                             hex(x.f_pass).c_str(), tg::k_thirdband_measuring_points, hex(x.stopband_db).c_str(),
                             x.count);
                values(f, x.coefficients.data(), x.count, "a");
                std::fprintf(f, "    }};\n");
                // The passband p / d of the lower rate, as the half-band's: a decimator's delay at
                // f (cycles per output frame) is tau(f / 3) / 3, an interpolator's tau(f).
                const double band = pass / static_cast<double>(d);
                const auto   tau  = [&x](double fh) { return tg::nonlinear_group_delay(x, fh); };
                number(f, "The group delay at DC, in high-rate samples.", "group_delay_dc", tau(0.0));
                number(f, "Its largest stray over the passband, in a decimator's output frames.", "deviation_down",
                       tg::deviation_from_dc([&tau](double fo) { return tau(fo / 3.0) / 3.0; }, band, 256));
                number(f, "The same in an interpolator's output frames.", "deviation_up",
                       tg::deviation_from_dc(tau, band / 3.0, 256));
                double r = 0.0;
                for (std::size_t i = 0; i < x.count; ++i) {
                    r = x.coefficients[i] > r ? x.coefficients[i] : r;
                }
                const std::size_t flush[4] = {
                    tg::floating_flush_frames<float>(r, x.count), tg::floating_flush_frames<double>(r, x.count),
                    tg::fixed_first_order_frames<tg::q15>(x), tg::fixed_first_order_frames<tg::q31>(x)};
                per_format(f, "Path frames to an exactly zero state, in float, double, Q15 and Q31.", "flush_path",
                           flush);
                std::vector<tg::allpass_path> paths(tg::k_thirdband_paths);
                for (std::size_t k = 0; k < tg::k_thirdband_paths; ++k) {
                    for (std::size_t i = 0; i < x.path_size(k); ++i) {
                        paths[k].first.push_back(x.path_coefficient(k, i));
                    }
                }
                std::fprintf(f,
                             "\n    /// Path frames after which any input within full scale leaves 120 dB below it.\n"
                             "    static constexpr std::size_t practical_path = %zu;\n};\n\n\n",
                             tg::practical_path_frames(paths, r, 0));
            }
        }
        return true;
    }

    /// The near-linear third-bands: the committed rows, with the windows their sections take. A
    /// path's window is the near-linear half-band's, and the stage adds path 0's delay, which is
    /// no less than a pad; a decay starts from the state word's full range, so the third guard bit
    /// changes no count.
    void near_linear_thirdband(std::FILE* f) {
        std::fprintf(f, "// ---- The near-linear three-path third-bands: catenae's committed designs ----\n\n");
        for (const tg::near_linear_thirdband_row& r : tg::near_linear_thirdband_rows) {
            const char* name = "";
            double      pass = 0.0;
            for (const spec& s : k_specs) {
                if (s.stop_db == r.stop_db && s.pass_num == r.pass_num && s.pass_den == r.pass_den) {
                    name = s.profile;
                    pass = static_cast<double>(s.pass_num) / static_cast<double>(s.pass_den);
                }
            }
            const auto n1 = static_cast<std::size_t>(r.order[0]);
            const auto n2 = static_cast<std::size_t>(r.order[1]);
            std::fprintf(f,
                         "/// %s at design divisor %d: allpass orders %d and %d, a delay of %d path frames.\n"
                         "template <>\n"
                         "struct near_linear_thirdband_design<%d, %d, %d, %d> {\n"
                         "    /// K, path 0's delay in path frames.\n"
                         "    static constexpr std::size_t delay = %d;\n"
                         "\n    /// N1 and N2, the orders of path 1's allpass and of path 2's.\n"
                         "    static constexpr std::array<std::size_t, 2> order = {{%d, %d}};\n"
                         "\n    /// The pure delays ahead of path 1's allpass and of path 2's, in path frames.\n"
                         "    static constexpr std::array<std::size_t, 2> pad = {{%d, %d}};\n"
                         "\n    /// N1 + N2: multiplies per decimated output.\n"
                         "    static constexpr std::size_t count = %zu;\n"
                         "\n    /// The passband edge over the higher rate.\n"
                         "    static constexpr double f_pass = %s;\n"
                         "\n    /// Attained on 16385 points of the stopband 1/3 +- f_pass.\n"
                         "    static constexpr double stopband_db = %s;\n"
                         "\n    /// The delay's largest stray from 3 K over the passband, in high-rate frames.\n"
                         "    static constexpr double delay_deviation = %s;\n"
                         "\n    /// The largest, in path frames.\n"
                         "    static constexpr double pole_radius = %s;\n"
                         "\n    /// Path 1's then path 2's: (c1, c2) per second-order section by pole radius,\n"
                         "    /// then c1 of the first-order one.\n"
                         "    static constexpr std::array<double, %zu> sections = {{\n",
                         name, r.divisor, r.order[0], r.order[1], r.delay, r.stop_db, r.pass_num, r.pass_den, r.divisor,
                         r.delay, r.order[0], r.order[1], r.pad[0], r.pad[1], n1 + n2,
                         hex(pass / static_cast<double>(r.divisor) / 3.0).c_str(), hex(r.stopband_db).c_str(),
                         hex(r.delay_deviation).c_str(), hex(r.pole_radius).c_str(), n1 + n2);
            std::vector<double> joined(r.sections[0], r.sections[0] + n1);
            joined.insert(joined.end(), r.sections[1], r.sections[1] + n2);
            values(f, joined.data(), joined.size(), "c");
            std::fprintf(f, "    }};\n");
            const std::size_t s1       = n1 / 2 + n1 % 2;
            const std::size_t s2       = n2 / 2 + n2 % 2;
            const std::size_t sections = s1 > s2 ? s1 : s2;
            const auto        fixed    = [&r](int bits) {
                const std::size_t d1 = tg::fixed_near_linear_decay(r.sections[0], r.order[0], bits);
                const std::size_t d2 = tg::fixed_near_linear_decay(r.sections[1], r.order[1], bits);
                return 2 * (d1 > d2 ? d1 : d2);
            };
            const std::size_t flush[4] = {tg::floating_flush_frames<float>(r.pole_radius, sections),
                                          tg::floating_flush_frames<double>(r.pole_radius, sections),
                                          fixed(tg::k_state_frac_bits[tg::q15]), fixed(tg::k_state_frac_bits[tg::q31])};
            per_format(f, "Path frames to an exactly zero state, the delays aside, in float, double, Q15 and Q31.",
                       "flush_path", flush);
            std::vector<tg::allpass_path> paths; // moved in, as the half-band's are
            paths.push_back(tg::near_linear_path(static_cast<std::size_t>(r.pad[0]), r.sections[0], n1));
            paths.push_back(tg::near_linear_path(static_cast<std::size_t>(r.pad[1]), r.sections[1], n2));
            std::fprintf(f,
                         "\n    /// Path frames after which any input within full scale leaves 120 dB below it, the\n"
                         "    /// delays aside.\n"
                         "    static constexpr std::size_t practical_path = %zu;\n};\n\n\n",
                         tg::practical_path_frames(paths, r.pole_radius, static_cast<std::size_t>(r.delay)));
        }
    }

    void cheby2(std::FILE* f) {
        std::fprintf(f, "// ---- The guard band filter's odd-order Chebyshev II ----\n\n");
        const double ones[tg::k_max_cheby2_sections] = {1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0};
        for (const guard_spec& g : k_guard) {
            const tg::cheby2_design d = tg::apply_section_gains(
                tg::design_cheby2_lowpass(g.order, static_cast<double>(g.pass_num) / static_cast<double>(g.pass_den),
                                          g.stop_db),
                ones, static_cast<std::size_t>((g.order - 1) / 2));
            double flat[5 * tg::k_max_cheby2_sections] = {};
            for (std::size_t i = 0; i < d.count; ++i) {
                flat[5 * i]     = d.sections[i].b0;
                flat[5 * i + 1] = d.sections[i].b1;
                flat[5 * i + 2] = d.sections[i].b2;
                flat[5 * i + 3] = d.sections[i].a1;
                flat[5 * i + 4] = d.sections[i].a2;
            }
            std::fprintf(f,
                         "/// Order %d at %d dB, passband %d/%d of its rate: %zu sections by pole radius.\n"
                         "template <>\n"
                         "struct guard_band_cheby2_design<%d, %d, %d, %d> {\n"
                         "    /// N, odd.\n"
                         "    static constexpr int order = %d;\n"
                         "\n    /// (n + 1) / 2 sections.\n"
                         "    static constexpr std::size_t count = %zu;\n"
                         "\n    /// Where it reaches A, a fraction of its rate.\n"
                         "    static constexpr double stop_edge = %s;\n"
                         "\n    /// (b0, b1, b2, a1, a2) per section, the first-order one with b2 = a2 = 0.\n"
                         "    static constexpr std::array<double, %zu> sections = {{\n",
                         g.order, g.stop_db, g.pass_num, g.pass_den, d.count, g.stop_db, g.pass_num, g.pass_den,
                         g.order, g.order, d.count, hex(d.stop_edge).c_str(), 5 * d.count);
            values(f, flat, 5 * d.count, "s");
            std::fprintf(f,
                         "    }};\n\n    /// Each section's pole radius.\n"
                         "    static constexpr std::array<double, %zu> pole_radius = {{\n",
                         d.count);
            values(f, d.pole_radius.data(), d.count, "r");
            std::fprintf(f, "    }};\n");
            const double pass = static_cast<double>(g.pass_num) / static_cast<double>(g.pass_den);
            const auto   tau  = [&d](double fr) { return tg::sections_group_delay(d, fr); };
            number(f, "The group delay at DC, in frames.", "group_delay_dc", tau(0.0));
            number(f, "Its largest stray over the passband, in frames.", "deviation",
                   tg::deviation_from_dc(tau, pass, 1024));
            const double      r        = d.pole_radius[d.count - 1];
            const std::size_t flush[4] = {tg::floating_flush_frames<float>(r, d.count),
                                          tg::floating_flush_frames<double>(r, d.count),
                                          tg::fixed_cheby2_frames(d, tg::k_state_frac_bits[tg::q15]),
                                          tg::fixed_cheby2_frames(d, tg::k_state_frac_bits[tg::q31])};
            per_format(f, "Frames to an exactly zero state, in float, double, Q15 and Q31.", "flush_frames", flush);
            std::size_t practical[4] = {};
            for (std::size_t k = 0; k < 4; ++k) {
                practical[k] = d.count == 3   ? tg::cheby2_practical_frames<3>(d, k)
                               : d.count == 4 ? tg::cheby2_practical_frames<4>(d, k)
                                              : tg::cheby2_practical_frames<6>(d, k);
            }
            per_format(f, "Frames from full scale to 120 dB below, in float, double, Q15 and Q31.", "practical_frames",
                       practical);
            std::fprintf(f, "};\n\n\n");
        }
    }

    void fir(std::FILE* f, const tg::carried_fir* rows, std::size_t n, const char* type, const char* what) {
        std::fprintf(f, "// ---- The guard band filter's type II FIRs, %s ----\n\n", what);
        for (std::size_t k = 0; k < n; ++k) {
            const tg::carried_fir& r = rows[k];
            std::fprintf(f,
                         "/// Order %d's stop edge at %d dB, passband %d/%d: %zu taps.\n"
                         "template <>\n"
                         "struct %s<%d, %d, %d, %d> {\n"
                         "    /// The Chebyshev II whose stop edge it matches.\n"
                         "    static constexpr int order = %d;\n"
                         "\n    /// A fraction of its rate.\n"
                         "    static constexpr double stop_edge = %s;\n"
                         "\n    /// Passband, peak to peak, attained.\n"
                         "    static constexpr double ripple_db = %s;\n"
                         "\n    /// Attained, from the stop edge.\n"
                         "    static constexpr double stopband_db = %s;\n"
                         "\n    /// h[0] to h[N - 1], symmetric.\n"
                         "    static constexpr std::array<double, %zu> taps = {{\n",
                         r.order, r.stop_db, r.pass_num, r.pass_den, r.tap_count, type, r.stop_db, r.pass_num,
                         r.pass_den, r.order, r.order, hex(r.stop_edge).c_str(), hex(r.ripple_db).c_str(),
                         hex(r.stopband_db).c_str(), r.tap_count);
            values(f, r.taps, r.tap_count, "h");
            std::fprintf(f, "    }};\n};\n\n\n");
        }
    }

    /// The frequency shifter's analytic pair: Gazsi's nonlinear half-band of order 17 at a band edge
    /// of 20/44100, its paths rotated by a quarter of the rate, A(z^2) to A(-z^2) (Regalia, Mitra and
    /// Vaidyanathan 1988, (6.10) and (6.11)). Each path is then a real allpass in quadrature with the
    /// other across the band [edge, 1/2 - edge], path 1 behind a frame, and a tone's image is the
    /// half-band's stopband: at least its attenuation down.
    void hilbert_pair(std::FILE* f) {
        constexpr int                       k_order = 17;
        constexpr double                    k_edge  = 20.0 / 44100.0;
        const tg::nonlinear_halfband_design x       = tg::design_nonlinear_halfband_order(k_order, 0.25 - k_edge);
        std::array<double, tg::k_max_halfband_coefficients> p0{};
        std::array<double, tg::k_max_halfband_coefficients> p1{};
        for (std::size_t i = 0; i < x.path_size(0); ++i) {
            p0[i] = x.path_coefficient(0, i);
        }
        for (std::size_t i = 0; i < x.path_size(1); ++i) {
            p1[i] = x.path_coefficient(1, i);
        }
        // A(-z^2) at f is A(z^2) at f + 1/4: the cascade in w = z^2 at theta = 4 pi (f + 1/4). The
        // shifter's delay is the mean of its two paths', path 1's frame included.
        const auto tau = [&](double fr) {
            const double theta = 4.0 * tg::k_pi * (fr + 0.25);
            const double re    = 2.0 * tg::allpass1_cascade_group_delay(p0.data(), x.path_size(0), theta);
            const double im    = 1.0 + 2.0 * tg::allpass1_cascade_group_delay(p1.data(), x.path_size(1), theta);
            return 0.5 * (re + im);
        };
        const double quarter = tau(0.25);
        double       stray   = 0.0;
        for (int g = 1; g <= 1024; ++g) {
            const double d = std::fabs(tau(0.25 - (0.25 - k_edge) * static_cast<double>(g) / 1024.0) - quarter);
            stray          = d > stray ? d : stray;
        }
        const double                  r = x.coefficients[x.count - 1];
        std::vector<tg::allpass_path> paths(2);
        for (std::size_t i = 0; i < x.count; ++i) {
            paths[i % 2].first.push_back(x.coefficients[i]);
        }
        std::fprintf(
            f, "// ---- The frequency shifter's analytic pair: a half-band rotated by a quarter of the rate ----\n\n");
        std::fprintf(
            f,
            "/// Gazsi's half-band of order %d at a band edge of 20/44100, rotated by a quarter of the rate.\n"
            "struct hilbert_pair_design {\n"
            "    /// N, odd.\n"
            "    static constexpr int order = %d;\n"
            "\n    /// (N - 1) / 2: a section a coefficient.\n"
            "    static constexpr std::size_t count = %zu;\n"
            "\n    /// The band's lower edge in cycles per frame: the pair is in quadrature from it to 1/2 less it.\n"
            "    static constexpr double band_edge = %s;\n"
            "\n    /// The half-band's closed-form attenuation: a tone's image is this far down across the band.\n"
            "    static constexpr double stopband_db = %s;\n"
            "\n    /// Ascending: even indices path 0's sections, the in-phase output; odd indices path 1's.\n"
            "    static constexpr std::array<double, %zu> coefficients = {{\n",
            x.order, x.order, x.count, hex(k_edge).c_str(), hex(x.stopband_db).c_str(), x.count);
        values(f, x.coefficients.data(), x.count, "a");
        std::fprintf(f, "    }};\n");
        number(f, "The mean of the two paths' group delays at a quarter of the rate, in frames.", "group_delay_quarter",
               quarter);
        number(f, "Its largest stray over the band, in frames.", "deviation", stray);
        std::fprintf(f,
                     "\n    /// Path frames to an exactly zero state, in float and double.\n"
                     "    static constexpr std::array<std::size_t, 2> flush_path = {{%zu, %zu}};\n",
                     tg::floating_flush_frames<float>(r, x.count), tg::floating_flush_frames<double>(r, x.count));
        // Where nothing flushes, the residue is the paths' rounding: each path's joints within their
        // bound and the output, a rotation of the two outputs, within their sum and a step for each
        // of its two products.
        const double residue = std::ceil(tg::allpass1_rounding_bound(p0.data(), x.path_size(0), r)
                                         + tg::allpass1_rounding_bound(p1.data(), x.path_size(1), r) + 1.0);
        number(f,
               "Without flush-to-zero, the most a joint or an output holds after the flush window, in the\n"
               "    /// format's smallest steps: each path's rounding bound, summed, and a step for the rotation.",
               "residue_steps", residue);
        std::fprintf(
            f,
            "\n    /// Path frames after which any input within full scale leaves each path within 10^-6 / sqrt 2\n"
            "    /// of it, so that a rotation of the two is 120 dB below.\n"
            "    static constexpr std::size_t practical_path = %zu;\n};\n\n\n",
            tg::practical_path_frames(paths, r, 0, 1e-6 / std::sqrt(2.0)));
    }

    void primary(std::FILE* f, const char* type, const char* key, const char* doc) {
        std::fprintf(f,
                     "/// %s: a generated table, or no such type.\n"
                     "template <unsigned AttenuationDb, unsigned PassNum, unsigned PassDen, unsigned %s>\n"
                     "struct %s {\n"
                     "    static_assert(detail::k_no_iir_table<AttenuationDb, PassNum, PassDen, %s>,\n"
                     "                  \"catenae: no generated recursive design at this key: the designs are \"\n"
                     "                  \"the four profiles' (tools/tablegen/iir_tables.cpp)\");\n"
                     "};\n\n\n",
                     doc, key, type, key);
    }

} // namespace


int main(int argc, char** argv) {
    if (argc != 2) {
        std::fprintf(stderr, "usage: catenae_tablegen_iir include/catenae/iir_tables.h\n");
        return 1;
    }
    std::FILE* f = std::fopen(argv[1], "w");
    if (f == nullptr) {
        std::fprintf(stderr, "cannot write %s\n", argv[1]);
        return 1;
    }
    std::fprintf(f, "%s", R"(/// @file iir_tables.h
/// @brief The recursive designs of the stages by 2 and by 3, the guard band filter and the frequency shifter.
///
/// The table generator, tools/tablegen/iir_tables.cpp, writes this header, which is never edited by hand:
/// `nonlinear_halfband_design`, `near_linear_halfband_design`, `nonlinear_thirdband_design` and
/// `near_linear_thirdband_design`, each `<A, PassNum, PassDen, Divisor>`, and `guard_band_cheby2_design`,
/// `guard_band_fir_design` and `guard_band_fir_q15_design`, each `<A, PassNum, PassDen, Order>`, each keyed
/// by its numbers: the profile's attenuation A and passband PassNum / PassDen, then a design divisor or an
/// order; and `hilbert_pair_design`, the frequency shifter's one pair. The nonlinear half-bands are Gazsi's
/// closed form (1985) as DspTap rewrites it (iir_design.h at 4b30a02), which the generator computes over
/// DspTap's libm-free math, both carried into tools/tablegen. The nonlinear third-bands, three paths, have no
/// closed form: the generator's own designer (tools/tablegen/iir_thirdband_design.h) fits them by least
/// squares on the stopband 1/3 +- f_pass, reweighted toward equal ripple in fixed counts (Lawson), over the
/// same math, and keeps the fewest sections that hold A + 1 dB. The near-linear third-bands are committed
/// rows of catenae's own (tools/reference/make_iir_thirdband_rows.py): path 0 a delay and two allpass paths
/// in second-order sections, the fewest multiplies and then the least delay that hold A + 1 dB. The Chebyshev
/// II designs are the bilinear prototype with DspTap's committed L-infinity gains (all 1) applied. The
/// frequency shifter's pair is Gazsi's half-band of order 17 at a band edge of 20/44100, its paths rotated by
/// a quarter of the rate, A(z^2) to A(-z^2), which makes them an allpass Hilbert pair (Regalia, Mitra and
/// Vaidyanathan 1988).
///
/// | Contract   |                                                                                                   |
/// |------------|---------------------------------------------------------------------------------------------------|
/// | Half-bands | nonlinear and near-linear: the four profiles' at the design divisors 1, 2, 4 and 8                |
/// | By 3       | nonlinear and near-linear, three paths: at the same sixteen keys                                  |
/// | Guard band | the Chebyshev II, the type II FIR and its Q15 rows, at the orders the guard band settings take    |
/// | Nonlinear  | Gazsi's closed form, computed by the generator over the carried libm-free math                    |
/// | Three-path | reweighted least squares on the stopband, in fixed counts: the fewest sections that hold A + 1 dB |
/// | Near by 3  | catenae's committed rows: the fewest multiplies, then the least delay, that hold A + 1 dB         |
/// | Chebyshev  | the bilinear prototype, each section at unity DC gain, ordered by pole radius                     |
/// | Hilbert    | the shifter's pair: the half-band of order 17 at 20/44100, rotated by a quarter of the rate       |
/// | Carried    | the near-linear half-bands and the FIRs: DspTap's committed rows (NOTICE.md)                      |
/// | Keys       | only what the generator wrote exists; any other key does not compile                              |
/// | Values     | in hexadecimal: every bit                                                                         |
///
/// Its requirements, @reqref{CAT-IIR-TABLES-001} to @reqref{CAT-IIR-TABLES-004}, are in
/// `requirements/iir_tables.sdoc`.
//
// Copyright 2026 Timothy Place
//
// Generated by tools/tablegen/iir_tables.cpp; regenerate with
//   catenae_tablegen_iir include/catenae/iir_tables.h

#ifndef CATENAE_IIR_TABLES_H
#define CATENAE_IIR_TABLES_H

#include <array>
#include <cstddef>

#include "catenae/namespace.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    template <unsigned AttenuationDb, unsigned PassNum, unsigned PassDen, unsigned Key>
    inline constexpr bool k_no_iir_table = false;

} // namespace detail


)");
    primary(f, "nonlinear_halfband_design", "Divisor", "A profile's nonlinear two-path half-band at a design divisor");
    primary(f, "near_linear_halfband_design", "Divisor",
            "A profile's near-linear two-path half-band at a design divisor");
    primary(f, "nonlinear_thirdband_design", "Divisor",
            "A profile's nonlinear three-path third-band at a design divisor");
    primary(f, "near_linear_thirdband_design", "Divisor",
            "A profile's near-linear three-path third-band at a design divisor");
    primary(f, "guard_band_cheby2_design", "Order", "The guard band filter's Chebyshev II at a profile's numbers");
    primary(f, "guard_band_fir_design", "Order", "The guard band filter's type II FIR at a profile's numbers");
    primary(f, "guard_band_fir_q15_design", "Order", "The guard band filter's type II FIR designed for Q15");
    nonlinear(f);
    near_linear(f);
    const bool designed = thirdband(f);
    near_linear_thirdband(f);
    cheby2(f);
    fir(f, catenae_tablegen::carried_fir_rows,
        sizeof catenae_tablegen::carried_fir_rows / sizeof catenae_tablegen::carried_fir_rows[0],
        "guard_band_fir_design", "in double");
    fir(f, catenae_tablegen::carried_fir_q15_rows,
        sizeof catenae_tablegen::carried_fir_q15_rows / sizeof catenae_tablegen::carried_fir_q15_rows[0],
        "guard_band_fir_q15_design", "designed for Q15");
    hilbert_pair(f);
    std::fprintf(f, "CATENAE_END_NAMESPACE\n\n#endif // CATENAE_IIR_TABLES_H\n");
    return std::fclose(f) == 0 && designed ? 0 : 1;
}

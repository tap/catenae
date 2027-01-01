// Copyright 2026 Timothy Place
//
// cost_rows.cpp: prints cost_rows.h, the constants cost.cpp designs from: eight cookbook specs, their rows
// in double (the double design's), their float words (the float design's), the svf's float rows of the same
// filters where it has the response, and a Butterworth of order 8's rows. On the host, so that the image
// cost.cpp makes links no formula of its own.
#include <string>

#include "rows_support.h"

// A float literal: %.9g, with a point where it has none.
std::string fl(double v) {
    char b[40];
    std::snprintf(b, sizeof b, "%.9g", v);
    std::string t(b);
    if (t.find_first_of(".en") == std::string::npos) t += ".0";
    return t + "f";
}

int main() {
    struct one { biquad_response r; svf_response s; double f, q, g, ref; bool everywhere; };
    const one all[8] = {{biquad_response::peaking, svf_response::bell, 0.001, 1.0, 6.0, 0.0, true},   {biquad_response::peaking, svf_response::bell, 0.02, 4.0, -9.0, 0.0, true},
                        {biquad_response::peaking, svf_response::bell, 0.2, 0.7, 12.0, 0.0, true},     {biquad_response::lowpass, svf_response::lowpass, 0.001, 0.7071, 0.0, 0.0, false},
                        {biquad_response::lowpass, svf_response::lowpass, 0.05, 2.0, 0.0, 0.0, false}, {biquad_response::highpass, svf_response::highpass, 0.01, 0.7071, 0.0, 0.5, false},
                        {biquad_response::notch, svf_response::notch, 0.1, 8.0, 0.0, 0.0, false},      {biquad_response::low_shelf, svf_response::low_shelf, 0.01, 0.7071, 6.0, 0.0, true}};
    std::printf("// Copyright 2026 Timothy Place\n//\n// Written by cost_rows.cpp: not edited.\n");
    std::printf("constexpr int k_count = 8;\n");
    std::printf("const catenae::biquad_spec k_specs[8] = {\n");
    for (const one& o : all) std::printf("    {static_cast<catenae::biquad_response>(%d), %.17g, %.17g, %.17g},\n", int(o.r), o.f, o.q, o.g);
    std::printf("};\nconst float k_svf_specs[8][4] = { // the svf response, frequency, Q, gain in dB\n");
    for (const one& o : all) std::printf("    {%d.0f, %s, %s, %s},\n", int(o.s), fl(o.f).c_str(), fl(o.q).c_str(), fl(o.g).c_str());
    std::printf("};\nconst double k_reference[8] = {");
    for (const one& o : all) std::printf("%.17g, ", o.ref);
    std::printf("};\nconst bool k_everywhere[8] = {");
    for (const one& o : all) std::printf("%s, ", o.everywhere ? "true" : "false");
    std::printf("};\nconst double k_rows[8][5] = {\n");
    for (const one& o : all) {
        const auto d = biquad_design<double>::from_spec(biquad_spec{o.r, o.f, o.q, o.g});
        const auto t = d->table()[0];
        std::printf("    {%.17g, %.17g, %.17g, %.17g, %.17g},\n", t[0], t[1], t[2], t[3], t[4]);
    }
    std::printf("};\nconst float k_words[8][5] = {\n");
    for (const one& o : all) {
        const auto d = biquad_design<float>::from_spec(biquad_spec{o.r, o.f, o.q, o.g});
        const auto t = d->table()[0];
        std::printf("    {%s, %s, %s, %s, %s},\n", fl(t[0]).c_str(), fl(t[1]).c_str(), fl(t[2]).c_str(), fl(t[3]).c_str(), fl(t[4]).c_str());
    }
    std::printf("};\nconst float k_svf_rows[8][5] = {\n");
    for (const one& o : all) {
        const auto d = svf_design<float, 1>::from_spec(svf_spec<float>{}.with_response(o.s).with_frequency(float(o.f)).with_q(float(o.q)).with_gain_db(float(o.g)));
        const auto t = d->rows()[0];
        std::printf("    {%s, %s, %s, %s, %s},\n", fl(t[0]).c_str(), fl(t[1]).c_str(), fl(t[2]).c_str(), fl(t[3]).c_str(), fl(t[4]).c_str());
    }
    std::printf("};\nconst double k_butterworth[4][5] = {\n");
    const auto b = butterworth_design<double, 8>::from_spec({0.02});
    for (const auto& t : b->table()) std::printf("    {%.17g, %.17g, %.17g, %.17g, %.17g},\n", t[0], t[1], t[2], t[3], t[4]);
    std::printf("};\nconst float k_butterworth_words[4][5] = {\n");
    const auto bf = butterworth_design<float, 8>::from_spec({0.02});
    for (const auto& t : bf->table()) std::printf("    {%s, %s, %s, %s, %s},\n", fl(t[0]).c_str(), fl(t[1]).c_str(), fl(t[2]).c_str(), fl(t[3]).c_str(), fl(t[4]).c_str());
    std::printf("};\n");
}

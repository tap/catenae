// The second audit's check of 6.4's clamp, "written so that a c that is not a number takes the
// range's lowest", under the flags a consumer's build may give a header. Throwaway;
// audit2_checks.py builds it with each compiler and flag and runs it.
#include <cmath>
#include <cstdio>
#include <cstring>

__attribute__((noinline)) float clamp(float c, float low, float high) {
    return !(c >= low) ? low : (c > high ? high : c);
}

int main() {
    volatile unsigned bits = 0x7fc00000u; // a quiet NaN, made of its bits so no flag folds it
    unsigned          word = bits;
    float             c;
    std::memcpy(&c, &word, sizeof c);
    const float got = clamp(c, 0.0002f, 0.98f);
    unsigned    out;
    std::memcpy(&out, &got, sizeof out);
    const bool is_nan = (out & 0x7f800000u) == 0x7f800000u && (out & 0x007fffffu) != 0u;
    if (is_nan) {
        std::printf("not a number comes through\n");
    }
    else {
        std::printf("%g\n", static_cast<double>(got));
    }
    return 0;
}

// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/second): warn.sh's control, a file the warning sets
// must refuse, so that a count of 0 for the header is seen to be a count: an equality of floating
// point, a cast in the old style and a conversion that narrows.

namespace sketch2_warnings {

    int control(float a, float b, long long c) noexcept;

    int control(float a, float b, long long c) noexcept {
        int n = c;
        return a == b ? (int)a : n;
    }

} // namespace sketch2_warnings

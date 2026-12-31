# Copyright 2026 Timothy Place
#
# cost.sh's counts as instructions a frame (64,000 frames a row), and over the float row of the same shape.
/^== / { key = $2 }
/ insns,/ {
    row = $1
    sub(/:$/, "", row)
    if (match(row, /_(f32|q4_27|q31|q15)$/)) {
        shape = substr(row, 1, RSTART - 1)
        format = substr(row, RSTART + 1)
        count[shape, format] = $2 / 64000
        if (!(shape in seen)) {
            seen[shape] = 1
            order[++rows] = shape
        }
    }
}
END {
    printf "%s, instructions a frame, and times the float row of the same shape: `convert` is the library's float between converts, `direct` the other form, `rounded` a level not carried, `own` q15's kernel\n%20s %9s %17s %17s %17s\n", key, "", "float", "Q4.27", "q31", "q15"
    for (i = 1; i <= rows; ++i) {
        like = order[i]
        sub(/_(convert|direct|rounded|own)_/, "_", like)
        base = count[like, "f32"]
        printf "%20s %9s", order[i], like == order[i] ? sprintf("%.1f", base) : ""
        split("q4_27 q31 q15", formats, " ")
        for (j = 1; j <= 3; ++j) {
            c = count[order[i], formats[j]]
            if (c > 0) {
                printf " %9.1f x %5.2f", c, c / base
            }
            else {
                printf "%18s", ""
            }
        }
        printf "\n"
    }
}

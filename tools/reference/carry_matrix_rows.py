#!/usr/bin/env python3
# Copyright 2026 Timothy Place and the catenae contributors
"""Writes tests/support/rational_matrix_rows.h: the coverage matrix's within-family rows, carried
from SampleRateTap (PLAN.md section 10, C7; CAT-RATIONAL-CHAIN-002).

SampleRateTap's rational/tests/coverage/matrix_rows.h at 4496888 (NOTICE.md), written there by its
tools/coverage/matrix.py, holds a row for every ordered pair of its fourteen rates: a chain per
attenuation tier (the 70 dB tier's, selected at economy and run at the three 70 dB profiles, and
the 120 dB tier's, selected at transparent), each stage's design divisor, and the exact MACs per
output frame per channel and latency in output frames at each profile. The maintainer chose to
carry the 92 rows within a family as data and pin them with catenae's own types; the 90 through
bridge arrive with it. No row within a family is flagged, so the flag is not carried.

    python3 tools/reference/carry_matrix_rows.py SampleRateTap/rational/tests/coverage/matrix_rows.h
    clang-format -i tests/support/rational_matrix_rows.h
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
OUT = ROOT / "tests" / "support" / "rational_matrix_rows.h"
PROFILES = ["super_economy", "economy", "balanced", "transparent"]


def ratio_of(name):
    m = re.fullmatch(r"up(\d+)", name)
    if m:
        return int(m.group(1)), 1
    m = re.fullmatch(r"down(\d+)", name)
    if m:
        return 1, int(m.group(1))
    m = re.fullmatch(r"ratio(\d+)over(\d+)", name)
    if m:
        return int(m.group(1)), int(m.group(2))
    raise SystemExit(f"not a stage of the vocabulary: {name}")


def groups(text):
    """The parenthesised groups and the bare fields of one ROW(...), in order."""
    fields, depth, cur = [], 0, ""
    for ch in text:
        if ch == "(" and depth == 0:
            depth, cur = 1, ""
            continue
        if ch == "(":
            depth += 1
        if ch == ")":
            depth -= 1
            if depth == 0:
                fields.append(("group", cur))
                cur = ""
                continue
        if depth == 0 and ch == ",":
            if cur.strip():
                fields.append(("field", cur.strip()))
            cur = ""
            continue
        cur += ch
    if cur.strip():
        fields.append(("field", cur.strip()))
    return fields


def stages(names, divisors):
    out = []
    for n, d in zip([x.strip() for x in names.split(",")], re.findall(r"d\((\d+), (\d+)\)", divisors)):
        if d[1] != "1":
            raise SystemExit(f"a fractional divisor within a family: {d}")
        out.append((*ratio_of(n), int(d[0])))
    return out


def main():
    src = pathlib.Path(sys.argv[1]).read_text()
    rows = []
    for line in src.splitlines():
        line = line.strip()
        if not line.startswith("ROW(") or "bridge" in line:
            continue
        body = line[len("ROW("):line.rindex(")")]
        f = groups(body)
        src_hz, dst_hz, flag = (x[1] for x in f[:3])
        if flag != "false":
            raise SystemExit(f"a flagged row within a family: {src_hz} -> {dst_hz}")
        econ = stages(f[3][1], f[4][1])
        trans = stages(f[5][1], f[6][1])
        nums = [int(x[1]) for x in f[7:]]
        if len(nums) != 16:
            raise SystemExit(f"row {src_hz} -> {dst_hz}: {len(nums)} numbers")
        rows.append((int(src_hz), int(dst_hz), econ, trans, [nums[i:i + 4] for i in range(0, 16, 4)]))
    if len(rows) != 92:
        raise SystemExit(f"{len(rows)} rows within a family, not 92")

    def stage_list(st):
        padded = st + [(0, 0, 0)] * (3 - len(st))
        return "{{" + ", ".join(f"{{{u}, {d}, {v}}}" for u, d, v in padded) + "}}"

    out = [
        "/// @file rational_matrix_rows.h",
        "/// @brief The coverage matrix's 92 rows within a family, carried from SampleRateTap",
        "/// (tests/test_rational_matrix.cpp, CAT-RATIONAL-CHAIN-002).",
        "// Copyright 2026 Timothy Place and the catenae contributors",
        "//",
        "// Written by tools/reference/carry_matrix_rows.py from SampleRateTap's",
        "// rational/tests/coverage/matrix_rows.h at 4496888, never edited by hand: each row's chain at",
        "// the 70 dB tier and at the 120 dB tier, a stage as L, M and its design divisor, and the exact",
        "// MACs per output frame per channel and latency in output frames at each profile.",
        "#ifndef CATENAE_TESTS_SUPPORT_RATIONAL_MATRIX_ROWS_H",
        "#define CATENAE_TESTS_SUPPORT_RATIONAL_MATRIX_ROWS_H",
        "",
        "#include <cstddef>",
        "#include <cstdint>",
        "",
        "namespace catenae_test {",
        "    namespace rational_matrix {",
        "",
        "        /// One stage of a row's chain: L, M and its design divisor; 0 past the chain's end.",
        "        struct stage {",
        "            std::uint32_t up;      ///< L",
        "            std::uint32_t down;    ///< M",
        "            std::uint32_t divisor; ///< its design divisor",
        "        };",
        "",
        "        /// What a row's chain costs at one profile, exactly.",
        "        struct cost {",
        "            std::uint64_t macs_num;    ///< MACs per output frame per channel, the numerator",
        "            std::uint64_t macs_den;    ///< and its denominator",
        "            std::uint64_t latency_num; ///< the latency in output frames, the numerator",
        "            std::uint64_t latency_den; ///< and its denominator",
        "        };",
        "",
        "        /// One ordered pair of rates within a family.",
        "        struct row {",
        "            std::uint32_t src_hz;        ///< the input rate",
        "            std::uint32_t dst_hz;        ///< the output rate",
        "            std::size_t   tier70_stages;  ///< the 70 dB tier's stages",
        "            stage         tier70[3];      ///< its chain",
        "            std::size_t   tier120_stages; ///< the 120 dB tier's stages",
        "            stage         tier120[3];     ///< its chain",
        "            cost          at[4];          ///< super_economy, economy, balanced (the 70 dB tier's",
        "                                          ///< chain); transparent (the 120 dB tier's)",
        "        };",
        "",
        "        /// The rows, in SampleRateTap's order.",
        f"        constexpr row rows[{len(rows)}] = {{",
    ]
    for s, d, econ, trans, costs in rows:
        cs = ", ".join("{" + ", ".join(str(n) for n in c) + "}" for c in costs)
        out.append(f"            {{{s}, {d}, {len(econ)}, {stage_list(econ)[1:-1]}, {len(trans)}, "
                   f"{stage_list(trans)[1:-1]}, {{{cs}}}}},")
    out += [
        "        };",
        "",
        "    } // namespace rational_matrix",
        "} // namespace catenae_test",
        "",
        "#endif // CATENAE_TESTS_SUPPORT_RATIONAL_MATRIX_ROWS_H",
    ]
    OUT.write_text("\n".join(out) + "\n")
    print(f"{OUT.relative_to(ROOT)}: {len(rows)} rows")


if __name__ == "__main__":
    main()

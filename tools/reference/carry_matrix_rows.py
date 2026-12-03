#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Writes tests/support/rational_matrix_rows.h and tests/support/bridge_matrix_rows.h: the coverage
matrix's rows, carried from SampleRateTap (PLAN.md section 10, C7; CAT-RATIONAL-CHAIN-002 and
CAT-BRIDGE-CHAIN-002).

SampleRateTap's rational/tests/coverage/matrix_rows.h at 4496888 (NOTICE.md), written there by its
tools/coverage/matrix.py, holds a row for every ordered pair of its fourteen rates: a chain per
attenuation tier (the 70 dB tier's, selected at economy and run at the three 70 dB profiles, and
the 120 dB tier's, selected at transparent), each stage's design divisor, and the exact MACs per
output frame per channel and latency in output frames at each profile. The maintainer chose to
carry the 92 rows within a family as data and pin them with catenae's own types; the 90 through
bridge arrived with it, each a chain of up to five stages, one of them bridge at a rate scale K
(the pair times 2^K, a fact of the row, not of catenae's type), a rational stage below the
chain's lower end at the design divisor 147/160. No row within a family is flagged, so their flag
is not carried; a row through bridge carries its flag (bridge's output at least twice the
chain's).

    python3 tools/reference/carry_matrix_rows.py SampleRateTap/rational/tests/coverage/matrix_rows.h
    clang-format -i tests/support/rational_matrix_rows.h tests/support/bridge_matrix_rows.h
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
OUT = ROOT / "tests" / "support" / "rational_matrix_rows.h"
OUT_BRIDGE = ROOT / "tests" / "support" / "bridge_matrix_rows.h"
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


def bridge_stages(names, divisors):
    """A chain through bridge: (L, M, divisor num, divisor den, K), bridge's divisor 0/1."""
    out = []
    for n, d in zip([x.strip() for x in names.split(",")], re.findall(r"d\((\d+), (\d+)\)", divisors)):
        m = re.fullmatch(r"bridge_(down|up)<(\d)>", n)
        if m:
            if d != ("0", "1"):
                raise SystemExit(f"bridge at a divisor: {d}")
            up, down = (147, 160) if m.group(1) == "down" else (160, 147)
            out.append((up, down, 0, 1, int(m.group(2))))
        else:
            out.append((*ratio_of(n), int(d[0]), int(d[1]), 0))
    if sum(1 for st in out if st[2] == 0) != 1:
        raise SystemExit(f"not one bridge: {names}")
    return out


def stages(names, divisors):
    out = []
    for n, d in zip([x.strip() for x in names.split(",")], re.findall(r"d\((\d+), (\d+)\)", divisors)):
        if d[1] != "1":
            raise SystemExit(f"a fractional divisor within a family: {d}")
        out.append((*ratio_of(n), int(d[0])))
    return out


def main():
    src = pathlib.Path(sys.argv[1]).read_text()
    rows, bridged = [], []
    for line in src.splitlines():
        line = line.strip()
        if not line.startswith("ROW("):
            continue
        body = line[len("ROW("):line.rindex(")")]
        f = groups(body)
        if "bridge" in line:
            nums = [int(x[1]) for x in f[7:]]
            if len(nums) != 16:
                raise SystemExit(f"row {f[0][1]} -> {f[1][1]}: {len(nums)} numbers")
            bridged.append((int(f[0][1]), int(f[1][1]), f[2][1] == "true", bridge_stages(f[3][1], f[4][1]),
                            bridge_stages(f[5][1], f[6][1]), [nums[i:i + 4] for i in range(0, 16, 4)]))
            continue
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
        "//",
        "// Copyright 2026 Timothy Place",
        "//",
        "// Written by tools/reference/carry_matrix_rows.py from SampleRateTap's",
        "// rational/tests/coverage/matrix_rows.h at 4496888, never edited by hand: each row's chain at",
        "// the 70 dB tier and at the 120 dB tier, a stage as L, M and its design divisor, and the exact",
        "// MACs per output frame per channel and latency in output frames at each profile.",
        "",
        "#ifndef CATENAE_TESTS_SUPPORT_RATIONAL_MATRIX_ROWS_H",
        "#define CATENAE_TESTS_SUPPORT_RATIONAL_MATRIX_ROWS_H",
        "",
        "#include <cstddef>",
        "#include <cstdint>",
        "",
        "namespace catenae_test {",
        "",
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
        "",
        "} // namespace catenae_test",
        "",
        "#endif // CATENAE_TESTS_SUPPORT_RATIONAL_MATRIX_ROWS_H",
    ]
    OUT.write_text("\n".join(out) + "\n")
    print(f"{OUT.relative_to(ROOT)}: {len(rows)} rows")
    write_bridge(bridged)


def write_bridge(rows):
    if len(rows) != 90:
        raise SystemExit(f"{len(rows)} rows through bridge, not 90")
    most = max(max(len(r[3]), len(r[4])) for r in rows)

    def stage_list(st):
        padded = st + [(0, 0, 0, 0, 0)] * (most - len(st))
        return "{" + ", ".join("{" + ", ".join(str(v) for v in x) + "}" for x in padded) + "}"

    out = [
        "/// @file bridge_matrix_rows.h",
        "/// @brief The coverage matrix's 90 rows through bridge, carried from SampleRateTap",
        "/// (tests/test_bridge_matrix.cpp, CAT-BRIDGE-CHAIN-002).",
        "//",
        "// Copyright 2026 Timothy Place",
        "//",
        "// Written by tools/reference/carry_matrix_rows.py from SampleRateTap's",
        "// rational/tests/coverage/matrix_rows.h at 4496888, never edited by hand: each row's chain at",
        "// the 70 dB tier and at the 120 dB tier, a stage as L, M, its design divisor and, for bridge,",
        "// its rate scale K, the row's flag, and the exact MACs per output frame per channel and latency",
        "// in output frames at each profile.",
        "",
        "#ifndef CATENAE_TESTS_SUPPORT_BRIDGE_MATRIX_ROWS_H",
        "#define CATENAE_TESTS_SUPPORT_BRIDGE_MATRIX_ROWS_H",
        "",
        "#include <cstddef>",
        "#include <cstdint>",
        "",
        "namespace catenae_test {",
        "",
        "    namespace bridge_matrix {",
        "",
        "        /// One stage of a row's chain; 0 past the chain's end.",
        "        struct stage {",
        "            std::uint32_t up;          ///< L",
        "            std::uint32_t down;        ///< M",
        "            std::uint32_t divisor_num; ///< its design divisor's numerator: 0 for bridge",
        "            std::uint32_t divisor_den; ///< and its denominator",
        "            std::uint32_t rate_scale;  ///< bridge's K: the pair times 2^K; 0 for the others",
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
        "        /// One ordered pair of rates across the families.",
        "        struct row {",
        "            std::uint32_t src_hz;         ///< the input rate",
        "            std::uint32_t dst_hz;         ///< the output rate",
        "            bool          flagged;        ///< bridge's output rate at least twice the chain's",
        "            std::size_t   tier70_stages;  ///< the 70 dB tier's stages",
        f"            stage         tier70[{most}];      ///< its chain",
        "            std::size_t   tier120_stages; ///< the 120 dB tier's stages",
        f"            stage         tier120[{most}];     ///< its chain",
        "            cost          at[4];          ///< super_economy, economy, balanced (the 70 dB tier's",
        "                                          ///< chain); transparent (the 120 dB tier's)",
        "        };",
        "",
        "        /// The rows, in SampleRateTap's order.",
        f"        constexpr row rows[{len(rows)}] = {{",
    ]
    for s, d, flag, econ, trans, costs in rows:
        cs = ", ".join("{" + ", ".join(str(n) for n in c) + "}" for c in costs)
        out.append(f"            {{{s}, {d}, {'true' if flag else 'false'}, {len(econ)}, {stage_list(econ)}, "
                   f"{len(trans)}, {stage_list(trans)}, {{{cs}}}}},")
    out += [
        "        };",
        "",
        "    } // namespace bridge_matrix",
        "",
        "} // namespace catenae_test",
        "",
        "#endif // CATENAE_TESTS_SUPPORT_BRIDGE_MATRIX_ROWS_H",
    ]
    OUT_BRIDGE.write_text("\n".join(out) + "\n")
    print(f"{OUT_BRIDGE.relative_to(ROOT)}: {len(rows)} rows")


if __name__ == "__main__":
    main()

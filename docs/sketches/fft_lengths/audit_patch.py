# The lead's check for the audit of docs/design/fft_lengths.md: section 6's rows applied to a copy of
# include/catenae as the table words them, and nothing else, the state the first pull request
# leaves fft.h in by section 12. Usage: python3 audit_patch.py ROOT OUT (writes OUT/catenae).
#
# Copyright 2026 Timothy Place
import pathlib
import shutil
import sys

root, out = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
dest = out / "catenae"
if dest.exists():
    shutil.rmtree(dest)
shutil.copytree(root / "include" / "catenae", dest)
path = dest / "fft.h"
text = path.read_text()
in_set = (
    "constexpr bool fft_in_new_set(std::size_t n) noexcept { // AUDIT: 2^k x 3, 5 or 15, a multiple of 8\n"
    "    if (n < 8u || n % 8u != 0u) { return false; }\n"
    "    while (n % 2u == 0u) { n /= 2u; }\n"
    "    return n == 3u || n == 5u || n == 15u;\n"
    "}\n\n\n"
)
edits = [
    ("/// Whether `make()` accepts n: a power of two from 4 to 2^20.", in_set + "/// Whether `make()` accepts n: a power of two from 4 to 2^20."),
    ("    return fft_supports(n) && n <= fft_max_table_size;",
     "    return (fft_supports(n) || fft_in_new_set(n)) && n <= fft_max_table_size; // AUDIT: section 6"),
    ("                return k_q15 ? n / 2u : 0u; // q15's block widened to Q2.29",
     "                return k_q15 || (std::is_floating_point<storage_t<S>>::value && fft_in_new_set(n)) ? n / 2u : 0u;"
     " // AUDIT: section 6"),
    ("    return n >= traits::k_min && n <= traits::k_max && (n & (n - 1u)) == 0u;",
     "    return n >= traits::k_min && n <= traits::k_max\n"
     "           && ((n & (n - 1u)) == 0u\n"
     "               || (traits::k_own && std::is_floating_point<storage_t<S>>::value && fft_in_new_set(n))); // AUDIT"),
]
for old, new in edits:
    assert text.count(old) == 1, old
    text = text.replace(old, new)
path.write_text(text)
print(f"patched {path}: fft_has_tables, fft_accepts and scratch_size as section 6 words them")

#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""The link-stage gates: no software double in a float image (D36, PLAN.md section 7.3), and no
allocator in the library's objects or a probe's (D22).

    scripts/link_gate.py [--nm TOOL] [--expect-refusal] [--maths] [--refuse REGEX]... IMAGE...
    scripts/link_gate.py --allocators [--nm TOOL | --dumpbin LINKER] [--expect-refusal] OBJECT...

-Wdouble-promotion catches a stray double at compile time but cannot see an explicit cast;
this sees what the linker kept. It runs on named probe images, one per float stage family,
each an audio path whose designs are tables or are made by a designer that works in float
(the first is C1's): the linked, garbage-collected image may contain none of the listed
software-double and double-libm symbols below. An image that links a designer that works in
double is outside the gate by definition, and since the designers are in the compiled core,
linking one is itself visible as a symbol. A designer that works in float is inside it: `svf`'s
is the first, and catenae_probe_svf_float_designer the image that links it.

The list is per ABI: the Arm EABI's run-time helpers (__aeabi_d*, the conversions to and from
double), libgcc's generic soft-double routines, and the double functions of the C math library
with newlib's internals beneath them. --expect-refusal inverts the verdict: the gate's own
test on a fixture that must be refused (bench/link_gate/).

--refuse REGEX refuses too every symbol a regular expression finds in it, mangled: a path an
image must not link. The FFT's transform at the lengths with a factor 3 or 5 is the first, which
an image transforming only by constant plans at powers of two leaves out (CAT-FFT-012); run with
--expect-refusal on an image that makes a plan at run time, the same pattern is shown to find the
path where it is.

--maths asks another question of an image, whether it calls the maths library, in either precision:
the double functions below, their float forms and newlib's internals of both are refused, and software
double is not, which a double path must link where the unit has none. The double filter bank's and band
meter's audio path is the first image it reads.

--allocators is the second gate, the library's "no heap": it reads the symbols that each object or
archive given leaves undefined, never a linked image's, so a C library's own start-up does not
count, and refuses `malloc`, `calloc`, `realloc`, `free`, `aligned_alloc` and every `operator new`
and `operator delete` (Itanium's `_Znw`, `_Zna`, `_Zdl` and `_Zda`, a Mach-O name's leading
underscore allowed, and MSVC's `??2@`, `??3@`, `??_U@` and `??_V@`). The placement forms allocate
nothing and are not refused. It reads with nm, or with `link /dump /symbols` where --dumpbin names
MSVC's linker. The link tests run it over the compiled core and the handler at each check level
(tests/link), and the probes' gate over the core and every probe's object (bench/CMakeLists.txt),
with --expect-refusal on the guide's strawman, which puts its strip on the heap.
"""
import argparse
import re
import shutil
import subprocess
import sys

# The Arm EABI's soft-double helpers and conversions (Run-time ABI for the Arm Architecture).
AEABI = {
    "__aeabi_dadd", "__aeabi_dsub", "__aeabi_drsub", "__aeabi_dmul", "__aeabi_ddiv", "__aeabi_dneg",
    "__aeabi_dcmpeq", "__aeabi_dcmplt", "__aeabi_dcmple", "__aeabi_dcmpge", "__aeabi_dcmpgt", "__aeabi_dcmpun",
    "__aeabi_cdcmpeq", "__aeabi_cdcmple", "__aeabi_cdrcmple",
    "__aeabi_d2f", "__aeabi_f2d", "__aeabi_d2iz", "__aeabi_d2uiz", "__aeabi_d2lz", "__aeabi_d2ulz",
    "__aeabi_i2d", "__aeabi_ui2d", "__aeabi_l2d", "__aeabi_ul2d",
}
# libgcc's generic soft-double routines (any target without double hardware).
LIBGCC = {
    "__adddf3", "__subdf3", "__muldf3", "__divdf3", "__negdf2", "__extendsfdf2", "__truncdfsf2",
    "__floatsidf", "__floatunsidf", "__floatdidf", "__floatundidf", "__fixdfsi", "__fixunsdfsi",
    "__fixdfdi", "__fixunsdfdi", "__eqdf2", "__nedf2", "__gedf2", "__gtdf2", "__ledf2", "__ltdf2",
    "__unorddf2", "__cmpdf2",
}
# The double functions of <cmath> (their float forms end in f and are allowed).
LIBM = {
    "sin", "cos", "tan", "asin", "acos", "atan", "atan2", "sinh", "cosh", "tanh", "asinh", "acosh", "atanh",
    "exp", "exp2", "expm1", "log", "log2", "log10", "log1p", "logb", "pow", "sqrt", "cbrt", "hypot",
    "floor", "ceil", "trunc", "round", "lround", "llround", "rint", "lrint", "llrint", "nearbyint",
    "fmod", "remainder", "remquo", "fma", "fmax", "fmin", "fdim", "ldexp", "frexp", "scalbn", "scalbln",
    "modf", "copysign", "nextafter", "erf", "erfc", "tgamma", "lgamma", "sincos",
}
# newlib's double internals beneath them (their float forms end in f).
INTERNAL = re.compile(r"^__(ieee754|kernel)_[a-z0-9_]+$")

# What allocates: the C library's allocators and every operator new and delete, as the Itanium
# ABI (an optional leading underscore for Mach-O) and MSVC decorate them.
ALLOCATORS = re.compile(r"^_?(malloc|calloc|realloc|free|aligned_alloc)$|^_?_Z(nw|na|dl|da)|^\?\?(2|3|_U|_V)@")
# The placement forms, which take the storage they are given: new(size, void*) and its delete.
PLACEMENT = re.compile(r"^_?_Zn[wa][jmy]Pv$|^_?_Zd[la]PvS_$|^\?\?(2|_U)@YAP[AE]*AX_KP[AE]*AX@Z$|"
                       r"^\?\?(3|_V)@YAXP[AE]*AX0@Z$")


def refused(name: str, extra: list[re.Pattern[str]], maths: bool) -> bool:
    if maths:
        return (name in LIBM or (name.endswith("f") and name[:-1] in LIBM) or bool(INTERNAL.match(name))
                or any(p.search(name) for p in extra))
    if name in AEABI or name in LIBGCC or name in LIBM:
        return True
    if any(p.search(name) for p in extra):
        return True
    return bool(INTERNAL.match(name)) and not name.endswith("f")


def symbols(nm: str, image: str) -> set[str]:
    out = subprocess.run([nm, image], check=True, capture_output=True, text=True).stdout
    return {parts[-1] for parts in (line.split() for line in out.splitlines()) if len(parts) >= 2}


def allocator(name: str) -> bool:
    return bool(ALLOCATORS.search(name)) and not PLACEMENT.search(name)


def undefined(nm: str, path: str) -> set[str]:
    """The symbols an object, or each object of an archive, references and does not define."""
    out = subprocess.run([nm, "-u", path], check=True, capture_output=True, text=True).stdout
    # One symbol a line, its name last; an archive's member is announced by a line ending in ':'.
    return {line.split()[-1] for line in out.splitlines() if line.strip() and not line.rstrip().endswith(":")}


def undefined_dumpbin(linker: str, path: str) -> set[str]:
    """As undefined(), read from MSVC's `link /dump /symbols`: an external symbol in section
    UNDEF, `... UNDEF notype () External | ??2@YAPEAX_K@Z (void * __cdecl operator new(...))`."""
    out = subprocess.run([linker, "/dump", "/symbols", path], check=True, capture_output=True, text=True).stdout
    return {line.split("|", 1)[1].split()[0] for line in out.splitlines()
            if " UNDEF " in line and "External" in line and "|" in line}


def find_nm(explicit: str | None) -> str:
    for name in (explicit, "arm-none-eabi-nm", "llvm-nm", "nm"):
        if name and shutil.which(name):
            return name
    raise SystemExit("no nm found")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("images", nargs="+")
    ap.add_argument("--nm", help="the nm of the image's toolchain (default: arm-none-eabi-nm)")
    ap.add_argument("--expect-refusal", action="store_true", help="pass only if every image is refused")
    ap.add_argument("--refuse", action="append", default=[], metavar="REGEX",
                    help="refuse too the symbols this regular expression finds (repeatable)")
    ap.add_argument("--maths", action="store_true",
                    help="refuse the maths library's functions in either precision, and no software double")
    ap.add_argument("--allocators", action="store_true",
                    help="the second gate: refuse an allocator that an object or archive leaves undefined")
    ap.add_argument("--dumpbin", metavar="LINKER", help="with --allocators, read with MSVC's `LINKER /dump`")
    args = ap.parse_args()
    if args.allocators:
        return allocators(args)
    extra = [re.compile(r) for r in args.refuse]
    nm = find_nm(args.nm)
    verdicts = []
    for image in args.images:
        found = sorted(s for s in symbols(nm, image) if refused(s, extra, args.maths))
        what = ("maths-library" if args.maths else "software-double or double-libm") + (" or refused" if extra else "")
        if found:
            print(f"{image}: REFUSED, {len(found)} {what} symbol(s): {', '.join(found)}")
        else:
            print(f"{image}: passes, no {what} symbol")
        verdicts.append(bool(found))
    if args.expect_refusal:
        return 0 if all(verdicts) else 1
    return 1 if any(verdicts) else 0


def allocators(args: argparse.Namespace) -> int:
    """The allocator gate: each object or archive alone, refused for any allocator it references."""
    if args.dumpbin:
        read = lambda path: undefined_dumpbin(args.dumpbin, path)
    else:
        nm = find_nm(args.nm)
        read = lambda path: undefined(nm, path)
    verdicts = []
    for path in args.images:
        found = sorted(s for s in read(path) if allocator(s))
        if found:
            print(f"{path}: REFUSED, {len(found)} allocator(s) referenced: {', '.join(found)}")
        else:
            print(f"{path}: passes, no allocator referenced")
        verdicts.append(bool(found))
    if args.expect_refusal:
        return 0 if all(verdicts) else 1
    return 1 if any(verdicts) else 0


if __name__ == "__main__":
    sys.exit(main())

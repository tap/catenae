# Copyright 2026 Timothy Place
"""Bounded freestanding probe matrix. Run with ziglang 0.13.0, pyelftools 0.32 and unicorn 2.1.4."""
import argparse
import csv
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
from elftools.elf.elffile import ELFFile
import unicorn as uc
from unicorn import arm_const as arm
from unicorn import arm64_const as a64
import ziglang

os.chdir(Path(__file__).resolve().parents[1])
root = Path(ziglang.__file__).parent
zig = str(root / "zig")
if (
    not __debug__
    or subprocess.check_output([zig, "version"], text=True).strip() != "0.13.0"
):
    raise SystemExit("Enable assertions and use ziglang 0.13.0")

flags = [
    "-std=c++17",
    "-Os",
    "-ffreestanding",
    "-fno-exceptions",
    "-fno-rtti",
    "-ffunction-sections",
    "-fdata-sections",
    "-nostdinc",
    "-I" + str(root / "lib/libcxx/include"),
    "-isystem",
    str(root / "lib/include"),
    "-D_LIBCPP_HAS_NO_VENDOR_AVAILABILITY_ANNOTATIONS",
    "-isystem",
    str(root / "lib/libcxxabi/include"),
    "-D_LIBCPP_HAS_NO_THREADS",
    "-D_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_NONE",
    "-Iinclude",
]
targets = [
    ("cortex_m0", "thumb-freestanding-eabi", "cortex_m0"),
    ("cortex_m0plus", "thumb-freestanding-eabi", "cortex_m0"),
    ("cortex_m4", "thumb-freestanding-eabi", "cortex_m4"),
    ("cortex_m4", "thumb-freestanding-eabihf", "cortex_m4"),
    ("cortex_m33", "thumb-freestanding-eabi", "cortex_m33"),
    ("cortex_m55", "thumb-freestanding-eabihf", None),
    ("generic", "aarch64-freestanding-none", "arm64"),
    ("generic", "aarch64_be-freestanding-none", "arm64"),
]
# Includes two octets which must be escaped in SLIP.
bits = 0x3FC0DB01
packet = b"/gain\0\0\0,f\0\0" + struct.pack(">I", bits)
bundle = b"#bundle\0" + struct.pack(">QI", 1, len(packet)) + packet
serial = (
    b"\xc0"
    + packet.replace(b"\xdb", b"\xdb\xdd").replace(b"\xc0", b"\xdb\xdc")
    + b"\xc0"
)


def inspect(image):
    symbols = image.get_section_by_name(".symtab")
    assert symbols
    helpers = []
    unresolved = []
    for sym in symbols.iter_symbols():
        name = sym.name
        if not name:
            continue
        if sym["st_shndx"] == "SHN_UNDEF":
            unresolved.append(name)
        assert not name.startswith(
            (
                "_Zn",
                "_Zd",
                "_ZTI",
                "_ZTV",
                "__cxa",
                "_GLOBAL__sub_I",
                "catenae",
                "_ZN7catenae",
            )
        ), name
        if sym["st_info"]["type"] == "STT_FUNC" and not name.startswith(
            ("_Z", "probe")
        ):
            assert name.startswith(("mem", "__aeabi_mem")), name
            helpers.append(name)
    total = 0
    writable = 0
    for section in image.iter_sections():
        if section["sh_flags"] & 2 and section.data_size:
            if section["sh_flags"] & 1:
                writable += section.data_size
            total += section.data_size
    assert not writable and not unresolved, (writable, unresolved)
    return [
        image.get_section_by_name(".text").data_size,
        total,
        writable,
        len(unresolved),
        " ".join(sorted(set(helpers))),
    ]


# Reuse the host probe translation units and keep their ABI. The word array
# is naturally aligned and target native. The packet always starts unaligned.
words = (bits, 0x80000000, 0xFFFFFFFF, 0x01234567)
transfers = {}
for operation in ("word", "write4", "read4"):
    for mode in ("manual", "cursor", "batch"):
        if mode == "batch" and operation == "word":
            continue
        source = "bench/word.cpp" if operation == "word" else "bench/transfer.cpp"
        options = [] if mode == "cursor" else ["-DGRIN_" + mode.upper()]
        if operation == "read4":
            options.append("-DGRIN_READ")
        transfers[operation + "_" + mode] = (source, options)


def native_words(work, short, little_endian):
    if not work.startswith(("write4_", "read4_")):
        return b"", b""
    native = struct.pack(("<" if little_endian else ">") + "4I", *words)
    if work.startswith("write4_"):
        return native, native
    fill = b"\x5a" * 16
    return fill, fill if short else native


def vectors(work, short):
    if work in transfers:
        wire = struct.pack(">4I", *words)
        if work.startswith("read4_"):
            return wire, wire
        size = 4 if work.startswith("word_") else 16
        fill = b"\xa5" * size
        return fill, fill if short else wire[:size]
    data = {
        "bundle": bundle,
        "slip": serial,
        "spi": struct.pack(">I", len(packet)) + packet,
    }.get(work, b"\xa5" * 16)
    expected = (
        packet
        if work in ("direct", "cursor", "prepared", "packet") and not short
        else data
    )
    return data, expected


def trace(image, model, work, short):
    if not model:
        return ["NA", "NA"]
    if model == "arm64":
        machine = uc.Uc(
            uc.UC_ARCH_ARM64,
            uc.UC_MODE_LITTLE_ENDIAN if image.little_endian else uc.UC_MODE_BIG_ENDIAN,
        )
        sp, lr, a, b, c, pc = (
            a64.UC_ARM64_REG_SP,
            a64.UC_ARM64_REG_LR,
            a64.UC_ARM64_REG_X0,
            a64.UC_ARM64_REG_X1,
            a64.UC_ARM64_REG_X2,
            a64.UC_ARM64_REG_PC,
        )
    else:
        machine = uc.Uc(uc.UC_ARCH_ARM, uc.UC_MODE_THUMB | uc.UC_MODE_MCLASS)
        machine.ctl_set_cpu_model(getattr(arm, "UC_CPU_ARM_" + model.upper()))
        sp, lr, a, b, c, pc = (
            arm.UC_ARM_REG_SP,
            arm.UC_ARM_REG_LR,
            arm.UC_ARM_REG_R0,
            arm.UC_ARM_REG_R1,
            arm.UC_ARM_REG_R2,
            arm.UC_ARM_REG_PC,
        )
    pages = set()
    for section in image.iter_sections():
        if section["sh_flags"] & 2 and section.data_size:
            origin = section["sh_addr"]
            for p in range(origin & ~4095, origin + section.data_size, 4096):
                if p not in pages:
                    machine.mem_map(p, 4096, uc.UC_PROT_READ | uc.UC_PROT_EXEC)
                    pages.add(p)
            machine.mem_write(origin, section.data())
    stop, top, addr = 0x10000000, 0x20010000, 0x30000001
    machine.mem_map(stop, 4096)
    machine.mem_map(top - 65536, 65536)
    machine.mem_map(addr - 1, 4096)
    data, expected = vectors(work, short)
    machine.mem_write(addr - 1, b"X" + data + b"Y")
    native, result = native_words(work, short, image.little_endian)
    aligned = addr + 127
    if native:
        machine.mem_write(aligned - 1, b"L" + native + b"R")
    for reg, value in [
        (sp, top),
        (lr, stop + int(model != "arm64")),
        (a, addr),
        (b, len(data) - int(short)),
        (c, aligned if native else bits),
    ]:
        machine.reg_write(reg, value)
    stats = [0, 0]

    def observe(vm, pc, size, user):
        stats[0] += 1
        stats[1] = max(stats[1], top - vm.reg_read(sp))

    machine.hook_add(uc.UC_HOOK_CODE, observe)
    machine.emu_start(image.header["e_entry"], stop, count=20000)
    assert machine.reg_read(pc) == stop
    assert machine.reg_read(a) == int(not short), (work, short, machine.reg_read(a))
    assert machine.mem_read(addr - 1, len(data) + 2) == b"X" + expected + b"Y"
    if native:
        assert machine.mem_read(aligned - 1, 18) == b"L" + result + b"R"
    return stats


def wasm(out, d, target, level, work):
    module = d / "probe.wasm"
    subprocess.run(
        [
            zig,
            "build-exe",
            *target,
            "-O",
            "ReleaseSmall",
            "-fno-entry",
            "--export=probe",
            "--export=__heap_base",
            "--export-memory",
            "--stack",
            "16384",
            "--initial-memory=131072",
            "--max-memory=131072",
            "--gc-sections",
            *(str(d / src) + ".o" for src in ("probe", "foundation", "osc", "framing")),
            "-femit-bin=" + str(module),
        ],
        check=True,
    )
    data, expected = vectors(work, False)
    native, result = native_words(work, False, True)
    subprocess.run(
        [
            "node",
            "embedded/wasm.mjs",
            str(module),
            data.hex(),
            expected.hex(),
            str(bits),
            native.hex(),
            result.hex(),
        ],
        check=True,
    )
    out.writerow([level, work, module.stat().st_size])


def run(out, d, cpu, triple, model, level):
    target = ["-target", triple, "-mcpu=" + cpu]
    cc = [zig, "c++", *target, *flags, "-DGRIN_AUDIT=" + str(level), "-c"]
    for src in ("foundation", "osc", "framing"):
        subprocess.run(
            cc + ["src/" + src + ".cpp", "-o", str(d / src) + ".o"], check=True
        )
    for work in workloads:
        source, options = transfers.get(
            work, ("embedded/probe.cpp", ["-DGRIN_" + work.upper()])
        )
        subprocess.run(
            cc + options + [source, "-o", str(d / "probe.o")],
            check=True,
        )
        if triple.startswith("wasm32-"):
            wasm(out, d, target, level, work)
            continue
        subprocess.run(
            [
                zig,
                "build-exe",
                *target,
                "-O",
                "ReleaseSmall",
                "-fno-strip",
                "-fentry=probe",
                "--gc-sections",
                *(
                    str(d / src) + ".o"
                    for src in ("probe", "foundation", "osc", "framing")
                ),
                "-femit-bin=" + str(d / "probe.elf"),
            ],
            check=True,
        )
        with open(d / "probe.elf", "rb") as file:
            image = ELFFile(file)
            out.writerow(
                [
                    cpu,
                    triple,
                    level,
                    work,
                    model or "none",
                    "zig-0.13.0-Os",
                    *inspect(image),
                    *trace(image, model, work, False),
                    *trace(image, model, work, True),
                ]
            )
            sys.stdout.flush()


out = csv.writer(sys.stdout, lineterminator="\n")
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--wasm", action="store_true")
parser.add_argument("--transfers", action="store_true")
args = parser.parse_args()
workloads = (
    transfers
    if args.transfers
    else ("direct", "cursor", "prepared", "packet", "bundle", "slip", "spi")
)
if args.wasm:
    out.writerow(["audit", "work", "module_bytes"])
    with tempfile.TemporaryDirectory() as d:
        for level in (0, 1):
            run(out, Path(d), "generic", "wasm32-freestanding-none", None, level)
    raise SystemExit(0)
out.writerow(
    [
        "cpu",
        "target",
        "audit",
        "work",
        "model",
        "build",
        "text",
        "alloc",
        "writable",
        "undefined",
        "helpers",
        "success_hooks",
        "success_stack",
        "short_hooks",
        "short_stack",
    ]
)
with tempfile.TemporaryDirectory() as d:
    for cpu, triple, model in targets:
        for level in (0, 1):
            run(out, Path(d), cpu, triple, model, level)

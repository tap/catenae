# Copyright 2026 Timothy Place
"""Reproduce with ziglang==0.13.0, unicorn==2.1.4, pyelftools==0.32."""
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
import ziglang

os.chdir(Path(__file__).resolve().parent.parent)
root = Path(ziglang.__file__).parent
zig = str(root / "zig")
assert subprocess.check_output([zig, "version"], text=True).strip() == "0.13.0"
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


def trace(image, cpu, work, short):
    machine = uc.Uc(uc.UC_ARCH_ARM, uc.UC_MODE_THUMB | uc.UC_MODE_MCLASS)
    machine.ctl_set_cpu_model(getattr(arm, "UC_CPU_ARM_" + cpu.upper()))
    machine.mem_map(0x10000, 0x40000)
    machine.mem_map(0x20000000, 0x10000)
    for section in image.iter_sections():
        if section["sh_flags"] & 2 and section.data_size:
            if section["sh_flags"] & 1:
                raise ValueError("unexpected writable section")
            machine.mem_write(section["sh_addr"], section.data())
    addr, words, top, stop = 0x20000001, 0x20000100, 0x2000FFF0, 0x40000
    count = 1 if work == "word" else 4
    values = [0x01234567, 0x89010203, 0x80808080, 0xFFFFFFFF][:count]

    def pack(order):
        return struct.pack(order + "I" * count, *values)

    input_bytes = pack(">") if work == "read4" else bytes(4 * count)
    input_words = bytes(4 * count) if work == "read4" else pack("<")
    machine.mem_write(addr, input_bytes)
    machine.mem_write(words, input_words)
    for reg, v in [
        (arm.UC_ARM_REG_SP, top),
        (arm.UC_ARM_REG_LR, stop | 1),
        (arm.UC_ARM_REG_R0, addr),
        (arm.UC_ARM_REG_R1, count * 4 - int(short)),
        (arm.UC_ARM_REG_R2, values[0] if count == 1 else words),
    ]:
        machine.reg_write(reg, v)
    stats = [0, 0]

    def observe(vm, pc, size, user):
        stats[0] += 1
        stats[1] = max(stats[1], top - vm.reg_read(arm.UC_ARM_REG_SP))

    machine.hook_add(uc.UC_HOOK_CODE, observe)
    machine.emu_start(image.header["e_entry"], stop, count=4096)
    assert machine.reg_read(arm.UC_ARM_REG_PC) == stop
    assert machine.reg_read(arm.UC_ARM_REG_R0) == int(not short)
    assert machine.mem_read(addr, 4 * count) == (input_bytes if short else pack(">"))
    assert machine.mem_read(words, 4 * count) == (input_words if short else pack("<"))
    return stats


out = csv.writer(sys.stdout, lineterminator="\n")
out.writerow(
    [
        "cpu",
        "work",
        "variant",
        "text_bytes",
        "success_hooks",
        "success_stack",
        "short_hooks",
        "short_stack",
    ]
)
with tempfile.TemporaryDirectory() as d:
    core, obj, elf = [
        str(Path(d) / name) for name in ["core.o", "probe.o", "probe.elf"]
    ]
    for cpu in ["cortex_m0", "cortex_m4", "cortex_m33", "cortex_m55"]:
        target = ["-target", "thumb-freestanding-eabi", "-mcpu=" + cpu]
        cc = [zig, "c++", *target, *flags, "-c"]
        subprocess.run(cc + ["src/foundation.cpp", "-o", core], check=True)
        for work in ["word", "write4", "read4"]:
            for variant in (
                ["manual", "cursor"]
                if work == "word"
                else ["manual", "cursor", "batch"]
            ):
                args = ["-DGRIN_MANUAL"] if variant == "manual" else []
                if variant == "batch":
                    args += ["-DGRIN_BATCH"]
                if work == "read4":
                    args += ["-DGRIN_READ"]
                src = "bench/word.cpp" if work == "word" else "bench/transfer.cpp"
                subprocess.run(cc + args + [src, "-o", obj], check=True)
                subprocess.run(
                    [
                        zig,
                        "build-exe",
                        *target,
                        "-O",
                        "ReleaseSmall",
                        "-fentry=probe",
                        "--gc-sections",
                        obj,
                        core,
                        "-femit-bin=" + elf,
                    ],
                    check=True,
                )
                with open(elf, "rb") as file:
                    e = ELFFile(file)
                    # Unicorn 2.1.4 has no M55 model.
                    stats = (
                        ["NA"] * 4
                        if cpu == "cortex_m55"
                        else trace(e, cpu, work, False) + trace(e, cpu, work, True)
                    )
                    out.writerow(
                        [
                            cpu,
                            work,
                            variant,
                            e.get_section_by_name(".text").data_size,
                            *stats,
                        ]
                    )
                    sys.stdout.flush()

#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""The byte stream the UART's receive interrupt is fed on the bare-metal legs (uart.cpp), written
as midi_stream.bin for QEMU's character device and as midi_stream.h for the program to compare
with, both into OUT_DIR.

  python3 make_midi_stream.py OUT_DIR

The stream: a program change after a bank select, notes under running status with a clock byte
inside one, a controller, pitch bend, an RPN gathered from four controllers, an NRPN, a SysEx of 40
bytes with a clock inside it, a song position, an active sensing byte, and notes on of velocity 0;
the whole repeated on channels 1 to 4. The stream's last note on, on channel 4, has a velocity of
80 and no note off after it, so the voice uart.cpp plays is left open when the stream ends. It is
380 bytes, and 92 packets once translated.
"""
import os
import sys


def stream():
    out = []
    for ch in range(4):
        out += [0xB0 | ch, 0, 1, 32, 2, 0xC0 | ch, 5]
        out += [0x90 | ch, 60, 100, 62, 0xF8, 90, 64, 80]
        out += [0xB0 | ch, 74, 64, 0xE0 | ch, 0x00, 0x40, 0xE0 | ch, 0x7F, 0x7F]
        out += [0xB0 | ch, 101, 0, 100, 0, 6, 2, 38, 0]
        out += [99, 1, 98, 8, 6, 0x7F, 38, 0x7F]
        out += [0xF0] + [(i * 7 + ch) & 0x7F for i in range(20)] + [0xF8] + [(i * 3) & 0x7F for i in range(20)] + [0xF7]
        out += [0xF2, 0x10, 0x20, 0xFE]
        out += [0x90 | ch, 60, 0, 62, 0, 64, 0 if ch < 3 else 80]
    return bytes(out)


def main():
    out_dir = sys.argv[1]
    data = stream()
    with open(os.path.join(out_dir, "midi_stream.bin"), "wb") as f:
        f.write(data)
    body = ",\n    ".join(", ".join(f"0x{b:02X}" for b in data[i:i + 16]) for i in range(0, len(data), 16))
    with open(os.path.join(out_dir, "midi_stream.h"), "w", encoding="utf-8") as f:
        f.write("// Written by tests/bare_metal/make_midi_stream.py: the bytes QEMU feeds the UART.\n"
                "#ifndef CATENAE_TESTS_MIDI_STREAM_H\n#define CATENAE_TESTS_MIDI_STREAM_H\n\n"
                "#include <array>\n#include <cstdint>\n\n"
                f"constexpr std::array<std::uint8_t, {len(data)}> midi_stream = {{\n    {body}}};\n\n"
                "#endif // CATENAE_TESTS_MIDI_STREAM_H\n")


if __name__ == "__main__":
    main()

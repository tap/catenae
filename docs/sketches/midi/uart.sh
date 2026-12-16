#!/bin/sh
# Copyright 2026 Timothy Place
# Throwaway (docs/sketches/midi): runs uart_main.cpp's image under QEMU with midi_stream.bin fed to
# the board's first UART through a file character device.
#   uart.sh KEY BUILD_DIR [IMAGE]      KEY: m4f, m4-softfp, m33 or m55; IMAGE midi_uart (the
#                                      default) or midi_uart_small
set -e
case "$1" in
    m4f|m4-softfp) machine=mps2-an386 ;;
    m33) machine=mps2-an505 ;;
    m55) machine=mps3-an547 ;;
    *) echo "uart.sh: KEY is m4f, m4-softfp, m33 or m55" >&2; exit 2 ;;
esac
exec timeout 120 qemu-system-arm -M "$machine" -display none -monitor none -semihosting \
    -chardev "file,id=midi,path=$2/uart_out.txt,input-path=$2/midi_stream.bin" -serial chardev:midi \
    -kernel "$2/${3:-midi_uart}"

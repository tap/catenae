#!/bin/sh
# Copyright 2026 Timothy Place
# build.sh NAME SOURCE [plain|san|audit|auditsan] : one of my programs over the library's Release build
# (or the audit build), the revised sketch's kernel and the default handler.
V=/tmp/claude-0/s/118044722914/scratchpad/pfir2/verify
R=/home/user/catenae
S=$R/docs/sketches/partitioned_fir/second
name=$1; src=$2; how=${3:-plain}; shift; shift; shift
LIB=$R/build; GEN=$R/build/generated/include; OPT="-O2"
case $how in
  san) OPT="-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all" ;;
  audit) LIB=/tmp/claude-0/s/118044722914/scratchpad/pfir/build-audit/catenae; GEN=$LIB/generated/include ;;
  auditsan) LIB=/tmp/claude-0/s/118044722914/scratchpad/pfir/build-audit/catenae; GEN=$LIB/generated/include
            OPT="-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all" ;;
esac
g++-13 -std=c++17 $OPT -Wall -Wextra -Wpedantic -Wshadow -fno-exceptions -fno-rtti -ffp-contract=off "$@" \
  -I$V/src -I$S -I$R/include -I$GEN $V/src/$src $S/partitioned_fir_kernel2.cpp $R/src/handler/trap.cpp \
  $LIB/libcatenae.a -o $V/bin/$name

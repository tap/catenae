#!/usr/bin/env bash
# Copyright 2026 Timothy Place and the catenae contributors
#
# Fetches the CMSIS-DSP release the CMSIS-DSP legs build against, and the CMSIS-Core it needs, each
# at a pinned commit (PLAN.md section 7.2: "CI fetches one pinned release"). catenae vendors
# neither (D28): a consumer brings its own copy as a CMake target, and this is the battery's.
#
#   scripts/fetch_cmsis.sh DIR
#
# DIR/CMSIS-DSP is CMSIS-DSP v1.18.0 and DIR/CMSIS_6 is CMSIS_6 v6.4.0, both Apache-2.0, fetched
# by commit and checked against it, so a moved tag fetches nothing. Prints the two CMake cache
# values the build takes on its last two lines:
#
#   CATENAE_CMSIS_DSP_SOURCE=<DIR>/CMSIS-DSP
#   CATENAE_CMSIS_CORE=<DIR>/CMSIS_6/CMSIS/Core
set -euo pipefail

dest="${1:?usage: $0 DIR}"

# name, repository, commit (the tag it is, for the reader)
pins=(
    "CMSIS-DSP https://github.com/ARM-software/CMSIS-DSP 4b6f26593e9d3b24a9bc93b3646a3a859238eae2" # v1.18.0
    "CMSIS_6 https://github.com/ARM-software/CMSIS_6 af1b110e46a1720349f6f125e386e126767699bd"     # v6.4.0
)

mkdir -p "$dest"
for pin in "${pins[@]}"; do
    read -r name url commit <<<"$pin"
    dir="$dest/$name"
    if [ ! -d "$dir/.git" ]; then
        git init -q "$dir"
        git -C "$dir" remote add origin "$url"
    fi
    if [ "$(git -C "$dir" rev-parse -q --verify HEAD 2>/dev/null || true)" != "$commit" ]; then
        git -C "$dir" fetch -q --depth 1 origin "$commit"
        git -C "$dir" checkout -q --detach FETCH_HEAD
    fi
    actual=$(git -C "$dir" rev-parse HEAD)
    if [ "$actual" != "$commit" ]; then
        echo "::error::$name is at $actual, not the pinned $commit"
        exit 1
    fi
done
echo "CATENAE_CMSIS_DSP_SOURCE=$(cd "$dest/CMSIS-DSP" && pwd)"
echo "CATENAE_CMSIS_CORE=$(cd "$dest/CMSIS_6/CMSIS/Core" && pwd)"

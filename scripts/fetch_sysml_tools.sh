#!/usr/bin/env bash
# Copyright 2026 Timothy Place
#
# Fetches the two tools the architecture model needs (scripts/check_model.py), each a pinned
# release checked against its SHA-256, so a moved release fetches nothing. catenae vendors
# neither.
#
#   scripts/fetch_sysml_tools.sh [--opensysml-only] DIR
#
# DIR/opensysml/sysml is OpenSysML v0.13.0's validator (Apache-2.0, a Go binary for linux-amd64,
# from its GitHub release; the digest is the one its sha256sums.txt publishes), which checks the
# model and exports it. DIR/plantuml/plantuml-mit-1.2026.10.jar is PlantUML's MIT-licensed jar
# (from Maven Central; the digest is the file's, its SHA-1 the one Maven Central publishes), which
# draws the views; it needs a Java runtime of 11 or later on PATH, and no graphviz. Prints the two
# environment values check_model.py reads on its last two lines:
#
#   CATENAE_OPENSYSML=<DIR>/opensysml/sysml
#   CATENAE_PLANTUML=<DIR>/plantuml/plantuml-mit-1.2026.10.jar
#
# --opensysml-only fetches the validator alone and prints its line alone, for a job that checks the
# model and draws no view.
set -euo pipefail

plantuml=yes
if [ "${1:-}" = --opensysml-only ]; then
    plantuml=no
    shift
fi
dest="${1:?usage: $0 [--opensysml-only] DIR}"
mkdir -p "$dest"
dest="$(cd "$dest" && pwd)"

opensysml_url=https://github.com/Open-MBEE/OpenSysML/releases/download/v0.13.0/sysml-linux-amd64.tar.gz
opensysml_sha256=d62166d9d2757c5a0e7e0ce589d44e922f96b0ad71e211a7d56aa4fdce161740
plantuml_url=https://repo1.maven.org/maven2/net/sourceforge/plantuml/plantuml-mit/1.2026.10/plantuml-mit-1.2026.10.jar
plantuml_sha256=b0387a5d8edf062a288017fa1b52aa1774ae6f7e90705194eaecff5ab8b80662

fetch() {
    local url="$1" sha256="$2" out="$3"
    # What this prints goes to stderr: stdout is the two lines a workflow appends to its
    # environment.
    if [ ! -f "$out" ] || ! echo "$sha256  $out" | sha256sum -c --quiet - >/dev/null 2>&1; then
        # Maven Central answers a burst of fetches with 429, once for six tries over 75 s on a
        # runner: nine tries (eight retries), each wait twice the last from 1 s, 255 s in all,
        # or what Retry-After asks, up to five minutes; a transfer slower than 1 KB/s for a
        # minute is a stall, and is tried again.
        curl -sSfL --retry 8 --retry-max-time 300 --speed-limit 1024 --speed-time 60 -o "$out.part" "$url"
        if ! echo "$sha256  $out.part" | sha256sum -c --quiet - >&2; then
            echo "::error::$url is not the pinned $sha256" >&2
            exit 1
        fi
        mv "$out.part" "$out"
    fi
}

mkdir -p "$dest/opensysml"
fetch "$opensysml_url" "$opensysml_sha256" "$dest/opensysml/sysml-linux-amd64.tar.gz"
tar -xzf "$dest/opensysml/sysml-linux-amd64.tar.gz" -C "$dest/opensysml" sysml-linux-amd64
mv "$dest/opensysml/sysml-linux-amd64" "$dest/opensysml/sysml"
chmod +x "$dest/opensysml/sysml"

if [ "$plantuml" = yes ]; then
    mkdir -p "$dest/plantuml"
    fetch "$plantuml_url" "$plantuml_sha256" "$dest/plantuml/plantuml-mit-1.2026.10.jar"
fi

echo "CATENAE_OPENSYSML=$dest/opensysml/sysml"
if [ "$plantuml" = yes ]; then
    echo "CATENAE_PLANTUML=$dest/plantuml/plantuml-mit-1.2026.10.jar"
fi

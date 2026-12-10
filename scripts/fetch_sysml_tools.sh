#!/usr/bin/env bash
# Copyright 2026 Timothy Place
#
# Fetches the two tools the architecture model needs (scripts/check_model.py), each a pinned
# release checked against its SHA-256, so a moved release fetches nothing. catenae vendors
# neither.
#
#   scripts/fetch_sysml_tools.sh DIR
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
set -euo pipefail

dest="${1:?usage: $0 DIR}"
mkdir -p "$dest"
dest="$(cd "$dest" && pwd)"

opensysml_url=https://github.com/Open-MBEE/OpenSysML/releases/download/v0.13.0/sysml-linux-amd64.tar.gz
opensysml_sha256=d62166d9d2757c5a0e7e0ce589d44e922f96b0ad71e211a7d56aa4fdce161740
plantuml_url=https://repo1.maven.org/maven2/net/sourceforge/plantuml/plantuml-mit/1.2026.10/plantuml-mit-1.2026.10.jar
plantuml_sha256=b0387a5d8edf062a288017fa1b52aa1774ae6f7e90705194eaecff5ab8b80662

fetch() {
    local url="$1" sha256="$2" out="$3"
    if [ ! -f "$out" ] || ! echo "$sha256  $out" | sha256sum -c --quiet - 2>/dev/null; then
        # Maven Central answered 429 to a burst of fetches for about a minute: five tries 15 s
        # apart outlast that.
        curl -sSfL --retry 5 --retry-delay 15 -o "$out.part" "$url"
        if ! echo "$sha256  $out.part" | sha256sum -c --quiet -; then
            echo "::error::$url is not the pinned $sha256"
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

mkdir -p "$dest/plantuml"
fetch "$plantuml_url" "$plantuml_sha256" "$dest/plantuml/plantuml-mit-1.2026.10.jar"

echo "CATENAE_OPENSYSML=$dest/opensysml/sysml"
echo "CATENAE_PLANTUML=$dest/plantuml/plantuml-mit-1.2026.10.jar"

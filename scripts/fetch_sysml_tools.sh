#!/usr/bin/env bash
# Copyright 2026 Timothy Place
#
# Fetches the two SysML v2 tools the architecture model's pilot runs (scripts/check_model.py), each
# a pinned release checked against its SHA-256, so a moved release fetches nothing. catenae
# vendors neither.
#
#   scripts/fetch_sysml_tools.sh DIR
#
# DIR/opensysml/sysml is OpenSysML v0.13.0's validator (Apache-2.0, a Go binary for linux-amd64,
# from its GitHub release; the digest is the one its sha256sums.txt publishes). DIR/pilot holds
# the OMG pilot implementation's interactive interpreter, jupyter-sysml-kernel 0.64.0 (EPL-2.0,
# a Java jar and the SysML v2 standard library, from conda-forge's noarch package); it needs a
# Java runtime of 21 or later on PATH. Prints the two environment values check_model.py reads on
# its last two lines:
#
#   CATENAE_OPENSYSML=<DIR>/opensysml/sysml
#   CATENAE_SYSML_PILOT=<jar>:<library>
set -euo pipefail

dest="${1:?usage: $0 DIR}"
mkdir -p "$dest"
dest="$(cd "$dest" && pwd)"

opensysml_url=https://github.com/Open-MBEE/OpenSysML/releases/download/v0.13.0/sysml-linux-amd64.tar.gz
opensysml_sha256=d62166d9d2757c5a0e7e0ce589d44e922f96b0ad71e211a7d56aa4fdce161740
pilot_url=https://conda.anaconda.org/conda-forge/noarch/jupyter-sysml-kernel-0.64.0-pyhd8ed1ab_0.conda
pilot_sha256=fd77326f125b48d8698cb5c1a56cf21680878f36d1246304836d4e85979c6e03

fetch() {
    local url="$1" sha256="$2" out="$3"
    if [ ! -f "$out" ] || ! echo "$sha256  $out" | sha256sum -c --quiet - 2>/dev/null; then
        curl -sSfL --retry 4 -o "$out.part" "$url"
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

mkdir -p "$dest/pilot"
fetch "$pilot_url" "$pilot_sha256" "$dest/pilot/jupyter-sysml-kernel.conda"
# A .conda is a zip holding the package as a zstd tar.
unzip -o -q "$dest/pilot/jupyter-sysml-kernel.conda" 'pkg-*.tar.zst' -d "$dest/pilot"
tar --zstd -xf "$dest"/pilot/pkg-*.tar.zst -C "$dest/pilot" share/jupyter/kernels/sysml
kernel="$dest/pilot/share/jupyter/kernels/sysml"

echo "CATENAE_OPENSYSML=$dest/opensysml/sysml"
echo "CATENAE_SYSML_PILOT=$kernel/jupyter-sysml-kernel-0.64.0-all.jar:$kernel/sysml.library"

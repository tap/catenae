#!/usr/bin/env bash
# Copyright 2026 Timothy Place
#
# Builds the published site (D46): the guide (mdBook) at its root, the reference (Doxygen)
# under api/ and the requirements (StrictDoc) under requirements/, into build-docs/site, with
# every warning an error and every internal link checked. Where the tree has print editions
# (guide/print/build.sh, as catenae's has: the guide's PDF and Getting started's), they are built
# too and put at the site's root, where the pages link to them. CI's docs job runs this and
# publishes build-docs/site from main.
#
#   scripts/build_site.sh        # needs mdbook (v0.4.40, as CI pins it), doxygen and strictdoc
#                                # (tools/strictdoc/requirements.txt) on PATH, and for the print
#                                # editions what guide/print/build.sh names (pandoc, typst, Inter)
#   scripts/build_site.sh DIR    # another tree's site, into DIR/build-docs/site: its requirements
#                                # (DIR/requirements, its own strictdoc_config.py, with those of each
#                                # tree its workshop.toml cites), its reference (DIR/docs/Doxyfile)
#                                # and its guide (DIR/guide), by this tree's scripts
#
# With CATENAE_TESTS naming the battery's images, separated by spaces or lines (one, as
# build/tests/catenae_tests, or all, as build/tests/catenae_test_images.txt lists them), the tests
# that cite a requirement of requirements/*.sdoc run first, each image into a report of its own,
# and each requirement's page lists their results. The images run CATENAE_SITE_JOBS at a time (4,
# as CI's CTest runs its tests), and one that fails fails the build.
set -euo pipefail
repo="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "${1:-$repo}"

rm -rf build-docs
mkdir -p build-docs

# The requirements, first: the reference links to them through the tag file StrictDoc writes.
# The report is an input of its own, outside requirements/, which StrictDoc reads apart from the
# repository's .gitignore (requirements/strictdoc_config.py).
inputs=(requirements)
# A tree whose tests cite another tree's requirements (its workshop.toml's [requirements] cited, each
# with the checkout that declares it) carries that tree's documents and grammar, copied into a folder
# of their own under build-docs/cited/, named for the checkout: StrictDoc refuses a marker whose
# requirement it has not read, and two inputs named requirements would share one folder of pages.
if [[ -f workshop.toml ]]; then
    while IFS= read -r checkout; do
        cited="build-docs/cited/$(basename "$checkout")"
        mkdir -p "$cited"
        cp "$checkout"/requirements/*.sdoc "$checkout"/requirements/*.sgra "$cited/"
    done < <(python3 -c '
import pathlib, sys, tomllib
root = pathlib.Path(".").resolve()
for cited in tomllib.loads(pathlib.Path("workshop.toml").read_text()).get("requirements", {}).get("cited", []):
    print((root / cited["checkout"]).resolve())')
    if [[ -d build-docs/cited ]]; then
        inputs+=(build-docs/cited)
    fi
fi
if [[ -n "${CATENAE_TESTS:-}" ]]; then
    mkdir -p build-docs/reports
    filter="$(python3 "$repo/scripts/check_requirements.py" --root . --gtest-filter)"
    jobs="${CATENAE_SITE_JOBS:-4}"
    running=()
    for image in $CATENAE_TESTS; do
        # An image that holds no citing test writes no report.
        cited=$("$image" --gtest_filter="$filter" --gtest_list_tests | grep -c '^  ' || true)
        if [[ "$cited" -gt 0 ]]; then
            "$image" --gtest_filter="$filter" \
                --gtest_output=xml:"build-docs/reports/$(basename "$image").gtest.junit.xml" >/dev/null &
            running+=("$!")
            if [[ "${#running[@]}" -ge "$jobs" ]]; then
                wait "${running[0]}" # the oldest; its status fails the build under set -e
                running=("${running[@]:1}")
            fi
        fi
    done
    for pid in "${running[@]+"${running[@]}"}"; do
        wait "$pid"
    done
    inputs+=(build-docs/reports)
fi
strictdoc export --config requirements/strictdoc_config.py --formats html,doxygen \
    --output-dir build-docs/strictdoc "${inputs[@]}" 2>&1 | tee build-docs/strictdoc.log
if grep -qiE '\b(warning|error)\b' build-docs/strictdoc.log; then
    echo "::error::StrictDoc reported a warning or an error"
    exit 1
fi
# StrictDoc's tag file names each page under html/; the site puts that folder at requirements/.
sed 's|<filename>html/|<filename>|' build-docs/strictdoc/doxygen/strictdoc.tag >build-docs/requirements.tag

# The reference. Doxygen's own WARN_AS_ERROR fails the run on any warning.
doxygen docs/Doxyfile

# The guide. mdBook reports a missing include or anchor as a warning and still exits 0, so
# its log is read: a warning or an error is a failure.
mdbook build guide 2>&1 | tee build-docs/mdbook.log
if grep -qiE '\b(warn|warning|error)\b' build-docs/mdbook.log; then
    echo "::error::mdbook reported a warning or an error (a stale include or anchor?)"
    exit 1
fi

# The print editions, where the tree has them: PDFs of the same pages, built by mdBook again with
# the print renderer, into build-docs/print.
if [[ -x guide/print/build.sh ]]; then
    guide/print/build.sh
fi

# One site: the guide at the root, the reference at /api/, the requirements at /requirements/,
# and the PDFs at the root beside the guide's pages.
mkdir -p build-docs/site
cp -r build-docs/guide/. build-docs/site/
if [[ -d build-docs/print ]]; then
    cp build-docs/print/*.pdf build-docs/site/
fi
cp -r build-docs/html/. build-docs/site/api/ 2>/dev/null || { mkdir -p build-docs/site/api && cp -r build-docs/html/. build-docs/site/api/; }
mkdir -p build-docs/site/requirements
cp -r build-docs/strictdoc/html/. build-docs/site/requirements/
# A site-absolute link is read against the path the guide says the site is served from.
base="$(python3 -c 'import tomllib; print(tomllib.load(open("guide/book.toml", "rb"))["output"]["html"]["site-url"])')"
python3 "$repo/scripts/check_links.py" build-docs/site --base "$base"
echo "site: build-docs/site ($(find build-docs/site -name '*.html' | wc -l) pages)"

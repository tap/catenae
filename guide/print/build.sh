#!/usr/bin/env bash
# Copyright 2026 Timothy Place
#
# Builds the two print editions, each a PDF on US Letter: the guide's, catenae-guide.pdf, and
# Getting started's, catenae-getting-started.pdf. mdBook runs with this directory's renderer,
# which writes each edition as one Markdown file; pandoc and Typst set each. Their code is the
# same compiled examples the site includes, since mdBook expands them before any renderer runs,
# and each title page names the tree it was built from. The site's build runs this and puts both
# PDFs at the site's root (scripts/build_site.sh), so CI builds them in docs.yml, publishes them
# with the site from main and keeps them as the run's artifact.
#
#   guide/print/build.sh [OUT_DIR]          from the repository root
#
# Needs mdbook (v0.4.40), pandoc (3.6.4, whose Typst writer it uses), typst (0.13.1), python3
# and the figures' font, Inter (Ubuntu's fonts-inter); MDBOOK, PANDOC and TYPST name the tools
# when they are not on PATH. The PDFs are written into build-docs/print unless OUT_DIR names
# another directory; PRINT_PREVIEW=PAGES (Typst's syntax, such as 1-4,120) writes those pages of
# the guide's as PNGs beside it.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
mdbook="${MDBOOK:-mdbook}"
pandoc="${PANDOC:-pandoc}"
typst="${TYPST:-typst}"
build="$root/build-docs/print"
out="${1:-$build}"
case "$out" in /*) ;; *) out="$PWD/$out" ;; esac

cd "$root"
rm -rf "$build"
mkdir -p "$build"

# mdBook with the print renderer added for this run alone: guide/book.toml keeps the HTML
# renderer only, so the site is built as it was. A warning (a stale include or anchor) fails.
MDBOOK_BUILD__BUILD_DIR="$build/book" \
MDBOOK_OUTPUT__PRINT__COMMAND="python3 $root/guide/print/backend.py" \
    "$mdbook" build guide 2>&1 | tee "$build/mdbook.log" >&2
if grep -qiE '\b(warn|warning|error)\b' "$build/mdbook.log"; then
    echo "::error::mdbook reported a warning or an error (a stale include or anchor?)" >&2
    exit 1
fi

# The tree the title page names.
built_from="$(git -C "$root" log -1 --format='%h, %cs' 2>/dev/null || echo "an unknown tree")"
if ! git -C "$root" diff --quiet -- guide examples tutorial bench docs/contracts 2>/dev/null; then
    built_from="$built_from, with local changes"
fi

# One edition: the renderer's Markdown file, the PDF's name and the title page's second line.
edition() {
    local source="$1" name="$2" subtitle="$3"
    "$pandoc" "$source.md" \
        --from markdown+pipe_tables+inline_notes+strikeout-smart \
        --to typst \
        --template "$root/guide/print/template.typ" \
        --toc --toc-depth=2 \
        --columns=1000 \
        --metadata title="catenae" \
        --metadata subtitle="$subtitle" \
        --metadata author="Timothy Place and the catenae contributors" \
        --metadata date="Built from $built_from" \
        --variable papersize=us-letter \
        --output "$source.typ"
    "$typst" compile --root "$build/book/print" "$source.typ" "$out/$name.pdf" 2>&1 | tee "$build/$source.typst.log" >&2
    if grep -qiE '\b(warning|error)\b' "$build/$source.typst.log"; then
        echo "::error::typst reported a warning or an error in $name" >&2
        exit 1
    fi
    echo "print edition: $out/$name.pdf ($(stat -c %s "$out/$name.pdf") bytes)" >&2
}

mkdir -p "$out"
cd "$build/book/print"
edition book catenae-guide "Chainable Audio Transforms for Embedded, Native and Accelerated Environments"
edition getting_started catenae-getting-started "Getting started"

if [ -n "${PRINT_PREVIEW:-}" ]; then
    "$typst" compile --root "$build/book/print" --format png --ppi 110 --pages "$PRINT_PREVIEW" \
        book.typ "$out/page-{p}.png"
    echo "preview: pages $PRINT_PREVIEW of the guide's beside the PDFs" >&2
fi

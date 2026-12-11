#!/usr/bin/env bash
# Copyright 2026 Timothy Place
#
# Builds the guide's print edition, a PDF on US Letter: mdBook with this directory's renderer,
# one Markdown file, pandoc, Typst. Its code is the same compiled examples the site includes,
# since mdBook expands them before any renderer runs, and its title page names the tree it was
# built from. CI builds it in docs.yml and keeps it as the run's artifact; it is not published.
#
#   guide/print/build.sh [OUT.pdf]          from the repository root
#
# Needs mdbook (v0.4.40), pandoc (3.6.4, whose Typst writer it uses), typst (0.13.1), python3
# and the figures' font, Inter (Ubuntu's fonts-inter); MDBOOK, PANDOC and TYPST name the tools
# when they are not on PATH. The PDF is build-docs/print/catenae.pdf unless OUT names another;
# PRINT_PREVIEW=PAGES (Typst's syntax, such as 1-4,120) writes those pages as PNGs beside it.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
mdbook="${MDBOOK:-mdbook}"
pandoc="${PANDOC:-pandoc}"
typst="${TYPST:-typst}"
build="$root/build-docs/print"
out="${1:-$build/catenae.pdf}"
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
if ! git -C "$root" diff --quiet -- guide examples docs/contracts 2>/dev/null; then
    built_from="$built_from, with local changes"
fi

cd "$build/book/print"
"$pandoc" book.md \
    --from markdown+pipe_tables+inline_notes+strikeout-smart \
    --to typst \
    --template "$root/guide/print/template.typ" \
    --toc --toc-depth=2 \
    --columns=1000 \
    --metadata title="catenae" \
    --metadata subtitle="Chainable Audio Transforms for Embedded, Native and Accelerated Environments" \
    --metadata author="Timothy Place and the catenae contributors" \
    --metadata date="Built from $built_from" \
    --variable papersize=us-letter \
    --output book.typ
"$typst" compile --root "$build/book/print" book.typ "$out" 2>&1 | tee "$build/typst.log" >&2
if grep -qiE '\b(warning|error)\b' "$build/typst.log"; then
    echo "::error::typst reported a warning or an error" >&2
    exit 1
fi
echo "print edition: $out ($(stat -c %s "$out") bytes)" >&2

if [ -n "${PRINT_PREVIEW:-}" ]; then
    "$typst" compile --root "$build/book/print" --format png --ppi 110 --pages "$PRINT_PREVIEW" \
        book.typ "$(dirname "$out")/page-{p}.png"
    echo "preview: pages $PRINT_PREVIEW beside the PDF" >&2
fi

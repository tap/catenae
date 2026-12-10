#!/usr/bin/env bash
# Copyright 2026 Timothy Place
#
# Builds the published site (D46): the guide (mdBook) at its root, the reference (Doxygen)
# under api/, the requirements (StrictDoc) under requirements/, the architecture model's views
# under architecture/ and the design notebooks under design/, into build-docs/site, with every
# warning an error and every internal link checked. CI's docs job runs this and publishes
# build-docs/site from main.
#
#   scripts/build_site.sh        # needs mdbook (v0.4.40, as CI pins it), doxygen and strictdoc
#                                # (tools/strictdoc/requirements.txt) on PATH
#
# The views are drawn when CATENAE_OPENSYSML names OpenSysML's validator and CATENAE_PLANTUML
# PlantUML's jar, as scripts/fetch_sysml_tools.sh prints them, with a Java runtime on PATH:
# scripts/check_model.py reads the model through OpenSysML's export and PlantUML draws it. On CI
# they are required; elsewhere the section is left out without them.
#
# The design notebooks are rendered, not executed, when CATENAE_NOTEBOOK_PYTHON names the Python of
# notebooks/requirements.txt's environment, whose nbconvert scripts/render_design.py uses. On CI it
# is required; elsewhere the section is left out without it.
#
# With CATENAE_TESTS naming the battery's images, separated by spaces or lines (one, as
# build/tests/catenae_tests, or all, as build/tests/catenae_test_images.txt lists them), the tests
# that cite a requirement of requirements/*.sdoc or a unit of a design notebook run first, each
# image into a report of its own, each requirement's page lists the results of the tests that cite
# it, and the report's own page lists every result, a test that cites only units among them.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."

rm -rf build-docs
mkdir -p build-docs

# The requirements, first: the reference links to them through the tag file StrictDoc writes.
# The report is an input of its own, outside requirements/, which StrictDoc reads apart from the
# repository's .gitignore (requirements/strictdoc_config.py).
inputs=(requirements)
if [[ -n "${CATENAE_TESTS:-}" ]]; then
    mkdir -p build-docs/reports
    filter="$(python3 scripts/check_requirements.py --gtest-filter)"
    for image in $CATENAE_TESTS; do
        # An image that holds no citing test writes no report.
        cited=$("$image" --gtest_filter="$filter" --gtest_list_tests | grep -c '^  ' || true)
        if [[ "$cited" -gt 0 ]]; then
            "$image" --gtest_filter="$filter" \
                --gtest_output=xml:"build-docs/reports/$(basename "$image").gtest.junit.xml" >/dev/null
        fi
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

# One site: the guide at the root, the reference at /api/, the requirements at /requirements/,
# the architecture at /architecture/.
mkdir -p build-docs/site
cp -r build-docs/guide/. build-docs/site/
cp -r build-docs/html/. build-docs/site/api/ 2>/dev/null || { mkdir -p build-docs/site/api && cp -r build-docs/html/. build-docs/site/api/; }
mkdir -p build-docs/site/requirements
cp -r build-docs/strictdoc/html/. build-docs/site/requirements/
if [[ -n "${CATENAE_OPENSYSML:-}" && -n "${CATENAE_PLANTUML:-}" ]]; then
    python3 scripts/check_model.py --opensysml "$CATENAE_OPENSYSML" --plantuml "$CATENAE_PLANTUML" \
        --views build-docs/site/architecture
    rm build-docs/site/architecture/*.puml
elif [[ -n "${CI:-}" ]]; then
    echo "::error::CATENAE_OPENSYSML or CATENAE_PLANTUML is not set, so the architecture's views cannot be drawn"
    exit 1
else
    echo "build_site: CATENAE_OPENSYSML or CATENAE_PLANTUML is not set, so the site has no architecture/ section"
fi
if [[ -n "${CATENAE_NOTEBOOK_PYTHON:-}" ]]; then
    "$CATENAE_NOTEBOOK_PYTHON" scripts/render_design.py build-docs/site/design
elif [[ -n "${CI:-}" ]]; then
    echo "::error::CATENAE_NOTEBOOK_PYTHON is not set, so the design notebooks cannot be rendered"
    exit 1
else
    echo "build_site: CATENAE_NOTEBOOK_PYTHON is not set, so the site has no design/ section"
fi
python3 scripts/check_links.py build-docs/site
echo "site: build-docs/site ($(find build-docs/site -name '*.html' | wc -l) pages)"

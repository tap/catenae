# Copyright 2026 Timothy Place
"""StrictDoc's configuration for catenae's requirements.

    strictdoc export --config requirements/strictdoc_config.py --formats html,doxygen \
        --output-dir build-docs/strictdoc requirements build-docs/reports

Run from the repository's root, as scripts/build_site.sh does. The first input is this folder,
whose documents are the requirements; the second, a folder holding a GoogleTest report for each
of the battery's images (`<image>.gtest.junit.xml`), is optional, and with it each requirement
lists the results of the tests that cite it. The second is an input of its own because StrictDoc skips
every path the repository's `.gitignore` names under the first, `build*/` among them. The tests
are read for their `@relation` markers from the repository's root, which is relative to the
first input. StrictDoc writes the pages under `html/` and, under `doxygen/`, the tag file
through which `@reqref` in a header links to a requirement. The version is pinned in
tools/strictdoc/requirements.txt.
"""
from strictdoc.core.project_config import ProjectConfig


def create_config() -> ProjectConfig:
    return ProjectConfig(
        project_title="catenae requirements",
        project_features=[
            "REQUIREMENT_TO_SOURCE_TRACEABILITY",
            "TABLE_SCREEN",
            "TRACEABILITY_SCREEN",
            "DEEP_TRACEABILITY_SCREEN",
            "TRACEABILITY_MATRIX_SCREEN",
        ],
        source_root_path="..",
        include_source_paths=["/tests/**"],
        # Every document on one page: a large one is otherwise split into script chunks loaded
        # on demand, whose anchors the site's link check, which reads each page's HTML, cannot
        # see, the test report's above all.
        lazy_document_loading_threshold=0,
    )

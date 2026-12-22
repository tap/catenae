<!-- Copyright 2026 Timothy Place -->

# OSC review response, 21 December 2026

Dispositions for the [review](2026-12-21-osc-design.md). These are proposed
engineering responses. Open items stay gates on the relevant production PR.

| ID | Disposition and check |
|---|---|
| A1 | Corrected both test oracles. Preserve the 16 and 36 cases. Require external framing to identify the complete root. Never infer original grouping from structural validity. |
| A2 | Keep a local candidate and commit once. Restrict delivery to one flat group. O4 must demonstrate packet-level reservation or explicitly keep the restriction. |
| A3 | Require a size type of at least 32 bits for this sketch. Compare wire counts at full width before converting in production. Retain the all-ones regression and test narrow targets in O8. |
| A4 | Reject ambiguous routes and keep declarations trusted for the experiment. O5 must validate declarations, pattern syntax, finite values and parameter domains before dispatch. |
| A5 | Require exclusive immutable access through both passes. Transfer only owned words. O6 needs queue reuse, producer lifetime and thread sanitizer tests. |
| A6 | Keep ceiling arithmetic, stable insertion and half-open blocks. Require an era-aware anchor and tests for stale mappings and drift before supporting network time. |
| A7 | Reject whole groups on saturation for now. Compare reserved urgent capacity with a single shared calendar under burst traces. Expose separate late, intake and calendar counters. |
| A8 | Keep exact dispatch only. Bound and preflight all expansions before publication. Test a last-match overflow and long shared prefixes against an independent matcher. |
| A9 | Retain the two reader paths for further measurement. No target or throughput claim beyond the recorded workloads. Require linked target measurements and code-size scaling. |
| A10 | Retain the reference as an optional external test. Extend to independent blob, array, string, extension and nested vectors and run sustained fuzzing before release. |

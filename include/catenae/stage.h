/// @file stage.h
/// @brief What a stage is written with, in one include: the chain, the ports, the ratio, the
/// span, the stage's traits, the sample formats and the checks.
///
/// | Contract  |                                                                                |
/// |-----------|--------------------------------------------------------------------------------|
/// | For       | the author of a stage: a header that defines one includes this and whatever    |
/// |           | else it uses (a design, a kernel), and nothing of the vocabulary by name       |
/// | Brings    | `chain.h` (so that `a | b` composes what the header declares), `check.h`,      |
/// |           | `namespace.h` (the macros that open and close catenae's namespace),            |
/// |           | `narrow.h` (the conversions to an integer type a fixed-point stage makes),     |
/// |           | `one_to_one.h` (what a frame-by-frame stage inherits), `port.h`, `ratio.h`,    |
/// |           | `sample_format.h`, `sample_traits.h` (a fixed format's coefficient and         |
/// |           | accumulator types), `span.h`, `stage_traits.h`, `table_view.h` (what a stage   |
/// |           | holds a caller's table by)                                                     |
/// | Standard  | `<algorithm>`, `<array>`, `<cstddef>`, `<cstdint>`, `<cstring>`, `<limits>`,   |
/// |           | `<type_traits>` and `<utility>`, named here so that a stage's header need not  |
/// |           | name them: a promise of this header, on every compiler, not an accident of     |
/// |           | one standard library. `<cmath>` is not among them: a stage that calls the      |
/// |           | maths library says so itself                                                   |
/// | Not       | any stage, design, junction or analyzer: `catenae/catenae.h` is everything     |
/// | Rationale | PLAN.md section 11.2; the audit of 2026-12-01's review of ergonomics           |
// Copyright 2026 Timothy Place and the catenae contributors
#ifndef CATENAE_STAGE_H
#define CATENAE_STAGE_H

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <type_traits>
#include <utility>

#include "catenae/chain.h"
#include "catenae/check.h"
#include "catenae/namespace.h"
#include "catenae/narrow.h"
#include "catenae/one_to_one.h"
#include "catenae/port.h"
#include "catenae/ratio.h"
#include "catenae/sample_format.h"
#include "catenae/sample_traits.h"
#include "catenae/span.h"
#include "catenae/stage_traits.h"
#include "catenae/table_view.h"

#endif // CATENAE_STAGE_H

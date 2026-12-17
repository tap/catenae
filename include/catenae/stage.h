/// @file stage.h
/// @brief What a stage is written with, in one include: the chain, the ports, the traits and the checks.
///
/// A header that defines a stage includes this one and whatever else it uses (a design, a
/// kernel), and nothing of the vocabulary by name. It brings `chain.h`, so that `a | b` composes
/// what the header declares; `check.h`; `ieee_fields.h`, a float's fields in its bits; `made.h`
/// and `with.h`, what a stage's `from_spec()` and a spec's setters are each written in a line of;
/// `namespace.h`, the macros that open and close catenae's namespace; `narrow.h`, the conversions
/// to an integer type a fixed-point stage makes; `one_to_one.h`, what a frame-by-frame stage
/// inherits; `port.h`, `ratio.h` and `sample_format.h`; `sample_traits.h`, a fixed format's
/// coefficient and accumulator types; `shift.h`, the shifts of a signed value; `span.h` and
/// `stage_traits.h`; and `table_view.h`, what a stage holds a caller's table by. It
/// names `<algorithm>`, `<array>`, `<cstddef>`, `<cstdint>`, `<cstring>`, `<limits>`,
/// `<type_traits>` and `<utility>` too, so that a stage's header need not: a promise of this
/// header, on every compiler, not an accident of one standard library. `<cmath>` is not among
/// them: a stage that calls the maths library says so itself.
///
/// | Contract |                                                                                               |
/// |----------|-----------------------------------------------------------------------------------------------|
/// | For      | the author of a stage: a header that defines one includes this, and nothing of the vocabulary |
/// | Brings   | the chain, ports, ratio, span, traits, formats, checks, `narrow`, `one_to_one`, `table_view`, |
/// |          | the shifts of a signed value and `ieee_fields`                                                |
/// | Writing  | `made`, a `from_spec()` in a line, and `with`, a `with_<member>()` in a line                  |
/// | Standard | eight standard headers a stage commonly names; `<cmath>` is not among them                    |
/// | Not      | any stage, design, junction or analyzer: `catenae/catenae.h` is everything                    |
//
// Copyright 2026 Timothy Place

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
#include "catenae/ieee_fields.h"
#include "catenae/made.h"
#include "catenae/namespace.h"
#include "catenae/narrow.h"
#include "catenae/one_to_one.h"
#include "catenae/port.h"
#include "catenae/ratio.h"
#include "catenae/sample_format.h"
#include "catenae/sample_traits.h"
#include "catenae/shift.h"
#include "catenae/span.h"
#include "catenae/stage_traits.h"
#include "catenae/table_view.h"
#include "catenae/with.h"

#endif // CATENAE_STAGE_H

/// @file stage.h
/// @brief What a stage is written with, in one include: the chain, the ports, the ratio, the
/// span, the stage's traits, the sample formats and the checks.
///
/// | Contract  |                                                                                |
/// |-----------|--------------------------------------------------------------------------------|
/// | For       | the author of a stage: a header that defines one includes this and whatever   |
/// |           | else it uses (a design, a kernel), and nothing of the vocabulary by name      |
/// | Brings    | `chain.h` (so that `a | b` composes what the header declares), `check.h`,     |
/// |           | `port.h`, `ratio.h`, `sample_format.h`, `span.h`, `stage_traits.h`             |
/// | Not       | any stage, design, junction or analyzer: `catenae/catenae.h` is everything    |
/// | Rationale | PLAN.md section 11.2; the audit of 2026-12-01's review of ergonomics          |
// Copyright 2026 Timothy Place and the catenae contributors
#ifndef CATENAE_STAGE_H
#define CATENAE_STAGE_H

#include "catenae/chain.h"
#include "catenae/check.h"
#include "catenae/port.h"
#include "catenae/ratio.h"
#include "catenae/sample_format.h"
#include "catenae/span.h"
#include "catenae/stage_traits.h"

#endif // CATENAE_STAGE_H

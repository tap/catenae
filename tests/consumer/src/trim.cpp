/// @file trim.cpp
/// @brief The outside library's compiled code: a trim's word.
//
// Copyright 2026 Timothy Place

#include "outside/trim.h"

OUTSIDE_BEGIN_NAMESPACE


std::int32_t trim_word(std::int64_t sixty_fourths) noexcept {
    catenae::check_audit(sixty_fourths >= 0 && sixty_fourths <= 64, catenae::check::invariant);
    return catenae::narrow<std::int32_t>(sixty_fourths);
}


OUTSIDE_END_NAMESPACE

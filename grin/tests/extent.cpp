// Copyright 2026 Timothy Place
#include "grin/foundation.h"
#if defined(GRIN_NEGATIVE)
static_assert(grin::field_extent<0x7ffffffdU>::padded > 0U);
#else
static_assert(grin::field_extent<0x7ffffffcU>::padded == 0x7ffffffcU);
#endif

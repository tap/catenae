// The revised transform's frames (docs/design/fft_lengths.md, section 5.3 as revised): the engine
// of inplace.h instantiated in float and double, for measure.sh stack to compile with the core's
// flags, -fstack-usage and the GCC legs' -Wstack-usage=512 (tools/warnings/gcc-library.txt).
//
// Copyright 2026 Timothy Place
//
// Throwaway evidence, as docs/sketches/config-state/ is.

#include "inplace.h"

template struct sketch::inplace_engine<float>;
template struct sketch::inplace_engine<double>;

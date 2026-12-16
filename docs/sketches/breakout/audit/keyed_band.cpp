// The lead's check of the audit's finding on the multiband compressor: a keyed compressor as one arm
// of `parallel`, which a band with a key would be.
//
// Copyright 2026 Timothy Place

#include "catenae/compressor.h"
#include "catenae/detect.h"
#include "catenae/parallel.h"

using keyed = catenae::compressor<float, 2, catenae::detect::key<1>>;
using plain = catenae::compressor<float, 2>;
using bands = catenae::parallel<keyed, plain, catenae::align::by_caller>;

std::size_t size_of_bands = sizeof(bands);

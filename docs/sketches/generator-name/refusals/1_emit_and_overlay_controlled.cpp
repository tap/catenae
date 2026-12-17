// An emit and an overlay of one controlled generator type: one name for two controls.
#include "common.h"
constexpr auto pair = catenae::emit{k_saw} | catenae::overlay{k_saw};
int main() { return static_cast<int>(sizeof(catenae::memory_of<decltype(pair)>)); }

/// @file members.cpp
/// The audit's check of 3.2's "An emit or an inject of a generator with no control is today's
/// type, with today's members": what an emit of `tone` is, against the headers as they stand and
/// against each amended copy audit_checks.py makes. Throwaway.
//
// Copyright 2026 Timothy Place

#include <cstdio>
#include <type_traits>

#include "catenae/chain.h"
#include "catenae/emit.h"
#include "catenae/inject.h"
#include "catenae/tone.h"

namespace {

template <typename T, typename = void>
struct has_controls : std::false_type {};

template <typename T>
struct has_controls<T, std::void_t<typename T::controls>> : std::true_type {};

/// &T::run names a function only where run is neither a template nor overloaded.
template <typename T, typename = void>
struct run_is_one_function : std::false_type {};

template <typename T>
struct run_is_one_function<T, std::void_t<decltype(&T::run)>> : std::true_type {};

template <typename T>
void report(const char* name) {
    std::printf("    %-26s %zu bytes, state %zu, workspace %zu; a controls member: %s; run is one function: %s\n", name, sizeof(T),
                sizeof(typename T::state), sizeof(typename T::workspace), has_controls<T>::value ? "yes" : "no",
                run_is_one_function<T>::value ? "yes" : "no");
}

} // namespace

int main() {
    report<catenae::emit<2, catenae::tone<float, 2>>>("emit<2, tone<float, 2>>");
    report<catenae::inject<2, catenae::tone<float, 2>>>("inject<2, tone<float, 2>>");
    return 0;
}

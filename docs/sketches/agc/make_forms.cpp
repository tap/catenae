// Sketch: how agc's make() tells its two forms apart. Throwaway evidence for docs/designs/agc.md
// section 3; not library code.
//
// Copyright 2026 Timothy Place
//
// Each form's make() is a constrained template, so only its own exist: a second argument in braces
// is not ambiguous and the class can be instantiated explicitly. One more, over any arguments, is
// chosen only when none of those fits, and asserts with the library's message.
//
//   g++ -std=c++17 -Wall -Wextra -Werror make_forms.cpp -o make_forms && ./make_forms
//   g++ -std=c++17 -DBAD1 make_forms.cpp      make(spec) on a weighted stage: the one assertion
//   g++ -std=c++17 -DBAD2 make_forms.cpp      make(spec, weighting) on an unweighted one: the same

#include <array>
#include <type_traits>

struct spec {
    double target_db;
};

struct unweighted {};

struct filter {
    int order;
};

template <typename W = unweighted>
struct agc {
    using weights_type = std::array<double, 2>;

    template <typename V = W, std::enable_if_t<std::is_same<V, unweighted>::value, int> = 0>
    static int make(const spec&) {
        return 1;
    }

    template <typename V = W, std::enable_if_t<std::is_same<V, unweighted>::value, int> = 0>
    static int make(const spec&, const weights_type&) {
        return 2;
    }

    template <typename V = W, std::enable_if_t<!std::is_same<V, unweighted>::value, int> = 0>
    static int make(const spec&, const W&) {
        return 3;
    }

    template <typename V = W, std::enable_if_t<!std::is_same<V, unweighted>::value, int> = 0>
    static int make(const spec&, const weights_type&, const W&) {
        return 4;
    }

    // Any other call.
    template <typename... A>
    static int make(const A&...) {
        static_assert(sizeof...(A) > 99, "catenae: an agc with a weighting is made with it, make(spec, weighting); "
                                         "one without is made without, make(spec)");
        return 0;
    }
};

template struct agc<unweighted>; // explicit instantiation
template struct agc<filter>;

int main() {
    const spec s{-20.0};
    int        sum = 0;
    sum += agc<>::make(s);                                // 1
    sum += agc<>::make(s, {1.0, 0.5});                    // 2: braces are the weights
    sum += agc<>::make(s, agc<>::weights_type{1.0, 0.5}); // 2
    sum += agc<filter>::make(s, filter{3});               // 3
    sum += agc<filter>::make(s, {3});                     // 3: braces are the weighting
    sum += agc<filter>::make(s, {1.0, 0.5}, filter{3});   // 4
#ifdef BAD1
    sum += agc<filter>::make(s);
#endif
#ifdef BAD2
    sum += agc<>::make(s, filter{3});
#endif
    return sum == 1 + 2 + 2 + 3 + 3 + 4 ? 0 : 1;
}

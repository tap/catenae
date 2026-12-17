// The second reviewer's 42 shapes of chain, one a build (-DCASE=n): shapes.sh runs each with the change and without.
// Chains formed (and calls made) with the patch and as the library is. One case per CASE.
#include <catenae/catenae.h>
#include "catenae_fixtures/controlled.h"
#include "catenae_fixtures/keyed.h"
#include <cstdio>
#include <vector>
namespace c  = catenae;
namespace fx = catenae_fixtures;
using swept_t  = fx::swept<2>;
using two_t    = fx::two_controls<2>;
using lev_t    = fx::leveled<2>;   // a generator with a level control
using slo_t    = fx::sloped<2>;    // a generator with two controls
using cnt_t    = fx::counter<2>;   // a generator with none
using added_t  = fx::added<float, 2, 1>;
using ducked_t = fx::ducked<2, 1>;
using meter_t  = c::peak_meter<float, 2, 48>;
using delay7_t = c::delay<float, 2, 7>;
using delay3_t = c::delay<float, 2, 3>;
using ecnt_t = c::emit<2, cnt_t>; using elev_t = c::emit<2, lev_t>; using gain_t = c::gain<float, 2>; using tapm_t = c::tap<2, meter_t>;
struct a; struct b; struct k1; struct k2;
template <typename... Ts> void use(const Ts&...) {}
#define LEVEL(T) c::control<T, c::unit::level>(lv)
#define PHASE(T) c::control<T, c::unit::phase>(lv)
#define KEY(T) c::key<T>(ky)
template <typename Chain, typename... Cs>
void run(const Chain& ch, const Cs&... cs) {
    c::memory_of<Chain> m{};
    ch.reset(m.state);
    std::vector<float> s(16, 1.0f);
    const std::size_t  n = ch.process(m, s, s, cs...);
    for (float x : s) std::printf("%g ", static_cast<double>(x));
    std::printf("| %zu\n", n);
}
template <typename Chain, typename T> void lat(const Chain& ch, const char* w) {
    std::printf("latency_before<%s> = %g\n", w, static_cast<double>(ch.template latency_before<T>().nominal));
}
int main() {
    std::vector<float> lv(8, 2.0f), ky(8, 0.5f);
#if CASE == 1   // one stage, two controls of different units
    run(c::chain(two_t{}), LEVEL(two_t), PHASE(two_t));
#elif CASE == 2 // two named stages of one controlled type
    run(c::name<a>(swept_t{}) | c::name<b>(swept_t{}), LEVEL(a), LEVEL(b));
#elif CASE == 3 // a named chain holding a controlled stage, beside a named stage of the same type
    run(c::name<a>(c::chain(swept_t{})) | c::name<b>(swept_t{}), LEVEL(swept_t), LEVEL(b));
#elif CASE == 4 // a key and a control on one stage
    run(c::chain(ducked_t{}), KEY(ducked_t), LEVEL(ducked_t));
#elif CASE == 5 // a key only, twice by name
    run(c::name<k1>(added_t{}) | c::name<k2>(added_t{}), KEY(k1), KEY(k2));
#elif CASE == 6 // a controlled emit beside a controlled stage
    run(c::emit{lev_t{}} | swept_t{}, LEVEL(lev_t), LEVEL(swept_t));
#elif CASE == 7 // an emit of a generator with two controls, by the generator's type
    run(c::chain(c::emit{slo_t{}}), LEVEL(slo_t), c::control<slo_t, c::unit::phase>(lv));
#elif CASE == 8 // a controlled emit, and a controlled stage in a chain of its own chunk
    run(c::emit{lev_t{}} | c::with_chunk<4>(c::chain(swept_t{})), LEVEL(lev_t), LEVEL(swept_t));
#elif CASE == 9 // two named holders of one controlled generator type
    run(c::name<a>(c::emit{lev_t{}}) | c::name<b>(c::overlay{lev_t{}}), LEVEL(a), LEVEL(b));
#elif CASE == 10 // an unnamed and a named holder of one controlled generator type
    run(c::emit{lev_t{}} | c::name<b>(c::overlay{lev_t{}}), LEVEL(lev_t), LEVEL(b));
#elif CASE == 11 // a named chain around a controlled emit
    run(c::name<a>(c::chain(c::emit{lev_t{}})) | swept_t{}, LEVEL(lev_t), LEVEL(swept_t));
#elif CASE == 12 // two different controlled generator types
    run(c::emit{lev_t{}} | c::overlay{slo_t{}}, LEVEL(lev_t), LEVEL(slo_t), c::control<slo_t, c::unit::phase>(lv));
#elif CASE == 13 // a key on one stage and a control on an emit
    run(c::emit{lev_t{}} | added_t{}, LEVEL(lev_t), KEY(added_t));
#elif CASE == 14 // nested named: the outer name hides the inner
    run(c::name<a>(c::name<b>(swept_t{})) | c::name<b>(swept_t{}), LEVEL(a), LEVEL(b));
#elif CASE == 15 // a controlled emit by its own type, beside a stage named by another emit's type
    run(c::emit{lev_t{}} | c::name<c::emit<2, cnt_t>>(swept_t{}), LEVEL(lev_t), LEVEL(ecnt_t));
#elif CASE == 16 // the same controlled type at top level and inside a nested chain: refused, before and after
    run(swept_t{} | c::with_chunk<4>(c::chain(swept_t{})), LEVEL(swept_t));
#elif CASE == 17 // an emit, and an overlay of the same controlled generator inside a named chain: one control for two?
    run(c::emit{lev_t{}} | c::name<a>(c::chain(c::overlay{lev_t{}})), LEVEL(lev_t));
#elif CASE == 18 // an emit, and a stage named by the generator inside a chunked chain
    run(c::emit{lev_t{}} | c::with_chunk<4>(c::chain(c::name<lev_t>(swept_t{}))), LEVEL(lev_t));
#elif CASE == 19 // a keyed stage named by a generator's type, beside the controlled emit
    run(c::emit{lev_t{}} | c::name<lev_t>(added_t{}), LEVEL(lev_t), KEY(lev_t));
#elif CASE == 20 // a tap, and a controlled stage named by its analyzer's type: the control
    run(c::tap{meter_t{}} | c::name<meter_t>(swept_t{}), LEVEL(meter_t));
#elif CASE == 21 // the same chain: stage<analyzer>()
    { const auto ch = c::tap{meter_t{}} | c::name<meter_t>(swept_t{}); use(ch.stage<meter_t>()); std::printf("stage<meter_t> found\n"); }
#elif CASE == 22 // an uncontrolled emit beside an uncontrolled stage named by its generator's type: stage<G>()
    { const auto ch = c::emit{cnt_t{}} | c::name<cnt_t>(delay7_t{}); use(ch.stage<cnt_t>()); std::printf("stage<cnt_t> found\n"); }
#elif CASE == 23 // the same: latency_before<G>()
    { const auto ch = delay3_t{} | c::emit{cnt_t{}} | c::name<cnt_t>(delay7_t{}); lat<decltype(ch), cnt_t>(ch, "cnt_t"); }
// latency_before, numerically
#elif CASE == 30 // a controlled direct member whose own entry answers; first member
    { const auto ch = swept_t{} | delay7_t{}; lat<decltype(ch), swept_t>(ch, "swept_t"); }
#elif CASE == 31 // a controlled direct member, last
    { const auto ch = delay7_t{} | swept_t{}; lat<decltype(ch), swept_t>(ch, "swept_t"); }
#elif CASE == 32 // a controlled stage inside a nested chain
    { const auto ch = delay7_t{} | c::with_chunk<4>(delay3_t{} | swept_t{}); lat<decltype(ch), swept_t>(ch, "swept_t"); }
#elif CASE == 33 // a named chain that holds the controlled stage; by the stage, by the name
    { const auto ch = delay7_t{} | c::name<a>(delay3_t{} | swept_t{}); lat<decltype(ch), swept_t>(ch, "swept_t"); lat<decltype(ch), a>(ch, "a"); }
#elif CASE == 34 // a named controlled stage, direct
    { const auto ch = delay7_t{} | c::name<a>(swept_t{}) | delay3_t{} | c::name<b>(swept_t{}); lat<decltype(ch), a>(ch, "a"); lat<decltype(ch), b>(ch, "b"); }
#elif CASE == 35 // a controlled emit by its own type and its generator's, behind a delay (an emit ignores its input)
    { const auto ch = delay7_t{} | c::emit{lev_t{}}; lat<decltype(ch), elev_t>(ch, "emit"); lat<decltype(ch), lev_t>(ch, "lev_t"); }
#elif CASE == 36 // an uncontrolled direct member by type; an uncontrolled tap by its own type and its analyzer's
    { const auto ch = delay7_t{} | c::tap{meter_t{}} | c::gain<float, 2>{0.5f, 0}; lat<decltype(ch), gain_t>(ch, "gain"); lat<decltype(ch), tapm_t>(ch, "tap"); lat<decltype(ch), meter_t>(ch, "meter_t"); }
#elif CASE == 37 // an overlay in a nested chain inside a named chain
    { const auto ch = delay7_t{} | c::name<a>(delay3_t{} | c::with_chunk<4>(c::chain(c::overlay{lev_t{}}))); lat<decltype(ch), lev_t>(ch, "lev_t"); }
#elif CASE == 38 // an uncontrolled stage of type T direct, and a controlled stage named T nested: no emit at all
    { const auto ch = delay3_t{} | c::with_chunk<4>(delay7_t{} | c::name<delay3_t>(swept_t{})); lat<decltype(ch), delay3_t>(ch, "delay3_t"); }
#elif CASE == 39 // a direct member that is a chain named T, holding a controlled stage also named T
    { const auto ch = delay7_t{} | c::name<a>(delay3_t{} | c::name<a>(swept_t{})); lat<decltype(ch), a>(ch, "a"); }
#elif CASE == 40 // inside a nested chain: an uncontrolled tap of T direct there, a controlled stage named T beside it
    { const auto ch = delay7_t{} | c::with_chunk<4>(c::tap{meter_t{}} | delay3_t{} | c::name<meter_t>(swept_t{})); lat<decltype(ch), meter_t>(ch, "meter_t"); }
#elif CASE == 41 // an uncontrolled tap of T inside one nested chain, a controlled stage named T inside another
    { const auto ch = c::with_chunk<4>(c::tap{meter_t{}} | delay3_t{}) | c::with_chunk<8>(delay7_t{} | c::name<meter_t>(swept_t{})); lat<decltype(ch), meter_t>(ch, "meter_t"); }
#elif CASE == 42 // a controlled stage in steady? (skipped) ; a controlled emit nested, asked by generator
    { const auto ch = delay7_t{} | c::with_chunk<4>(delay3_t{} | c::emit{lev_t{}}); lat<decltype(ch), lev_t>(ch, "lev_t"); }
#endif
    return 0;
}

// From the second review: the new clash rule against the old one and against its definition, over every pair of a list of stages.
// The definition: two entries clash when some T answers for both stages (answers_to), unless they are one stage's
// entries of different units. T ranges over every stage type in the list, every name and every held type.
#include <catenae/catenae.h>
#include "catenae_fixtures/controlled.h"
#include "catenae_fixtures/keyed.h"
#include <cstdio>
namespace c  = catenae;
namespace d  = catenae::detail;
namespace fx = catenae_fixtures;
using swept_t = fx::swept<2>;   using two_t = fx::two_controls<2>;
using lev_t = fx::leveled<2>;   using slo_t = fx::sloped<2>;   using cnt_t = fx::counter<2>;
using added_t = fx::added<float, 2, 1>;   using ducked_t = fx::ducked<2, 1>;
using meter_t = c::peak_meter<float, 2, 48>;
struct a; struct b;
using L = c::control_port<float, c::unit::level>;
using P = c::control_port<float, c::unit::phase>;
using K = c::keyed<c::port<float, 1>>;

template <typename... Ts> struct list {};
#define STAGES \
    X(swept_t) X(two_t) X(ducked_t) X(added_t) \
    X(c::named<a, swept_t>) X(c::named<b, swept_t>) X(c::named<a, two_t>) X(c::named<swept_t, two_t>) \
    X(c::named<c::named<a, swept_t>, swept_t>) X(c::named<a, c::named<b, swept_t>>) X(c::named<b, c::named<a, swept_t>>) \
    X(c::emit<2, lev_t>) X(c::overlay<2, lev_t, 64>) X(c::overlay<2, lev_t, 32>) X(c::emit<2, slo_t>) \
    X(c::named<a, c::emit<2, lev_t>>) X(c::named<lev_t, swept_t>) X(c::named<c::emit<2, lev_t>, swept_t>) \
    X(c::named<lev_t, c::emit<2, slo_t>>) X(c::named<c::overlay<2, lev_t, 64>, c::emit<2, slo_t>>) \
    X(c::named<meter_t, swept_t>) X(c::named<cnt_t, added_t>) X(c::named<ducked_t, added_t>) X(c::named<a, added_t>) \
    X(c::named<c::named<lev_t, swept_t>, two_t>) X(c::named<slo_t, c::overlay<2, lev_t, 64>>)
// every T a view might name: the stages, the names, the held types
#define NAMES X(a) X(b) X(lev_t) X(slo_t) X(cnt_t) X(meter_t)

template <typename SA, typename SB>
constexpr bool one_type_finds_both() {
    bool r = false;
#define X(...) r = r || (d::answers_to<__VA_ARGS__, SA>::value && d::answers_to<__VA_ARGS__, SB>::value);
    STAGES NAMES
#undef X
    return r;
}
template <typename SA, typename SB>
constexpr bool old_key_same = std::is_same<typename d::entry_key<SA>::type, typename d::entry_key<SB>::type>::value;

int bad = 0, pairs = 0, newly = 0;
template <typename SA, typename SB> void pair(const char* na, const char* nb) {
    const bool def  = one_type_finds_both<SA, SB>();
    const bool rule = d::k_found_alike<SA, SB>;
    const bool sym  = d::k_found_alike<SB, SA>;
    // through entries_clash, with one unit and with two
    const bool same_unit = d::entries_clash<c::control_at<SA, L>, c::control_at<SB, L>>::value;
    const bool diff_unit = d::entries_clash<c::control_at<SA, L>, c::control_at<SB, P>>::value;
    const bool key_ctl   = d::entries_clash<c::control_at<SA, K>, c::control_at<SB, L>>::value;
    const bool is_same   = std::is_same<SA, SB>::value;
    ++pairs;
    if (def != rule || rule != sym || same_unit != def || diff_unit != (def && !is_same) || key_ctl != (def && !is_same)) {
        ++bad;
        std::printf("MISMATCH %s / %s: def=%d rule=%d sym=%d same_unit=%d diff_unit=%d key_ctl=%d\n", na, nb, def, rule, sym, same_unit, diff_unit, key_ctl);
    }
    if (rule && !is_same && !old_key_same<SA, SB>) { ++newly; std::printf("clash only by the new rule: %s / %s\n", na, nb); }
    if (!rule && old_key_same<SA, SB>) { ++bad; std::printf("LOST: the old rule's clash is no longer one: %s / %s\n", na, nb); }
}
template <typename SA> void rowof(const char* na) {
#define X(...) pair<SA, __VA_ARGS__>(na, #__VA_ARGS__);
    STAGES
#undef X
}
int main() {
#define X(...) rowof<__VA_ARGS__>(#__VA_ARGS__);
    STAGES
#undef X
    std::printf("%d pairs, %d mismatches, %d ordered pairs clash only by the new rule\n", pairs, bad, newly);
    return bad;
}

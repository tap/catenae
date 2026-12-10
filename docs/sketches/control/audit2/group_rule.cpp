// The contract reviewer's program, kept as it was run (audit2_checks.py group), over prototype.patch.
// 3.2's second refusal as it is worded ("a stage that declares a list and is not frame-synchronous"),
// against 3.3 ("a holder ... declares the list itself"), 3.6 ("Nothing is asked of the stages after")
// and 3.10's steady row ("carried to a stage ahead of its block stage").
// -DPROTO_GROUP_RULE_FOR_HOLDERS=1: the refusal read as worded, of any type with a list.
// -DPROTO_GROUP_RULE_FOR_HOLDERS=0: read as a rule for a stage that runs alone.
#include "catenae/catenae.h"
#include "catenae_fixtures/stages.h"
#include "prototype_stages.h"
using namespace catenae;
using fader = named<struct fader_name, vca<float, 2>>;

// the configuration steady<> would wrap: a controlled stage ahead of a block stage
using region = chain<fader, catenae_fixtures::block_stage<2, 16>>;
static_assert(stage_traits<region>::has_controls, "the chain publishes its member's control");
static_assert(stage_traits<region>::input_group == 16, "and is not frame-synchronous");
#if WHICH == 1
using steady_t = steady<region>; // steady reads stage_traits<Config>
static_assert(stage_traits<steady_t>::input_group == 1);
#elif WHICH == 2
// 3.6: "Nothing is asked of the stages after": a control ahead of a decimator, held by another chain
using tail_t = named<struct tail_name, chain<fader, catenae_fixtures::down2_toy<2, true>>>;
using outer  = chain<gain<float, 2>, tail_t>;
static_assert(sizeof(outer) > 0);
#endif
int main() {}

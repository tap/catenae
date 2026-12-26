// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/together4): what a caller of the exchange's one call
// cannot write over the fourth sketch's stage. CASE 0 compiles; refused.sh prints the message each
// other case gives.
//
//   1  a design retired by the caller between the take and the run
//   2  the caller's own take
//   3  a chain's steady named and not the stage it holds
//   4  the stage named, and the steady's state and not the stage's
//   5  a design posted through a mailbox
//   6  a chain that is a constant, its stage named

#include "catenae/chain.h"
#include "catenae/mailbox.h"
#include "catenae/steady.h"
#include "exchange4.h"
#include "partitioned_fir_sketch4.h"

using stage  = sketch4::partitioned_fir<float, 2, 2, 256, sketch4::change::fade>;
using held   = catenae::steady<stage>;
using design = stage::design_type;
using chain  = decltype(catenae::chain(held(std::declval<const stage&>())));

void callback(sketch4::exchange<design>& designs, stage& bare, stage::state& state, chain& strip,
              catenae::memory_of<chain>& memory) {
    const auto& outer = chain::stage_state<held>(memory.state);
#if CASE == 0
    designs.take_into(bare, state);
    designs.take_into(catenae::stage<held>(strip).inner(), held::inner_state(outer));
#elif CASE == 1
    designs.take_into(bare, state);
    designs.retire_if_settled(bare, state);
#elif CASE == 2
    designs.set_newest(bare);
    static_cast<void>(state);
#elif CASE == 3
    designs.take_into(catenae::stage<held>(strip), held::inner_state(outer));
#elif CASE == 4
    designs.take_into(catenae::stage<held>(strip).inner(), outer);
#elif CASE == 5
    static catenae::mailbox<design> box;
    box.post(bare.design());
#elif CASE == 6
    const chain& fixed = strip;
    designs.take_into(catenae::stage<held>(fixed).inner(), held::inner_state(outer));
#endif
    static_cast<void>(outer);
    static_cast<void>(designs);
    static_cast<void>(strip);
}

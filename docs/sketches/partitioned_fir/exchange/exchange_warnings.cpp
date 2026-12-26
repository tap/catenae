// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/exchange): the sketch's two headers, every member
// instantiated, for a compile under the library's warning sets (tools/warnings/gcc.txt and
// clang.txt) at C++17, 20 and 23. README.md has the command; nothing links this.

#include "exchange_reporting.h"
#include "exchange_sketch.h"

struct warned_design {
    const float* table;
    unsigned     count;
};

namespace catenae {

    template <>
    struct holds_view<warned_design> : std::true_type {};

} // namespace catenae

template class sketch::exchange<warned_design>;
template class sketch::exchange_slots<2>;
template class sketch::exchange_slots<3>;
template class sketch::reporting_mailbox<warned_design>;
template class sketch::reporting_exchange<warned_design>;
template class sketch::reporting_slots<4>;

unsigned warned_use(sketch::exchange<warned_design>& through, sketch::exchange_slots<3>& slots,
                    sketch::reporting_exchange<warned_design>& reporting, sketch::reporting_slots<4>& four,
                    warned_design design);


unsigned warned_use(sketch::exchange<warned_design>& through, sketch::exchange_slots<3>& slots,
                    sketch::reporting_exchange<warned_design>& reporting, sketch::reporting_slots<4>& four,
                    warned_design design) {
    warned_design held{};
    const auto    apply = [&held](const warned_design& arrived) noexcept { held = arrived; };
    unsigned      n     = static_cast<unsigned>(slots.acquire(through)) + slots.post(through, 0, design)
                 + (through.take(apply) ? 1u : 0u) + (through.retired(1u) ? 1u : 0u);
    through.release();
    n += static_cast<unsigned>(four.acquire(reporting)) + four.post(reporting, 0, design)
         + (reporting.take(apply) ? 1u : 0u);
    reporting.release();
    return n + held.count;
}

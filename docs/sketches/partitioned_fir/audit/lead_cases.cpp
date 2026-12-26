// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/audit): things a host can write about the spec and the
// view, one a build (-DLEAD_CASE=n); checks.sh says of each whether it compiles, and runs case 1
// under the address sanitizer.
//
//   1  a spec written by name from a std::array returned by value: the spec's span outlives it
//   2  the same from a std::vector returned by value (catenae's span refuses an rvalue vector)
//   3  a mailbox of the spec, which holds spans and does not say so
//   4  a mailbox of the design (holds_view: the mailbox's own refusal)
//   5  the view of run-time length over storage that is const: span<const bin>
//   6  the same from a pointer to const and a count
//   7  the view over a writable span (the one way in for a length that is a number)

#include "lead.h"

namespace {

    using stage_t  = sketch3::partitioned_fir<float, 1, 1, 64>;
    using design_t = stage_t::design_type;
    using spec_t   = design_t::spec_type;
    using bin      = catenae::complex<float>;

    [[maybe_unused]] std::array<float, 200> load_array() {
        std::array<float, 200> taps{};
        for (std::size_t k = 0; k < taps.size(); ++k) {
            taps[k] = 1.0f / static_cast<float>(k + 1);
        }
        return taps;
    }

    [[maybe_unused]] std::vector<float> load_vector() {
        return std::vector<float>(200, 0.01f);
    }

} // namespace


int main() {
    std::vector<bin> table(4 * 65);
#if LEAD_CASE == 1
    const spec_t spec = spec_t{}.with_response(0, 0, load_array());
    std::vector<float> noise(4096, 3.0f); // the stack and the heap move on
    const design_t d = lead::design_in<design_t>(spec, table);
    std::printf("case 1 ran: a design of %u partitions from taps that no longer exist\n",
                static_cast<unsigned>(d.longest_partitions()));
    return noise[0] > 0.0f ? 0 : 1;
#elif LEAD_CASE == 2
    const spec_t spec = spec_t{}.with_response(0, 0, load_vector());
    return static_cast<int>(spec.most_partitions);
#elif LEAD_CASE == 3
    static catenae::mailbox<spec_t> box;
    box.post(spec_t{});
    return 0;
#elif LEAD_CASE == 4
    static catenae::mailbox<design_t> box;
    return 0;
#elif LEAD_CASE == 5
    const std::vector<bin>& held = table;
    const sketch2::sized_table_view<bin> view{catenae::span<const bin>(held)};
    return static_cast<int>(view.size());
#elif LEAD_CASE == 6
    const bin* const held = table.data();
    const sketch2::sized_table_view<bin> view(held, table.size());
    return static_cast<int>(view.size());
#elif LEAD_CASE == 7
    const sketch2::sized_table_view<bin> view{catenae::span<bin>(table)};
    return view.size() == table.size() ? 0 : 1;
#else
#error "LEAD_CASE 1 to 7"
#endif
}

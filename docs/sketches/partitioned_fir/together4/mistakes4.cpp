// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/together4): what a caller can still write around the
// exchange's one call, under each rule, stepping and fading, through two slots.
//
//   mistakes4 turns              every form on one thread, 300 designs, callbacks of a quarter hop,
//                                the control side's turn ahead of every callback and again between
//                                the take and the run, where a second thread might be
//   mistakes4 threads FORM RULE [DESIGNS]   one form and one rule on two threads (mistakes4.py)
//
// What is printed is the count of values unlike the replay's, those of them that are not numbers,
// and how many of the designs were posted: fewer than asked where the control side was left
// without a slot. Nothing is asserted: README.md reads it.

#include "together4.h"

namespace {

    using namespace together4;

    template <change Change, take_up When>
    using stage_of = convolver<128, Change, When>;

    template <typename Stage, form Form, second Second>
    using rig_of =
        std::conditional_t<Second != second::runs, paired<Stage, Second>,
                           std::conditional_t<Form == form::one_state, paired<Stage>, bare<Stage>>>;

    void print(const result& r, std::uint32_t designs) {
        std::printf("%8llu unlike of %8llu, %8llu not numbers, %5u of %5u posted%s\n",
                    static_cast<unsigned long long>(r.bits.unlike),
                    static_cast<unsigned long long>(r.bits.values),
                    static_cast<unsigned long long>(r.bits.nans), r.posted, designs,
                    r.posted < designs ? ", STUCK" : "");
        std::fflush(stdout);
    }

    template <typename Stage, form Form, second Second>
    void cell(const char* what, const char* rule, take_up when, bool threads,
              std::uint32_t designs) {
        using rig = rig_of<Stage, Form, Second>;
        std::printf("%-46s %-17s ", what, rule);
        print(threads ? run_threads<rig, 2, Form>(designs, when, 20)
                      : run_turns<rig, 2, Form>(designs, Stage::hop / 4, when, true),
              designs);
    }

    template <form Form, second Second = second::runs>
    void rules(const char* what, int rule, bool threads, std::uint32_t designs) {
        if (rule == 0 || rule == 1) {
            cell<stage_of<change::step, take_up::next_hop>, Form, Second>(
                what, "next hop, step", take_up::next_hop, threads, designs);
        }
        if (rule == 0 || rule == 2) {
            cell<stage_of<change::fade, take_up::next_hop>, Form, Second>(
                what, "next hop, fade", take_up::next_hop, threads, designs);
        }
        if (rule == 0 || rule == 3) {
            cell<stage_of<change::step, take_up::first_frame>, Form, Second>(
                what, "first frame, step", take_up::first_frame, threads, designs);
        }
        if (rule == 0 || rule == 4) {
            cell<stage_of<change::fade, take_up::first_frame>, Form, Second>(
                what, "first frame, fade", take_up::first_frame, threads, designs);
        }
    }

    void forms(int form_number, int rule, bool threads, std::uint32_t n) {
        int        at   = 0;
        const auto next = [&] {
            ++at;
            return form_number == 0 || form_number == at;
        };
        if (next()) {
            rules<form::once>("1 take_into(), run", rule, threads, n);
        }
        if (next()) {
            rules<form::both>("2 take_into(), run, take_into()", rule, threads, n);
        }
        if (next()) {
            rules<form::after>("3 run, take_into()", rule, threads, n);
        }
        if (next()) {
            rules<form::again>("4 take_into() twice, run", rule, threads, n);
        }
        if (next()) {
            rules<form::yes_to_all>("5 take, retired by the caller unasked, run", rule, threads, n);
        }
        if (next()) {
            rules<form::asked_before>("6 asked before the take, believed after", rule, threads, n);
        }
        if (next()) {
            rules<form::one_state>("7 one state named of two", rule, threads, n);
        }
        if (next()) {
            rules<form::on_a_copy>("8 a copy of the stage named", rule, threads, n);
        }
        if (next()) {
            rules<form::own_set>("9 a design the caller sets besides", rule, threads, n);
        }
        if (next()) {
            rules<form::past_slots>("10 a held design posted past the slots", rule, threads, n);
        }
        if (next()) {
            rules<form::once, second::stops_inside>("11 a state named that stops inside a hop",
                                                    rule, threads, n);
        }
        if (next()) {
            rules<form::once, second::stops_at_edge>("12 a state named that stops, a hop just out",
                                                     rule, threads, n);
        }
        if (next()) {
            rules<form::once, second::reset_once>("13 a state named, reset once and not run", rule,
                                                  threads, n);
        }
        if (next()) {
            rules<form::once, second::reset_each>("14 the same, reset after every design set", rule,
                                                  threads, n);
        }
        if (next()) {
            rules<form::once, second::left_out>("15 not named, reset where it runs again", rule,
                                                threads, n);
        }
    }

} // namespace


int main(int argc, char** argv) {
    const bool threads = argc > 1 && std::strcmp(argv[1], "threads") == 0;
    const int  form    = argc > 2 ? std::atoi(argv[2]) : 0;
    const int  rule    = argc > 3 ? std::atoi(argv[3]) : 0;
    const auto designs =
        argc > 4 ? static_cast<std::uint32_t>(std::strtoul(argv[4], nullptr, 10)) : 300u;
    forms(form, rule, threads, designs);
    return 0;
}

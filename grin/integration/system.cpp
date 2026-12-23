// Copyright 2026 Timothy Place
// Deterministic controller, panel bridge, clock and audio endpoint.
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "calendar.h"
#include "catenae/biquad.h"
#include "catenae/gain.h"
#include "catenae/play.h"
#include "grin/framing.h"
#include "grin/session.h"
#include "grin/transaction.h"
#ifdef GRIN_RENDER_PROBE
#include "rt/probe.h"
#endif

namespace {
    namespace ca = catenae;
    using namespace grin;
    using reference::clock_sample;
    using reference::handle;
    using reference::locate;

#define REQUIRE(...) checked((__VA_ARGS__), __LINE__)
    void checked(bool condition, int line) noexcept {
        if (!condition) {
            std::fprintf(stderr, "integration check failed at line %d\n", line);
            std::abort();
        }
    }
    constexpr word         trace_frames = 256;
    constexpr word         block        = 64;
    constexpr word         trace_epoch  = 7;
    constexpr time_tag     ntp          = time_tag{100} << 32U;
    constexpr clock_sample clock_map{ntp, {0, trace_epoch}, 0, 48000, 1, 1, block};
    constexpr clock_sample drift{ntp, {0, trace_epoch}, 0, 480024, 10, 1, block};
    constexpr arrival      trace_arrival{0, trace_epoch};
    constexpr time_tag     filter_date = ntp + (1U << 23U);
    static_assert(locate(clock_map, 0, filter_date, trace_arrival, 1).due.frame == 94);
    static_assert(locate(drift, 0, ntp + (time_tag{1} << 32U), trace_arrival, 1).due.frame == 48003);
    static_assert(locate(clock_map, 1, filter_date, trace_arrival, 1).code == timing::stale);
    static_assert(locate(clock_map, 0, filter_date, trace_arrival, 0).code == timing::stale);
    static_assert(locate(clock_map, 0, filter_date, {65, trace_epoch}, 1).code == timing::stale);
    static_assert(locate(clock_map, 0, ntp + 1, trace_arrival, 1).due.frame == 1);
    static_assert(locate(clock_map, 0, ntp - 1, trace_arrival, 1).code == timing::late);
    constexpr clock_sample near_wrap{ntp, {~time_tag{0}, trace_epoch}, 0, 48000, 1, 1, ~time_tag{0}};
    static_assert(locate(near_wrap, 0, ntp + 1, {~time_tag{0}, trace_epoch}, 1).code == timing::range);

    template <std::size_t N>
    constexpr bytes view(const byte (&name)[N]) noexcept {
        return {name, N - 1};
    }
    constexpr byte system_id[] = "/system/id", gain[] = "/audio/gain", mute[] = "/audio/mute",
                   cutoff[] = "/filter/cutoff", resonance_path[] = "/filter/q", peak[] = "/meter/peak",
                   encoder[] = "/panel/encoder", led[] = "/panel/led", uncertainty[] = "/clock/uncertainty";
    constexpr byte       float_tag[] = "f", i32[] = "i", boolean[] = "T";
    constexpr std::array nodes{descriptor{view(system_id), view(i32), operation::observation},
                               descriptor{view(gain), view(float_tag), operation::parameter},
                               descriptor{view(mute), view(boolean), operation::parameter},
                               descriptor{view(cutoff), view(float_tag), operation::parameter},
                               descriptor{view(resonance_path), view(float_tag), operation::parameter},
                               descriptor{view(peak), view(float_tag), operation::observation},
                               descriptor{view(encoder), view(float_tag), operation::parameter},
                               descriptor{view(led), view(boolean), operation::observation},
                               descriptor{view(uncertainty), view(i32), operation::observation}};
    static_assert(catalogue<nodes>::count == 9);
    constexpr std::array controls{
        parameter{view(gain), unit::linear, 0, 1, 1, range_policy::reject, true},
        parameter{view(cutoff), unit::hertz, 30, 16000, 1000, range_policy::reject, true},
        parameter{view(resonance_path), unit::linear, 0.5F, 4, 1, range_policy::reject, true}};
    constexpr byte watch_path[] = "/grin/watch", set_path[] = "/grin/set", accepted_path[] = "/grin/accepted",
                   snapshot_path[] = "/grin/snapshot", update_path[] = "/grin/update", response_tags[] = "isif";

    enum class field : byte { level, filter, muting };
    using design = ca::biquad_design<float>;
    static_assert(std::is_trivially_copyable_v<design>);
    struct prepared_filter {
        float                            frequency;
        float                            resonance;
        std::array<byte, sizeof(design)> image;
    };
    struct change {
        field           which;
        float           value;
        word            revision;
        prepared_filter filter;
    };
    using calendar = reference::calendar<change, block, 4, 4, 1>;
    using plans    = calendar::plans;


    struct serial {
        byte  scratch[256]{};
        byte  received[128]{};
        bytes transfer(bytes packet) noexcept {
            bytes encoded{};
            REQUIRE(static_cast<bool>(frame(framing::slip, packet, {scratch, sizeof scratch}, encoded)));
            framer rx{};
            rx.mode   = framing::slip;
            rx.buffer = {received, sizeof received};
            step result{};
            for (std::size_t i = 0; i < encoded.size; ++i) {
                result = rx.advance({encoded.data + i, 1});
                REQUIRE(result.consumed == 1);
            }
            REQUIRE(result.state == progress::packet);
            return result.packet;
        }
    };

    template <auto& Path, class T>
    argument transmit(serial& link, T value, std::size_t expected) noexcept {
        byte    buffer[64]{};
        bytes   wire{};
        message msg{};
        REQUIRE(method<Path, T>::write({buffer, sizeof buffer}, wire, value) && decode(link.transfer(wire), msg));
        std::size_t index{};
        matches     targets{&index, 1, 0};
        REQUIRE(resolve(nodes.data(), nodes.size(), msg, targets) == resolution::ok && index == expected);
        arguments cursor{msg};
        argument  out{};
        REQUIRE(cursor.next(out) && !out.data.size);
        return out;
    }
    float value_of(argument value) noexcept {
        const auto bits = static_cast<word>(value.bits);
        REQUIRE(value.tag == 'f' && (bits & 0x7f800000U) != 0x7f800000U);
        float number{};
        std::memcpy(&number, &bits, sizeof number);
        return number;
    }
    snapshot receive(bytes wire, bytes expected, word id, word generation, bytes target = view(gain)) noexcept {
        message reply{};
        REQUIRE(static_cast<bool>(decode(wire, reply)));
        REQUIRE(equal(reply.path, expected) && equal(reply.tags, view(response_tags)));
        arguments args{reply};
        argument  number{}, path{}, revision{}, value{};
        REQUIRE(args.next(number) && args.next(path) && args.next(revision) && args.next(value));
        REQUIRE(number.bits == id && equal(path.data, target));
        return {generation, static_cast<word>(revision.bits), value_of(value)};
    }

    struct fixture {
        endpoint<3, 0> device{};
        endpoint<1, 1> bridge{};
        endpoint<0, 1> controller{};
        session<8, 3>  connection{1, 1};
        word           generation = 1;
        serial         link{};
        calendar       owner{};
        word           lost{};
        word           rejected{};
        word           stale{};

        void discover() noexcept {
            REQUIRE(transmit<system_id>(link, std::int32_t{42}, 0).bits == 42);
            REQUIRE(transmit<uncertainty>(link, static_cast<std::int32_t>(drift.uncertainty), 8).bits <= 1);
            for (std::size_t i = 0; i < controls.size(); ++i) {
                const auto& node = controls[i];
                REQUIRE(compare(node, controls[i]) == compatibility::compatible);
                device.hosts[i].target = {generation, 0, node.initial};
            }
            auto incompatible  = controls[0];
            incompatible.units = unit::decibels;
            REQUIRE(compare(incompatible, controls[0]) == compatibility::incompatible);
            bridge.hosts[0].target = {1, 0, 1};
            owner.start            = {0, trace_epoch};
        }
        snapshot request(bytes operation, word id, float value, bytes expected, bytes target = view(gain)) noexcept {
            byte           buffer[128]{}, reply[128]{};
            bytes          input{}, output{};
            const argument args[] = {{'i', id, {}}, {'s', 0, target}, detail::native(value)};
            REQUIRE(static_cast<bool>(
                encode({buffer, sizeof buffer}, operation, args, equal(operation, view(set_path)) ? 3U : 2U, input)));
            message command{};
            REQUIRE(static_cast<bool>(decode(link.transfer(input), command)));
            REQUIRE(connection.request(1, generation, true, 1, 100, controls, device.hosts, command,
                                       {reply, sizeof reply}, output)
                    == outcome::ok);
            return receive(link.transfer(output), expected, id, generation, target);
        }
        void observe(snapshot s, bool first) noexcept {
            auto& remote = bridge.remotes[0];
            auto& ui     = controller.remotes[0];
            if (first) {
                remote = {{generation, 0, 0}, 1, false, false};
                ui     = {{generation, 0, 0}, 9, false, false};
            }
            REQUIRE(remote.receive(1, s, first) == control_result::ok);
            REQUIRE(ui.receive(9, remote.cached, first) == control_result::ok);
        }
        void poll() noexcept {
            byte  reply[128]{};
            bytes output{};
            REQUIRE(connection.poll(1, generation, true, 2, 1, controls, device.hosts, {reply, sizeof reply}, output)
                    == outcome::ok);
            observe(receive(link.transfer(output), view(update_path), 1, generation), false);
        }
        void post(deadline due, word source, change change_data) noexcept {
            handle token{};
            REQUIRE(owner.submit({due, immediate, 0, source, source == 1, change_data}, token) == timing::ok);
        }
        void toggle(word frame, bool on) noexcept {
            const auto value = transmit<mute>(link, on, 2);
            post({frame, trace_epoch}, 0, {field::muting, value.tag == 'T' ? 1.F : 0.F, 0, {}});
        }
        void edit() noexcept {
            observe(request(view(watch_path), 1, 0, view(snapshot_path)), true);
            const auto sent = request(view(set_path), 2, 0.75F, view(accepted_path));
            ++lost; // Suppress delivery of the first receipt and retry.
            const auto replay = request(view(set_path), 2, 0.75F, view(accepted_path));
            REQUIRE(sent.revision == 1 && replay.revision == 1 && device.hosts[0].target.revision == 1);
            const auto due = at(immediate, {}, arrival{3, trace_epoch}, block).due;
            post(due, 0, {field::level, replay.value, replay.revision, {}});
            poll();
            // A physical edit has the same timestamp as the UI edit, and a higher source rank.
            byte    buffer[64]{};
            bytes   wire{};
            message m{};
            REQUIRE(method<encoder, float>::write({buffer, sizeof buffer}, wire, 0.5F)
                    && decode(link.transfer(wire), m));
            auto local = controls[0];
            local.path = view(encoder);
            REQUIRE(bridge.hosts[0].write(local, m, true) == control_result::ok);
            const auto panel = request(view(set_path), 3, bridge.hosts[0].target.value, view(accepted_path));
            post(due, 1, {field::level, panel.value, panel.revision, {}});
            poll();
            REQUIRE(panel.revision == 2 && !differs(controller.remotes[0].cached.value, 0.5F));
        }
        void reconnect() noexcept {
            const auto old = controller.remotes[0].cached;
            ++generation;
            connection = session<8, 3>{1, generation};
            for (auto& h : device.hosts) {
                h.target.session = generation;
            }
            observe(request(view(watch_path), 1, 0, view(snapshot_path)), true);
            constexpr byte get[] = "/grin/get", value[] = "/grin/value";
            const auto     frequency = request(view(get), 2, 0, view(value), view(cutoff));
            const auto     resonance = request(view(get), 3, 0, view(value), view(resonance_path));
            REQUIRE(frequency.revision == 2 && resonance.revision == 2);
            REQUIRE(!differs(frequency.value, 2000.F) && !differs(resonance.value, 0.75F));
            REQUIRE(controller.remotes[0].receive(9, old, false) == control_result::stale);
            ++stale;
            REQUIRE(!differs(controller.remotes[0].cached.value, device.hosts[0].target.value));
        }
    };

    // Two direct children only, one authority. Validate both before designing a filter.
    bool prepare_filter(fixture& app, bytes wire) noexcept {
        level         scratch[1]{};
        dated_message messages[2]{};
        traversal     parsed{messages, 2, 0};
        if (!inspect(wire, {scratch, 1}, parsed) || parsed.used != 2 || !equal(messages[0].value.path, view(cutoff))
            || !equal(messages[1].value.path, view(resonance_path))) {
            return false;
        }
        constexpr std::array permissions{permission{1, true}, permission{1, true}, permission{1, true}};
        transaction<3>       tx{};
        proposal<3>          prepared{};
        if (tx.prepare(parsed, controls, permissions, app.device.hosts, 2, prepared) != admission::ok) {
            return false;
        }
        const auto& shadow = prepared.targets;
        const auto  spec   = ca::biquad_spec{}
                              .with_frequency(static_cast<double>(shadow[1].target.value) / 48000.0)
                              .with_q(static_cast<double>(shadow[2].target.value));
        const auto selected = design::from_spec(spec);
        handle     id{};
        const auto date = prepared.date;
        if (!selected || date == immediate) {
            return false;
        }
        prepared_filter value{shadow[1].target.value, shadow[2].target.value, {}};
        std::memcpy(value.image.data(), &*selected, sizeof(design));
        const calendar::request r{{0, trace_epoch}, date, 0, 0, false, {field::filter, 0.F, 0, value}};
        return app.owner.submit(r, id) == timing::ok;
    }
    bool send_filter(fixture& app, time_tag date, float frequency, float resonance) noexcept {
        byte  a[32]{}, b[32]{}, packet[128]{};
        bytes children[2]{}, out{};
        level scratch[1]{};
        REQUIRE(method<cutoff, float>::write({a, sizeof a}, children[0], frequency)
                && method<resonance_path, float>::write({b, sizeof b}, children[1], resonance));
        REQUIRE(static_cast<bool>(bundle({packet, sizeof packet}, date, children, 2, {scratch, 1}, out)));
        return prepare_filter(app, app.link.transfer(out));
    }

    using chain = ca::chain<ca::biquad<float, 1>, ca::gain<float, 1>>;
    static_assert(chain::input_group == 1);
    constexpr auto clock_design = ca::frame_clock::from_spec({1, 1, block});
    static_assert(clock_design.has_value());
    using audio = std::array<float, trace_frames>;
    struct report {
        word  frame;
        word  revision;
        float level;
        bool  muted;
        float frequency;
        float resonance;
        word  filter_revision;
        bool  midi_gate;
    };
    using feedback = ca::queue<report, 16>;
    constexpr feedback reports{};
    struct trace {
        audio                  samples{};
        std::array<report, 16> applied{};
        word                   used{};
        float                  meter{};
    };
    struct engine {
        chain                                      graph;
        ca::memory<chain::state, chain::workspace> memory{};
        ca::frame_clock_state                      clock_state{};
        ca::midi_queue<4>::state                   midi{};
        feedback::state                            output{};
        report current{0, 0, 1, false, controls[1].initial, controls[2].initial, 0, true};

        void notify(word frame) noexcept {
            current.frame = frame;
            graph.stage<1>().set_design({current.muted || !current.midi_gate ? 0.F : current.level, 0});
            REQUIRE(reports.push(output, current));
        }

        void apply(word frame, const change& event) noexcept {
            switch (event.which) {
            case field::level:
                current.revision = event.revision;
                current.level    = event.value;
                break;
            case field::filter: {
                auto filter = graph.stage<0>().design();
                std::memcpy(&filter, event.filter.image.data(), sizeof filter);
                graph.stage<0>().set_design(filter);
                current.frequency = event.filter.frequency;
                current.resonance = event.filter.resonance;
                ++current.filter_revision;
                break;
            }
            case field::muting:
                current.muted = event.value > 0.F;
                break;
            }
            notify(frame);
        }

        void piece(const audio& input, audio& out, word first, word count) noexcept {
            if (!count) {
                return;
            }
            ca::sources<4> src{&*clock_design, &clock_state, {&midi}, 0};
            const auto     handle_packet = [&](const ca::packet& what, std::size_t offset) noexcept {
                current.midi_gate = (what.words[0] & 0x00f00000U) == 0x00900000U;
                notify(first + static_cast<word>(offset));
            };
            const ca::span<const float> from{input.data() + first, count};
            const ca::span<float>       to{out.data() + first, count};
            const auto written = ca::play(graph, memory.state, memory.workspace, from, to, src, first, handle_packet);
            REQUIRE(written == count && !src.late);
        }

        void process(const plans& schedules, const audio& input, audio& out, word first, word count) noexcept {
            word       cursor = 0;
            const auto cut    = [&](word offset, const change& event) noexcept {
                REQUIRE(offset >= cursor);
                piece(input, out, first + cursor, offset - cursor);
                apply(first + offset, event);
                cursor = offset;
            };
            // At most two windows intersect one call. Their lifetime spans every call.
            const word last = (first + count - 1U) / block;
            for (word index = first / block; index <= last; ++index) {
                REQUIRE(calendar::timeline::visit(schedules[index], {first, trace_epoch}, count, cut) == timing::ok);
            }
            piece(input, out, first + cursor, count - cursor);
        }
    };
    trace render(const plans& schedules, const design& start, word size) noexcept {
        engine dsp{ca::biquad<float, 1>{start} | ca::gain<float, 1>{1, 0}};
        dsp.graph.reset(dsp.memory);
        constexpr ca::midi_queue<4> queue{};
        REQUIRE(queue.push(dsp.midi, {{{0x20903c40U}}, 3}));
        REQUIRE(queue.push(dsp.midi, {{{0x20803c00U}}, 81}));
        REQUIRE(queue.push(dsp.midi, {{{0x20903c40U}}, 115}));
        trace result{};
        audio input{};
        for (word frame = 0; frame < trace_frames; ++frame) {
            input[frame] = frame % 31U == 0 || frame == 94 || frame == 188 ? 0.5F : 0.F;
        }
        for (word first = 0; first < trace_frames; first += size) {
            const auto n = trace_frames - first < size ? trace_frames - first : size;
#ifdef GRIN_RENDER_PROBE
            render_probe::interval guard(n);
#endif
            dsp.process(schedules, input, result.samples, first, n);
        }
        while (const auto* value = reports.front(dsp.output)) {
            result.applied[result.used++] = *value;
            reports.pop(dsp.output);
        }
        for (const auto sample : result.samples) {
            REQUIRE(finite(sample));
            if (std::abs(sample) > result.meter) {
                result.meter = std::abs(sample);
            }
        }
        return result;
    }

    void verify(const trace& output) noexcept {
        constexpr std::array<word, 9> expected{67, 67, 67, 94, 127, 128, 145, 179, 188};
        REQUIRE(output.used == expected.size());
        for (word i = 0; i < output.used; ++i) {
            REQUIRE(output.applied[i].frame == expected[i]);
        }
        REQUIRE(output.applied[0].revision == 1 && output.applied[1].revision == 2);
        REQUIRE(output.applied[2].filter_revision == 0 && output.applied[3].filter_revision == 1
                && output.applied[8].filter_revision == 2);
        REQUIRE(!differs(output.applied[2].frequency, 1000.F) && !differs(output.applied[2].resonance, 1.F));
        REQUIRE(!differs(output.applied[3].frequency, 4000.F) && !differs(output.applied[3].resonance, 1.5F));
        REQUIRE(!differs(output.applied[8].frequency, 2000.F) && !differs(output.applied[8].resonance, 0.75F));
        REQUIRE(output.applied[4].muted && !output.applied[5].muted);
        REQUIRE(!output.applied[6].midi_gate && output.applied[7].midi_gate);
        REQUIRE(!differs(output.samples[127], 0.F) && output.meter > 0.F);
        for (word frame = 145; frame < 179; ++frame) {
            REQUIRE(!differs(output.samples[frame], 0.F));
        }
    }
    void calendar_contract() noexcept {
        calendar pending{};
        pending.start = {64, trace_epoch};
        handle                  token{};
        const calendar::request late{{0, trace_epoch}, ntp - 1, 0, 0, false, {}};
        const calendar::request missed{{63, trace_epoch}, immediate, 0, 0, false, {}};
        REQUIRE(pending.submit(late, token) == timing::ok);
        REQUIRE(pending.submit(missed, token) == timing::ok);
        REQUIRE(pending.submit(missed, token) == timing::ok);
        REQUIRE(pending.submit(missed, token) == timing::ok);
        plans result{};
        result[0].used = 9;
        calendar::counts observed{};
        REQUIRE(pending.seal(clock_map, trace_arrival, 1, result, observed) == timing::full);
        REQUIRE(result[0].used == 9 && observed.late == 0);
        REQUIRE(pending.edit(token, nullptr) == timing::ok && pending.edit(token, nullptr) == timing::stale);
        auto urgent   = missed;
        urgent.urgent = true;
        REQUIRE(pending.submit(missed, token) == timing::ok && pending.edit(token, &urgent) == timing::ok);
        REQUIRE(pending.seal(clock_map, trace_arrival, 1, result, observed) == timing::ok);
        REQUIRE(observed.late == 1 && observed.missed == 3 && result[0].used == 4);
        REQUIRE(pending.edit(token, nullptr) == timing::sealed);
        pending       = {};
        pending.start = {64, trace_epoch + 1};
        REQUIRE(pending.edit(token, nullptr) == timing::stale);
        REQUIRE(pending.submit(missed, token) == timing::stale);
    }
    void mapping_contract() noexcept {
        // A rate correction moves a pending event by three frames. A later
        // correction cannot move it after sealing.
        calendar staged{};
        staged.start = {48000, trace_epoch};
        const calendar::request future{{0, trace_epoch}, ntp + (time_tag{1} << 32U), 0, 0, false, {}};
        handle                  id{};
        REQUIRE(staged.submit(future, id) == timing::ok);
        calendar next_window{};
        next_window.start = {48000 + trace_frames, trace_epoch};
        handle later{};
        REQUIRE(next_window.submit(future, later) == timing::ok);
        REQUIRE(next_window.edit(id, nullptr) == timing::stale && next_window.used == 1);
        REQUIRE(next_window.edit(later, nullptr) == timing::ok);
        auto             nominal = staged;
        plans            a{}, b{};
        calendar::counts counts{};
        REQUIRE(staged.seal(drift, trace_arrival, 0, a, counts) == timing::stale && !staged.closed);
        REQUIRE(staged.seal(drift, trace_arrival, 1, a, counts) == timing::ok);
        REQUIRE(nominal.seal(clock_map, trace_arrival, 1, b, counts) == timing::ok);
        REQUIRE(staged.seal(clock_map, trace_arrival, 1, a, counts) == timing::sealed);
        REQUIRE(a[0].entries[0].offset == 3 && b[0].entries[0].offset == 0);
        // Quiescent restart. Both unsealed handles and sealed plans belong to the old epoch.
        calendar reset{};
        reset.start      = {48000, trace_epoch + 1};
        unsigned   calls = 0;
        const auto visit = [&](word, const change&) noexcept { ++calls; };
        REQUIRE(calendar::timeline::visit(a[0], reset.start, block, visit) == timing::stale && !calls);
        REQUIRE(reset.edit(id, nullptr) == timing::stale);
    }
    void acknowledge(fixture& app, const trace& output) noexcept {
        for (word i = 0; i < output.used; ++i) {
            const auto& seen = output.applied[i];
            if (app.device.hosts[1].target.revision == seen.filter_revision) {
                continue;
            }
            auto next = app.device.hosts;
            REQUIRE(next[1].target.revision + 1U == seen.filter_revision);
            next[1].target   = {app.generation, seen.filter_revision, seen.frequency};
            next[2].target   = {app.generation, seen.filter_revision, seen.resonance};
            app.device.hosts = next;
        }
    }
    void system_contract() noexcept {
        fixture app{};
        app.discover();
        app.edit();
        const auto first = design::from_spec(ca::biquad_spec{}
                                                 .with_frequency(static_cast<double>(controls[1].initial) / 48000.0)
                                                 .with_q(static_cast<double>(controls[2].initial)));
        REQUIRE(first.has_value());

        REQUIRE(!send_filter(app, filter_date, 4000.F, 0.F) && app.owner.used == 2);
        ++app.rejected;
        REQUIRE(send_filter(app, filter_date, 4000.F, 1.5F));
        REQUIRE(send_filter(app, ntp + (1U << 24U), 2000.F, 0.75F));
        app.toggle(127, true);
        app.toggle(128, false);
        plans            plan{};
        calendar::counts stats{};
        REQUIRE(app.owner.seal(drift, trace_arrival, 1, plan, stats) == timing::ok);
        const auto oracle = render(plan, *first, 1);
        verify(oracle);
        auto control = plan;
        REQUIRE(control[1].entries[2].payload.which == field::filter);
        control[1].entries[2].payload = {field::muting, 0.F, 0, {}};
        const auto unfiltered         = render(control, *first, 1);
        REQUIRE(std::memcmp(oracle.samples.data(), unfiltered.samples.data(), 94 * sizeof(float)) == 0);
        REQUIRE(differs(oracle.samples[94], unfiltered.samples[94]));
        control = plan;
        REQUIRE(control[2].entries[1].payload.which == field::filter);
        control[2].entries[1].payload = {field::muting, 0.F, 0, {}};
        const auto unchanged          = render(control, *first, 1);
        REQUIRE(std::memcmp(oracle.samples.data(), unchanged.samples.data(), 188 * sizeof(float)) == 0);
        REQUIRE(differs(oracle.samples[188], unchanged.samples[188]));
        for (word n = 2; n <= block; ++n) {
            const auto result = render(plan, *first, n);
            verify(result);
            REQUIRE(std::memcmp(oracle.samples.data(), result.samples.data(), trace_frames * sizeof(float)) == 0);
        }
        REQUIRE(app.device.hosts[1].target.revision == 0 && app.device.hosts[2].target.revision == 0);
        acknowledge(app, oracle);
        app.reconnect();
        REQUIRE(app.device.hosts[1].target.revision == 2 && app.device.hosts[2].target.revision == 2);
        REQUIRE(!differs(app.device.hosts[1].target.value, 2000.F)
                && !differs(app.device.hosts[2].target.value, 0.75F));
        const auto& final  = oracle.applied[oracle.used - 1U];
        const auto& remote = app.controller.remotes[0].cached;
        REQUIRE(!differs(final.level, remote.value) && final.revision == remote.revision);
        const bool panel_led = !final.muted && final.midi_gate;
        REQUIRE(transmit<led>(app.link, panel_led, 7).tag == 'T');
        REQUIRE(!differs(value_of(transmit<peak>(app.link, oracle.meter, 5)), oracle.meter));
        std::printf(
            "frames=%u calls=1..64 gain=%.2f meter=%.8g revision=%u late=%u missed=%u lost=%u stale=%u rejected=%u\n",
            trace_frames, static_cast<double>(final.level), static_cast<double>(oracle.meter), final.revision,
            stats.late, stats.missed, app.lost, app.stale, app.rejected);
    }
} // namespace
int main() {
    calendar_contract();
    mapping_contract();
    system_contract();
#ifdef GRIN_RENDER_PROBE
    return render_probe::finish();
#else
    return 0;
#endif
}

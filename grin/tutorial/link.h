// Copyright 2026 Timothy Place
#ifndef GRIN_TUTORIAL_LINK_H
#define GRIN_TUTORIAL_LINK_H

#include <cstdio>

#include "grin/remote.h"
#include "voice.h"

namespace synth {
    // A trusted, synchronous cable. Every delivery crosses a real OSC byte boundary.
    struct cable {
        // ANCHOR: owners
        static constexpr grin::binding     link{7, 2};
        static constexpr grin::time_tag    expiry = 100;
        grin::endpoint<controls.size(), 0> instrument{};
        grin::session<3, controls.size()>  host{link.peer, link.session};
        grin::remote<2>                    controller{link};
        // ANCHOR_END: owners

        grin::byte outgoing[128]{};
        grin::byte incoming[128]{};

        cable() noexcept {
            for (std::size_t i = 0; i < controls.size(); ++i) {
                instrument.hosts[i].target = {link.session, 0, controls[i].initial};
            }
        }

        bool serve(grin::bytes packet, grin::time_tag now, grin::bytes& reply) {
            // ANCHOR: serve
            grin::message request{};
            if (!grin::decode(packet, request)) {
                return false;
            }
            constexpr bool allowed = true;
            const auto status = host.request(link.peer, link.session, allowed, now, expiry, controls, instrument.hosts,
                                             request, {incoming, sizeof incoming}, reply);
            // ANCHOR_END: serve
            if (status != grin::outcome::ok) {
                return false;
            }
            std::fwrite(request.path.data, 1, request.path.size, stdout);
            std::fputs(" -> ", stdout);
            return true;
        }

        bool collect(grin::ticket sent, grin::time_tag now, grin::bytes reply, grin::observation& result) {
            // ANCHOR: receive
            grin::message response{};
            if (!grin::decode(reply, response)
                || controller.receive(link, now, response, result) != grin::control_result::ok
                || !sent.accepts(result.request)) {
                return false;
            }
            // ANCHOR_END: receive
            std::fwrite(response.path.data, 1, response.path.size, stdout);
            std::printf(" id=%lu revision=%lu value=%.2f\n", static_cast<unsigned long>(result.request.id),
                        static_cast<unsigned long>(result.value.revision), static_cast<double>(result.value.value));
            return true;
        }

        // ANCHOR: exchange
        bool exchange(grin::intent kind, const grin::parameter& control, float value, grin::time_tag now,
                      grin::observation& result) {
            grin::ticket sent{};
            grin::bytes  packet{}, reply{};
            if (controller.submit(kind, control, value, now, expiry, {outgoing, sizeof outgoing}, packet, sent)
                != grin::outcome::ok) {
                return false;
            }
            return serve(packet, now, reply) && collect(sent, now, reply, result);
        }
        // ANCHOR_END: exchange
    };
} // namespace synth

#endif

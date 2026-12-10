// Copyright 2026 Timothy Place

package CatenaeThreads {
    doc /*
     * The two threads of a junction: who calls each member function, and from which side. Each
     * message's item is a member function of the junction and each message names the
     * requirements whose tests pin it, which scripts/check_model.py finds in the header and in
     * the tests. A mailbox's threads, and the other junctions', are the whole model's (pull
     * request 4 of CA).
     */
    private import CatenaeMetadata::*;
    private import CatenaeContracts::Frames;

    item def Push :> Frames {
        @Operation { member = "push"; header = "include/catenae/handoff.h"; }
    }
    item def Pull :> Frames {
        @Operation { member = "pull"; header = "include/catenae/handoff.h"; }
    }
    item def Restart {
        @Operation { member = "restart"; header = "include/catenae/handoff.h"; }
    }
    item def Report {
        @Operation { member = "report"; header = "include/catenae/handoff.h"; }
    }

    part def Thread {
        doc /* One thread of execution: a call site that runs at its own pace. */
    }

    occurrence def HandoffThreads {
        doc /*
         * A producer thread pushes up to Push frames at a time and a consumer thread pulls them,
         * at one clock. The consumer restarts the ring while the producer runs, and any thread
         * reads its report (drawn here from the consumer, as a message has one sender); a reset is
         * made while neither runs.
         */
        part producer : Thread;
        part consumer : Thread;
        part ring : ThreadsAndClocks::Handoff;

        message push of Push from producer to ring {
            @Pinned { requirements = ("CAT-HANDOFF-005", "CAT-HANDOFF-016"); }
        }
        message pull of Pull from consumer to ring {
            @Pinned { requirements = ("CAT-HANDOFF-001", "CAT-HANDOFF-011", "CAT-HANDOFF-002"); }
        }
        message restart of Restart from consumer to ring {
            @Pinned { requirements = "CAT-HANDOFF-004"; }
        }
        message report of Report from consumer to ring {
            @Pinned { requirements = "CAT-HANDOFF-012"; }
        }
    }
}

// Copyright 2026 Timothy Place

package CatenaeThreads {
    doc /*
     * Who calls what, and from which thread. A message's payload is the operation it calls, an
     * action of the receiving part's contract, and each message names the requirements whose
     * tests pin it, which scripts/check_model.py finds in the tests; the operation it finds in
     * the receiving part, and so in the header the part owns.
     */
    private import CatenaeMetadata::*;
    private import CatenaeContracts::*;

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
        message report of ReportOf from consumer to ring {
            @Pinned { requirements = "CAT-HANDOFF-012"; }
        }
    }

    occurrence def RedesignAcrossThreads {
        doc /*
         * A design made on a control thread reaches a running stage on the audio thread: the
         * control thread makes it outside the audio path, the stage asking its designer, and posts
         * it; the audio thread takes it between calls and sets it, and the next run applies it.
         * Nobody waits, and a design not yet taken is replaced by a newer one.
         */
        part control : Thread;
        part audio : Thread;
        part stage : RecursiveFilters::Biquad;
        part designer : RecursiveFilters::BiquadDesign;
        part box : ThreadsAndClocks::Mailbox;

        message make of Make from control to stage {
            @Pinned { requirements = "CAT-STAGE-017"; }
        }
        message design of Make from stage to designer {
            @Pinned { requirements = "CAT-BIQUAD-DESIGN-001"; }
        }
        message post of Post from control to box {
            @Pinned { requirements = "CAT-MAILBOX-001"; }
        }
        message take of Take from audio to box {
            @Pinned { requirements = ("CAT-MAILBOX-001", "CAT-MAILBOX-002"); }
        }
        message set of SetDesign from audio to stage {
            @Pinned { requirements = "CAT-STAGE-014"; }
        }
        message run of Run from audio to stage {
            @Pinned { requirements = "CAT-BIQUAD-001"; }
        }
    }
}

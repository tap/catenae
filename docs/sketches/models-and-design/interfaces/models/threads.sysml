// Copyright 2026 Timothy Place

package CatenaeThreads {
    doc /*
     * Who calls what, and from which thread. A message goes from a thread to an operation of the
     * part it calls, which resolves the operation by name; it is typed by that operation's action
     * definition, and names the requirements whose tests pin it. A part a thread owns is called
     * by that thread alone; a junction and a mailbox are owned by no thread, each of their sides
     * called by one; a type-level lifeline receives the static calls. Successions order each
     * thread's messages, and two threads' only where a value passes through a junction or a
     * mailbox; messages they leave unordered may run in either order.
     */
    private import CatenaeMetadata::*;
    private import CatenaeContracts::*;

    part def Thread {
        doc /* One thread of execution: a call site that runs at its own pace. */
    }

    occurrence def HandoffThreads {
        doc /*
         * A producer thread pushes and a consumer thread pulls, at one clock, neither waiting
         * for the other, so a push and a pull run in either order. The consumer restarts the ring
         * while the producer runs and reads its report; a reset is made while neither runs.
         */
        part producer : Thread;
        part consumer : Thread;
        part ring : ThreadsAndClocks::Handoff;

        message push of Push from producer to ring.push {
            @Pinned { requirements = ("CAT-HANDOFF-005", "CAT-HANDOFF-016"); }
        }
        message pull of Pull from consumer to ring.pull {
            @Pinned { requirements = ("CAT-HANDOFF-001", "CAT-HANDOFF-011", "CAT-HANDOFF-002"); }
        }
        message restart of Restart from consumer to ring.restart {
            @Pinned { requirements = "CAT-HANDOFF-004"; }
        }
        message report of ReportOf from consumer to ring.report {
            @Pinned { requirements = "CAT-HANDOFF-012"; }
        }
        first pull then restart;
        first restart then report;
    }

    occurrence def RedesignAcrossThreads {
        doc /*
         * A design made on a control thread reaches a running stage on the audio thread: the
         * control thread makes it outside the audio path and posts it; the audio thread takes it
         * between calls and sets it, and the next run applies it. Nobody waits, and a design not
         * yet taken is replaced by a newer one.
         */
        part control : Thread;
        part audio : Thread {
            part stage : RecursiveFilters::Biquad;
        }
        part biquadType : RecursiveFilters::Biquad {
            @TypeLevel;
        }
        part box : ThreadsAndClocks::Mailbox;

        message from_spec of FromSpec from control to biquadType.from_spec {
            @Pinned { requirements = "CAT-STAGE-017"; }
        }
        message post of Post from control to box.post {
            @Pinned { requirements = "CAT-MAILBOX-001"; }
        }
        message take of Take from audio to box.take {
            @Pinned { requirements = ("CAT-MAILBOX-001", "CAT-MAILBOX-002"); }
        }
        message set of SetDesign from audio to audio.stage.set_design {
            @Pinned { requirements = "CAT-STAGE-014"; }
        }
        message run of Run from audio to audio.stage.run {
            @Pinned { requirements = "CAT-BIQUAD-001"; }
        }
        first from_spec then post;
        first post then take;
        first take then set;
        first set then run;
    }
}

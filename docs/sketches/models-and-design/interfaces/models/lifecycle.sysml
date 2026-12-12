// Copyright 2026 Timothy Place

package CatenaeLifecycle {
    doc /*
     * A stage's lifecycle, and a chain's, which adds the flush. All-zero storage is a state not
     * yet reset; the configuration resets it before its first use, and a design is set between
     * calls. A chain's flush zero-pads the input by the tail and can be resumed; input or a reset
     * clears its progress. Each accepted item is a member function of the stage contract and each
     * transition names the requirements whose tests pin it, which scripts/check_model.py finds in
     * the header and in the tests. A junction and a mailbox rest at zero and keep no such word;
     * their lifecycles are the whole model's (the fourth pull request of CA).
     */
    private import CatenaeMetadata::*;

    item def Reset {
        @Operation { member = "reset"; header = "include/catenae/stage_traits.h"; }
    }
    item def SetDesign {
        @Operation { member = "set_design"; header = "include/catenae/chain.h"; }
    }
    item def Process {
        @Operation { member = "process"; header = "include/catenae/chain.h"; }
    }
    item def Flush {
        @Operation { member = "flush"; header = "include/catenae/chain.h"; }
    }

    state def StageLifecycle {
        entry; then notReset;

        state notReset {
            doc /* All-zero storage: a state no configuration has reset. */
        }
        state ready {
            doc /* Reset: it processes, and takes a design between calls. */
        }

        transition resetFirst
            first notReset
            accept Reset
            then ready {
            @Pinned { requirements = ("CAT-STAGE-011", "CAT-STAGE-003"); }
        }
        transition resetAgain
            first ready
            accept Reset
            then ready {
            @Pinned { requirements = "CAT-STAGE-011"; }
        }
        transition designBetweenCalls
            first ready
            accept SetDesign
            then ready {
            @Pinned { requirements = "CAT-STAGE-014"; }
        }
    }

    state def ChainLifecycle :> StageLifecycle {
        doc /* A chain's: a stage's, and a flush that can be resumed. */

        state flushing {
            doc /* Part of a flush written: the flush counts down what is left of the tail. */
        }

        transition flushStarts
            first ready
            accept Flush
            then flushing {
            @Pinned { requirements = "CAT-CHAIN-006"; }
        }
        transition flushResumes
            first flushing
            accept Flush
            then flushing {
            @Pinned { requirements = "CAT-CHAIN-006"; }
        }
        transition processClearsFlush
            first flushing
            accept Process
            then ready {
            doc /* It carries on as after the zero frames the flush has fed. */
            @Pinned { requirements = "CAT-CHAIN-006"; }
        }
        transition resetClearsFlush
            first flushing
            accept Reset
            then ready {
            @Pinned { requirements = "CAT-CHAIN-006"; }
        }
    }
}

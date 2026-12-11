// Copyright 2026 Timothy Place

package ThreadsAndClocks {
    doc /*
     * The junctions and the mailbox: what joins two threads of one clock or of two, and the two
     * functions that put a chain on either side of a junction. The asynchronous converter, a
     * junction of two clocks, is the whole model's.
     */
    private import ScalarValues::*;
    private import CatenaeMetadata::*;
    private import CatenaeContracts::Format;
    private import CatenaeLibraryRequirements::*;

    dependency from ThreadsAndClocks to Contracts;

    action def Serves {
        doc /* static constexpr: whether pulls of up to largest_pull frames never run it dry, when
             * quantum divides every push and every pull. */
        in largest_pull : Natural;
        in quantum : Natural;
        out serves : Boolean;
    }
    action def Feed {
        doc /* feeding: the chain run a block at a time on the producer's thread, each block's
             * output pushed; returns the frames the junction kept. */
        inout junction_state : CatenaeContracts::State;
        inout st : CatenaeContracts::State;
        inout ws : CatenaeContracts::Workspace;
        in input : CatenaeContracts::Frames;
        out kept : Natural;
    }
    action def FedFrom {
        doc /* fed_by: exactly the frames asked for on the consumer's thread, the chain run over
             * one pull of the junction at most. */
        inout junction_state : CatenaeContracts::State;
        inout st : CatenaeContracts::State;
        inout ws : CatenaeContracts::Workspace;
        out output : CatenaeContracts::Frames;
        out real : Natural;
    }

    part def Handoff :> CatenaeContracts::Junction {
        doc /* handoff<S, Ch, Capacity, Target, Push>: a ring of frames between two threads of
             * one clock, paying out from a fill of Target frames. */
        @Owns { paths = "include/catenae/handoff.h"; }
        @Public { header = "include/catenae/handoff.h"; }
        @Specified { documents = "requirements/handoff.sdoc"; }
        @Detailed { notebook = "design/threads.md"; }
        attribute S : Format;
        attribute Ch : Natural;
        attribute Capacity : Natural;
        attribute Target : Natural;
        attribute Push : Natural;
        action serves : Serves;
    }

    part def Mailbox :> CatenaeContracts::Mailbox {
        doc /* mailbox<T>: one value from one thread to one other, a triple buffer, the newest
             * winning and nobody waiting. */
        @Owns { paths = "include/catenae/mailbox.h"; }
        @Public { header = "include/catenae/mailbox.h"; }
        @Specified { documents = "requirements/mailbox.sdoc"; }
        @Detailed { notebook = "design/threads.md"; }
        attribute T;
    }

    part def Feeding :> CatenaeContracts::Component {
        doc /* feeding(junction, ..., chain, ...): a chain on a junction's producer side, run a
             * block at a time, each block's output pushed. */
        @Owns { paths = "include/catenae/feeding.h"; }
        @Public { header = "include/catenae/feeding.h"; }
        @Specified { documents = "requirements/feeding.sdoc"; }
        @Detailed { notebook = "design/threads.md"; }

        ref part junction : CatenaeContracts::Junction {
            doc /* Any junction: what it pushes into. */
        }
        ref part chain : Contracts::Chain {
            doc /* Any chain, a stage: what it runs. */
        }
        action feeding : Feed {
            perform chain.process;
            perform junction.push;
        }
    }

    part def FedBy :> CatenaeContracts::Component {
        doc /* fed_by(junction, ..., chain, ...): a chain on a junction's consumer side, exactly
             * the frames asked for, at most one pull a request. */
        @Owns { paths = "include/catenae/fed_by.h"; }
        @Public { header = "include/catenae/fed_by.h"; }
        @Specified { documents = "requirements/fed_by.sdoc"; }
        @Detailed { notebook = "design/threads.md"; }
        attribute MaxRequest : Natural;

        ref part junction : CatenaeContracts::Junction {
            doc /* Any junction: what it pulls from. */
        }
        ref part chain : Contracts::Chain {
            doc /* Any chain, a stage: what it runs. */
        }
        action fed_by : FedFrom {
            perform junction.pull;
            perform chain.process;
        }
    }

    part def ThreadsAndClocksFamily {
        doc /* The family's components, and the library requirements each satisfies. */
        part handoff : Handoff;
        part mailbox : Mailbox;
        part feeding : Feeding;
        part fedBy : FedBy;

        satisfy 'CAT-LIB-007' by handoff;
        satisfy 'CAT-LIB-014' by handoff;
        satisfy 'CAT-LIB-021' by handoff;
        satisfy 'CAT-LIB-023' by handoff;
        satisfy 'CAT-LIB-008' by mailbox;
        satisfy 'CAT-LIB-014' by mailbox;
        satisfy 'CAT-LIB-023' by mailbox;
        satisfy 'CAT-LIB-007' by feeding;
        satisfy 'CAT-LIB-014' by feeding;
        satisfy 'CAT-LIB-021' by feeding;
        satisfy 'CAT-LIB-007' by fedBy;
        satisfy 'CAT-LIB-014' by fedBy;
        satisfy 'CAT-LIB-021' by fedBy;
    }
}

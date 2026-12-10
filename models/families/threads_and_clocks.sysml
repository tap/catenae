// Copyright 2026 Timothy Place

package ThreadsAndClocks {
    doc /*
     * The junctions and the mailbox: what joins two threads of one clock or of two. In the model's
     * pilot it holds handoff alone; the rest of the family is the whole model's.
     */
    private import ScalarValues::*;
    private import CatenaeMetadata::*;
    private import CatenaeContracts::Format;
    private import CatenaeLibraryRequirements::*;

    dependency from ThreadsAndClocks to Contracts;

    part def Handoff :> CatenaeContracts::Junction {
        doc /* handoff<S, Ch, Capacity, Target, Push>: a ring of frames between two threads of
             * one clock, paying out from a fill of Target frames. */
        @Owns { paths = "include/catenae/handoff.h"; }
        @Public { header = "include/catenae/handoff.h"; }
        @Specified { documents = "requirements/handoff.sdoc"; }
        attribute S : Format;
        attribute Ch : Natural;
        attribute Capacity : Natural;
        attribute Target : Natural;
        attribute Push : Natural;
    }

    part def ThreadsAndClocksFamily {
        doc /* The family's components, and the library requirements each satisfies. */
        part handoff : Handoff;

        satisfy 'CAT-LIB-007' by handoff;
        satisfy 'CAT-LIB-014' by handoff;
        satisfy 'CAT-LIB-021' by handoff;
        satisfy 'CAT-LIB-023' by handoff;
    }
}

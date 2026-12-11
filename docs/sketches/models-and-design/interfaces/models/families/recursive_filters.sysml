// Copyright 2026 Timothy Place

package RecursiveFilters {
    doc /*
     * The recursive filters: the biquad cascade, its designer and its ramped form, the
     * state-variable filter and its designer, and the kernels they share. They rest on the
     * contracts alone.
     */
    private import ScalarValues::*;
    private import CatenaeMetadata::*;
    private import CatenaeContracts::Format;
    private import CatenaeLibraryRequirements::*;

    dependency from RecursiveFilters to Contracts;

    enum def BiquadOverflow {
        doc /* What a fixed-point section does with a joint past its word. */
        unchecked;
        saturates;
    }

    item def Rows {
        doc /* A cascade's sections, b0, b1, b2, a1 and a2 each, in the stage's coefficient type. */
    }
    item def Numbers {
        doc /* What a design says of itself: latency, tails and residue. */
    }

    action def CascadeBlock {
        doc /* biquad_cascade_block: a block of frames through every section, channel by channel,
             * the state's histories carried. */
        in rows : Rows;
        inout st : CatenaeContracts::State;
        in input : CatenaeContracts::Frames;
        out output : CatenaeContracts::Frames;
    }
    action def FixedBlock {
        doc /* biquad_fixed_block: the same in fixed point, Q2.30 rows and a gain shift, its joints
             * wrapping or saturating. */
        in rows : Rows;
        in shift : Integer;
        inout st : CatenaeContracts::State;
        in input : CatenaeContracts::Frames;
        out output : CatenaeContracts::Frames;
    }
    action def FromTable {
        doc /* A design from its rows and numbers, checked: poles inside the unit circle,
             * coefficients finite, a gain shift of 0 to 3 in fixed point. */
        in rows : Rows;
        in numbers : Numbers;
        out design : CatenaeContracts::Design;
    }
    action def SvfFrame {
        doc /* svf_frame: one frame of one section over the design's words. */
        in row : Rows;
        inout st : CatenaeContracts::State;
        in input : CatenaeContracts::Frames;
        out output : CatenaeContracts::Frames;
    }
    action def SvfRampRow {
        doc /* svf_ramp_row: a ramp frame's words, the goal less a step times the frames left. */
        in goal : Rows;
        in left : Natural;
        out row : Rows;
    }
    action def SvfDerived {
        doc /* svf_derived: a1 and a2 from g and k. */
        in row : Rows;
        out derived : Rows;
    }
    action def SvfCheck {
        doc /* svf_damped and svf_sum_fits: whether a section's words are damped, and whether its
             * sums fit the fixed-point kernel's word. */
        in row : Rows;
        out holds : Boolean;
    }

    part def Biquad :> CatenaeContracts::Stage, CatenaeContracts::RestsAtZero,
                       CatenaeContracts::Designed, CatenaeContracts::MadeByDesigner {
        doc /* biquad<S, Ch, Sections, Overflow>: a cascade of second-order sections. */
        @Owns { paths = "include/catenae/biquad.h"; }
        @Public { header = "include/catenae/biquad.h"; }
        @Specified { documents = "requirements/biquad.sdoc"; }
        attribute S : Format;
        attribute Ch : Natural;
        attribute Sections : Natural;
        attribute Overflow : BiquadOverflow;

        ref part designer : BiquadDesign {
            doc /* make() asks it for a design; the latency, tails and residue are the design's. */
        }
        ref part kernel : BiquadKernel {
            doc /* The floating-point sections. */
        }
        ref part fixedKernel : IirFixed {
            doc /* The fixed-point sections. */
        }
        action :>> run {
            perform kernel.biquad_cascade_block;
            perform fixedKernel.biquad_fixed_block;
        }
        action :>> make {
            perform designer.make;
        }
        action :>> latency {
            perform designer.latency;
        }
        action :>> tail_frames {
            perform designer.tail_frames;
        }
        action :>> practical_tail_frames {
            perform designer.practical_tail_frames;
        }
    }
    part def BiquadDesign :> CatenaeContracts::Designer {
        doc /* biquad_design<S, Sections>: the cookbook's designs and the Butterworth's, their
             * fixed-point scaling, tails and residue, made once outside the audio path. */
        @Owns {
            paths = (
                "include/catenae/biquad_design.h",
                "include/catenae/detail/recursive_tail.h",
                "src/biquad_design.cpp"
            );
        }
        @Public { header = "include/catenae/biquad_design.h"; }
        @Specified { documents = "requirements/biquad_design.sdoc"; }
        attribute S : Format;
        attribute Sections : Natural;
        action from_table : FromTable;
        action latency : CatenaeContracts::LatencyOf;
        action tail_frames : CatenaeContracts::Tail;
        action practical_tail_frames : CatenaeContracts::Tail;
    }
    part def BiquadKernel :> CatenaeContracts::Component {
        doc /* The floating section, transposed direct form II, a frame at a time or over a block. */
        @Owns { paths = "include/catenae/detail/biquad_kernel.h"; }
        @Specified { documents = "requirements/biquad_kernel.sdoc"; }
        action biquad_cascade_block : CascadeBlock;
    }
    part def IirFixed :> CatenaeContracts::Component {
        doc /* The fixed-point sections, wrapping or saturating. */
        @Owns { paths = "include/catenae/detail/iir_fixed.h"; }
        @Specified { documents = "requirements/iir_fixed.sdoc"; }
        action biquad_fixed_block : FixedBlock;
    }
    part def RampedBiquad :> CatenaeContracts::Stage, CatenaeContracts::RestsAtZero,
                             CatenaeContracts::Designed {
        doc /* ramped_biquad<S, Ch, Sections, Overflow>: a biquad at rest that ramps every
             * coefficient to a new filter. */
        @Owns { paths = "include/catenae/ramped_biquad.h"; }
        @Public { header = "include/catenae/ramped_biquad.h"; }
        @Specified { documents = "requirements/ramped_biquad.sdoc"; }
        attribute S : Format;
        attribute Ch : Natural;
        attribute Sections : Natural;
        attribute Overflow : BiquadOverflow;

        ref part kernel : BiquadKernel;
        ref part fixedKernel : IirFixed;
        action :>> run {
            doc /* At rest, the biquad's block; while a ramp runs, a frame at a time. */
            perform kernel.biquad_cascade_block;
            perform fixedKernel.biquad_fixed_block;
        }
    }
    part def Svf :> CatenaeContracts::Stage, CatenaeContracts::RestsAtZero,
                    CatenaeContracts::Designed, CatenaeContracts::MadeByDesigner {
        doc /* svf<S, Ch, Sections>: the state-variable filter whose design moves, ramped to. */
        @Owns { paths = "include/catenae/svf.h"; }
        @Public { header = "include/catenae/svf.h"; }
        @Specified { documents = "requirements/svf.sdoc"; }
        @Detailed { notebook = "design/svf.md"; }
        attribute S : Format;
        attribute Ch : Natural;
        attribute Sections : Natural;

        ref part designer : SvfDesign;
        ref part kernel : SvfKernel;
        action :>> run {
            perform kernel.svf_frame;
            perform kernel.svf_ramp_row;
            perform kernel.svf_derived;
        }
        action :>> make {
            perform designer.make;
        }
    }
    part def SvfKernel :> CatenaeContracts::Component {
        doc /* The state-variable filter's frame, its ramp's words and the words derived from g
             * and k, in floating point and over 32- and 64-bit states in fixed point. Shared by
             * the stage and its designer, so a part of its own: owned by the stage, the designer's
             * include of it made the two parts a cycle. */
        @Owns { paths = "include/catenae/detail/svf_kernel.h"; }
        @Specified { documents = "requirements/svf.sdoc"; }
        @Detailed { notebook = "design/svf.md"; }
        action svf_frame : SvfFrame;
        action svf_ramp_row : SvfRampRow;
        action svf_derived : SvfDerived;
        action svf_damped : SvfCheck;
        action svf_sum_fits : SvfCheck;
    }
    part def SvfDesign :> CatenaeContracts::Designer {
        doc /* svf_design<S, Sections>: the designer that works in the stage's own type. */
        @Owns { paths = ("include/catenae/svf_design.h", "src/svf_design.cpp"); }
        @Public { header = "include/catenae/svf_design.h"; }
        @Specified { documents = "requirements/svf_design.sdoc"; }
        @Detailed { notebook = "design/svf.md"; }
        attribute S : Format;
        attribute Sections : Natural;

        ref part kernel : SvfKernel;
        action :>> make {
            doc /* The words a design holds, each section checked damped and its sums inside the
                 * kernel's word. */
            perform kernel.svf_derived;
            perform kernel.svf_damped;
            perform kernel.svf_sum_fits;
        }
    }

    // What a part uses without calling it: a type, a constant, a word's width.
    dependency from BiquadDesign to BiquadKernel;
    dependency from BiquadDesign to IirFixed;
    dependency from IirFixed to BiquadKernel;
    dependency from RampedBiquad to Biquad;
    dependency from RampedBiquad to BiquadDesign;
    dependency from SvfKernel to IirFixed;

    part def RecursiveFiltersFamily {
        doc /* The family's components, and the library requirements each satisfies. */
        part biquad : Biquad;
        part biquadDesign : BiquadDesign;
        part biquadKernel : BiquadKernel;
        part iirFixed : IirFixed;
        part rampedBiquad : RampedBiquad;
        part svf : Svf;
        part svfKernel : SvfKernel;
        part svfDesign : SvfDesign;

        satisfy 'CAT-LIB-001' by biquad;
        satisfy 'CAT-LIB-014' by biquad;
        satisfy 'CAT-LIB-024' by biquad;
        satisfy 'CAT-LIB-013' by biquadDesign;
        satisfy 'CAT-LIB-024' by biquadDesign;
        satisfy 'CAT-LIB-024' by biquadKernel;
        satisfy 'CAT-LIB-025' by biquadKernel;
        satisfy 'CAT-LIB-025' by iirFixed;
        satisfy 'CAT-LIB-001' by rampedBiquad;
        satisfy 'CAT-LIB-014' by rampedBiquad;
        satisfy 'CAT-LIB-001' by svf;
        satisfy 'CAT-LIB-014' by svf;
        satisfy 'CAT-LIB-024' by svf;
        satisfy 'CAT-LIB-013' by svfDesign;
        satisfy 'CAT-LIB-024' by svfKernel;
        satisfy 'CAT-LIB-025' by svfKernel;
    }
}

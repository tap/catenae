// Copyright 2026 Timothy Place

package RecursiveFilters {
    doc /*
     * The recursive filters: the biquad cascade, its designer and its ramped form, the
     * state-variable filter and its designer, and the kernels they share. They rest on the
     * contracts alone.
     */
    private import ScalarValues::*;
    private import CatenaeMetadata::*;
    private import CatenaeContracts::*;
    private import CatenaeLibraryRequirements::*;

    dependency from RecursiveFilters to Contracts;

    enum def BiquadOverflow {
        doc /* What a fixed-point section does with a joint past its word. */
        @Underlying { type = "std::uint8_t"; }
        unchecked;
        saturates;
    }

    item def BiquadSpec :> Spec {
        doc /* What the biquad's designer is asked for. */
        @Spelled { cpp = "catenae::biquad_spec"; declaration = "struct biquad_spec;"; }
    }
    item def BiquadRows {
        doc /* A cascade's sections, in order. */
        @Spelled { cpp = "typename {P}::table_type"; }
    }
    item def BiquadNumbers {
        doc /* What a biquad design says of itself. */
        @Spelled { cpp = "catenae::biquad_numbers"; declaration = "struct biquad_numbers;"; }
    }
    item def SvfSpec :> Spec {
        doc /* What the state-variable filter's designer is asked for. */
        @Spelled { cpp = "catenae::svf_spec<{S}>"; declaration = "template <typename S> struct svf_spec;"; }
    }
    item def SvfRows {
        doc /* A state-variable design's sections, in order. */
        @Spelled { cpp = "typename {P}::table_type"; }
    }
    item def SvfNumbers {
        doc /* What a state-variable design says of itself. */
        @Spelled { cpp = "catenae::svf_numbers"; declaration = "struct svf_numbers;"; }
    }
    item def SvfDerived {
        doc /* The words a state-variable design derives from its rows. */
        @Spelled { cpp = "typename {P}::derived_type"; }
    }

    calc def BiquadFromTable {
        doc /* A biquad design from its rows and numbers, checked. */
        @Static;
        @Nothrow;
        in rows : BiquadRows;
        in numbers : BiquadNumbers;
        in gain_shift : Int;
        return design : Itself;
    }
    calc def SvfFromTable {
        doc /* A state-variable design from its rows and numbers, checked. */
        @Static;
        @Nothrow;
        in rows : SvfRows;
        in numbers : SvfNumbers;
        in ramp_frames : Word32;
        return design : Itself;
    }
    calc def RampedMake {
        doc /* The ramped biquad of a designer's design and a ramp length. */
        @Static;
        @Nothrow;
        in spec : BiquadSpec;
        in ramp_frames : Word32;
        return made : Made;
    }
    calc def BiquadTable {
        doc /* A biquad design's sections. */
        @Nothrow;
        return rows : BiquadRows { @ConstReference; }
    }
    calc def BiquadNumbersOf {
        doc /* A biquad design's numbers. */
        @Nothrow;
        return numbers : BiquadNumbers { @ConstReference; }
    }
    calc def SvfRowsOf {
        doc /* A state-variable design's sections. */
        @Nothrow;
        return rows : SvfRows { @ConstReference; }
    }
    calc def SvfDerivedOf {
        doc /* A state-variable design's derived words. */
        @Nothrow;
        return derived : SvfDerived { @ConstReference; }
    }
    calc def SvfNumbersOf {
        doc /* A state-variable design's numbers. */
        @Nothrow;
        return numbers : SvfNumbers { @ConstReference; }
    }
    calc def RampFrames {
        doc /* A design's ramp length. */
        @Nothrow;
        return frames : Word32;
    }
    calc def GainShift {
        doc /* A fixed-point design's gain shift. */
        @Nothrow;
        @CallForm { reason = "static in floating point and a member in fixed point, by the format"; }
        return shift : Int;
    }

    part def Biquad :> Stage, Plain, RestsAtZero, Designed, MadeByDesigner {
        doc /* biquad<S, Ch, Sections, Overflow>: a cascade of second-order sections. */
        @Owns { paths = "include/catenae/biquad.h"; }
        @Public { header = "include/catenae/biquad.h"; }
        @Specified { documents = "requirements/biquad.sdoc"; }
        #TemplateParameter attribute S : Format;
        #TemplateParameter attribute Ch : Size;
        #TemplateParameter attribute Sections : Size;
        #TemplateParameter attribute Overflow : BiquadOverflow;
        port :>> input {
            attribute :>> format = S;
            attribute :>> channels = Ch;
        }
        port :>> output {
            attribute :>> format = S;
            attribute :>> channels = Ch;
        }

        ref part designer : BiquadDesign {
            doc /* The design it runs, held by value. */
        }
        ref part kernel : BiquadKernel;
        ref part fixedKernel : IirFixed;
        action :>> run {
            perform designer.table;
            perform designer.gain_shift;
            perform kernel.biquad_cascade_block;
            perform fixedKernel.biquad_fixed_block;
        }
        action :>> make {
            in :>> spec : BiquadSpec;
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
        action :>> flush_residue {
            perform designer.flush_residue;
        }
    }
    part def BiquadDesign :> Designer {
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
        #TemplateParameter attribute S : Format;
        #TemplateParameter attribute Sections : Size;
        action :>> make {
            in :>> spec : BiquadSpec;
        }
        action from_table : BiquadFromTable;
        action table : BiquadTable;
        action numbers : BiquadNumbersOf;
        action gain_shift : GainShift;
        action latency : LatencyOf {
            @Nothrow;
        }
        action tail_frames : Tail {
            @Nothrow;
        }
        action practical_tail_frames : PracticalTail {
            @Nothrow;
        }
        action flush_residue : Residue {
            @Nothrow;
        }
    }
    part def BiquadKernel :> Component {
        doc /* The floating section, transposed direct form II, a frame at a time or over a block. */
        @Owns { paths = "include/catenae/detail/biquad_kernel.h"; }
        @Specified { documents = "requirements/biquad_kernel.sdoc"; }
        action biquad_cascade_block;
        action biquad_cascade_frame;
    }
    part def IirFixed :> Component {
        doc /* The fixed-point sections, wrapping or saturating. */
        @Owns { paths = "include/catenae/detail/iir_fixed.h"; }
        @Specified { documents = "requirements/iir_fixed.sdoc"; }
        action biquad_fixed_block;
        action biquad_fixed_frame;
        action shift_toward_zero;
        action twos_complement;
        action low_word;
    }
    part def RampedBiquad :> Stage, Plain, Resets, Designed {
        doc /* ramped_biquad<S, Ch, Sections, Overflow>: a biquad at rest that ramps every
             * coefficient to a new filter. */
        @Owns { paths = "include/catenae/ramped_biquad.h"; }
        @Public { header = "include/catenae/ramped_biquad.h"; }
        @Specified { documents = "requirements/ramped_biquad.sdoc"; }
        #TemplateParameter attribute S : Format;
        #TemplateParameter attribute Ch : Size;
        #TemplateParameter attribute Sections : Size;
        #TemplateParameter attribute Overflow : BiquadOverflow;
        port :>> input {
            attribute :>> format = S;
            attribute :>> channels = Ch;
        }
        port :>> output {
            attribute :>> format = S;
            attribute :>> channels = Ch;
        }

        ref part designer : BiquadDesign;
        ref part kernel : BiquadKernel;
        ref part fixedKernel : IirFixed;
        action make : RampedMake {
            perform designer.make;
        }
        action :>> run {
            doc /* At rest, the biquad's block; while a ramp runs, a frame at a time. */
            perform designer.table;
            perform designer.gain_shift;
            perform kernel.biquad_cascade_block;
            perform fixedKernel.biquad_fixed_block;
            perform kernel.biquad_cascade_frame;
            perform fixedKernel.biquad_fixed_frame;
            perform fixedKernel.shift_toward_zero;
            perform fixedKernel.twos_complement;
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
        action :>> flush_residue {
            perform designer.flush_residue;
        }
    }
    part def Svf :> Stage, Plain, Resets, Designed, MadeByDesigner {
        doc /* svf<S, Ch, Sections>: the state-variable filter whose design moves, ramped to. Its
             * kernel's functions are the design notebook's units. */
        @Owns { paths = ("include/catenae/svf.h", "include/catenae/detail/svf_kernel.h"); }
        @Public { header = "include/catenae/svf.h"; }
        @Specified { documents = "requirements/svf.sdoc"; }
        @Detailed { notebook = "design/svf.md"; }
        #TemplateParameter attribute S : Format;
        #TemplateParameter attribute Ch : Size;
        #TemplateParameter attribute Sections : Size;
        port :>> input {
            attribute :>> format = S;
            attribute :>> channels = Ch;
        }
        port :>> output {
            attribute :>> format = S;
            attribute :>> channels = Ch;
        }

        ref part designer : SvfDesign;
        ref part fixedKernel : IirFixed;
        action :>> run {
            perform designer.rows;
            perform designer.'derived';
            perform fixedKernel.twos_complement;
            perform fixedKernel.low_word;
            perform svf_frame;
            perform svf_ramp_row;
            perform svf_derived;
        }
        action :>> make {
            in :>> spec : SvfSpec;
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
        action :>> flush_residue {
            perform designer.flush_residue;
        }
        action svf_frame { @Unchecked { reason = "a function template of its kernel"; } }
        action svf_ramp_row { @Unchecked { reason = "a function template of its kernel"; } }
        action svf_derived { @Unchecked { reason = "a function template of its kernel"; } }
        action svf_damped { @Unchecked { reason = "a function template of its kernel"; } }
        action svf_sum_fits { @Unchecked { reason = "a function template of its kernel"; } }
        action svf_word_of { @Unchecked { reason = "a function template of its kernel"; } }
        action svf_finite_number { @Unchecked { reason = "a function template of its kernel"; } }
        action svf_finite { @Unchecked { reason = "a function template of its kernel"; } }
        action svf_half_damping { @Unchecked { reason = "a function template of its kernel"; } }
    }
    part def SvfDesign :> Designer {
        doc /* svf_design<S, Sections>: the designer that works in the stage's own type. */
        @Owns { paths = ("include/catenae/svf_design.h", "src/svf_design.cpp"); }
        @Public { header = "include/catenae/svf_design.h"; }
        @Specified { documents = "requirements/svf_design.sdoc"; }
        @Detailed { notebook = "design/svf.md"; }
        #TemplateParameter attribute S : Format;
        #TemplateParameter attribute Sections : Size;

        ref part stage : Svf {
            doc /* Its kernel's functions, which the designer calls to accept a row. */
        }
        action :>> make {
            in :>> spec : SvfSpec;
            perform stage.svf_half_damping;
        }
        action from_table : SvfFromTable {
            perform stage.svf_derived;
            perform stage.svf_damped;
            perform stage.svf_sum_fits;
            perform stage.svf_word_of;
            perform stage.svf_finite_number;
            perform stage.svf_finite;
        }
        action rows : SvfRowsOf;
        action 'derived' : SvfDerivedOf;
        action numbers : SvfNumbersOf;
        action ramp_frames : RampFrames;
        action latency : LatencyOf {
            @Nothrow;
        }
        action tail_frames : Tail {
            @Nothrow;
        }
        action practical_tail_frames : PracticalTail {
            @Nothrow;
        }
        action flush_residue : Residue {
            @Nothrow;
        }
    }

    part def RecursiveFiltersFamily {
        doc /* The family's components, and the library requirements each satisfies. */
        part biquad : Biquad;
        part biquadDesign : BiquadDesign;
        part biquadKernel : BiquadKernel;
        part iirFixed : IirFixed;
        part rampedBiquad : RampedBiquad;
        part svf : Svf;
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
        satisfy 'CAT-LIB-025' by svf;
        satisfy 'CAT-LIB-013' by svfDesign;
    }
}

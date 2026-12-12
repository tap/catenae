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

    enum def SvfControl {
        doc /* Whether a state-variable filter takes a control, and of what. */
        @Underlying { type = "std::uint8_t"; }
        none;
        frequency;
    }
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
    item def SvfControlRange {
        doc /* The corners a control of the filter's corner is clamped to. */
        @Spelled { cpp = "catenae::svf_control_range<{S}>"; declaration = "template <typename S> struct svf_control_range;"; }
    }
    attribute def SvfControlValue {
        doc /* A control's value, passed by value, in the controlled design's words. */
        @Spelled { cpp = "typename {P}::control_type"; }
    }
    attribute def SvfFactor {
        doc /* A shelf's factor, passed by value, in the controlled design's words. */
        @Spelled { cpp = "typename {P}::factor_type"; }
    }
    item def SvfInner {
        doc /* The design a controlled design rests at. */
        @Spelled { cpp = "typename {P}::inner_type"; }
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
    calc def RampedFromSpec {
        doc /* The ramped biquad of a designer's design and a ramp length. */
        @Static;
        @Nothrow;
        in spec : BiquadSpec;
        in ramp_frames : Word32;
        return made : Made;
    }
    calc def SvfControlledFromSpec {
        doc /* The controlled filter, or its design, of a spec and the range its control reaches. */
        @Static;
        @Nothrow;
        in spec : SvfSpec;
        in range : SvfControlRange;
        return made : Made;
    }
    calc def SvfControlledFromTable {
        doc /* A controlled design from the design it rests at, its range, factor and numbers, checked. */
        @Static;
        @Nothrow;
        in inner : SvfInner;
        in lowest : SvfControlValue;
        in highest : SvfControlValue;
        in rest : SvfControlValue;
        in factor : SvfFactor;
        in numbers : SvfNumbers;
        return design : Itself;
    }
    calc def SvfInnerOf {
        doc /* The design a controlled design rests at. */
        @Nothrow;
        return inner : SvfInner { @ConstReference; }
    }
    calc def SvfCorner {
        doc /* A corner of a controlled design's range, or the one it rests at. */
        @Nothrow;
        return corner : SvfControlValue;
    }
    calc def SvfFactorOf {
        doc /* A controlled design's shelf factor. */
        @Nothrow;
        return factor : SvfFactor;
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
        action :>> from_spec {
            in :>> spec : BiquadSpec;
            perform designer.from_spec;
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
        action :>> from_spec {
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
        doc /* The floating section, transposed direct form II, a frame at a time or over a buffer. */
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
        action from_spec : RampedFromSpec {
            perform designer.from_spec;
        }
        action :>> run {
            doc /* At rest, the biquad's buffer; while a ramp runs, a frame at a time. */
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
    abstract part def Svf :> Stage, Resets, Designed {
        doc /* svf<S, Ch, Sections, Control>: the state-variable filter whose design moves, ramped
             * to, its corner a control's when Control says so. Its kernel's functions are the
             * design notebook's units. */
        @Owns { paths = ("include/catenae/svf.h", "include/catenae/detail/svf_kernel.h"); }
        @Public { header = "include/catenae/svf.h"; }
        @Specified { documents = "requirements/svf.sdoc"; }
        @Detailed { notebook = "design/svf.md"; }
        #TemplateParameter attribute S : Format;
        #TemplateParameter attribute Ch : Size;
        #TemplateParameter attribute Sections : Size;
        #TemplateParameter attribute Control : SvfControl;
        port :>> input {
            attribute :>> format = S;
            attribute :>> channels = Ch;
        }
        port :>> output {
            attribute :>> format = S;
            attribute :>> channels = Ch;
        }

        ref part fixedKernel : IirFixed;
        action svf_frame { @Unchecked { reason = "a function template of its kernel"; } }
        action svf_ramp_row { @Unchecked { reason = "a function template of its kernel"; } }
        action svf_derived { @Unchecked { reason = "a function template of its kernel"; } }
        action svf_damped { @Unchecked { reason = "a function template of its kernel"; } }
        action svf_sum_fits { @Unchecked { reason = "a function template of its kernel"; } }
        action svf_word_of { @Unchecked { reason = "a function template of its kernel"; } }
        action svf_finite_number { @Unchecked { reason = "a function template of its kernel"; } }
        action svf_finite { @Unchecked { reason = "a function template of its kernel"; } }
        action svf_half_damping { @Unchecked { reason = "a function template of its kernel"; } }
        action svf_divisor { @Unchecked { reason = "a function of its kernel"; } }
        action svf_newton { @Unchecked { reason = "a function of its kernel"; } }
        action svf_reciprocal { @Unchecked { reason = "a function of its kernel"; } }
        action svf_ramp_step { @Unchecked { reason = "a function of its kernel"; } }
        action svf_a2 { @Unchecked { reason = "a function of its kernel"; } }
    }
    part def SvfPlain :> Svf, Plain, MadeByDesigner {
        doc /* svf<S, Ch, Sections, svf_control::none>: the designed filter, its corner its design's. */
        attribute :>> Control = SvfControl::none;
        ref part designer : SvfDesign;
        action :>> run {
            perform designer.rows;
            perform designer.'derived';
            perform fixedKernel.twos_complement;
            perform fixedKernel.low_word;
            perform svf_frame;
            perform svf_ramp_row;
            perform svf_derived;
            perform svf_divisor;
            perform svf_newton;
            perform svf_reciprocal;
            perform svf_ramp_step;
        }
        action :>> from_spec {
            in :>> spec : SvfSpec;
            perform designer.from_spec;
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
    part def SvfFrequency :> Svf, Controlled {
        doc /* svf<S, Ch, Sections, svf_control::frequency>: its corner a control's every frame,
             * clamped to its design's range. */
        attribute :>> Control = SvfControl::frequency;
        ref part designer : SvfControlledDesign;
        action :>> run {
            perform designer.design;
            perform designer.lowest;
            perform designer.highest;
            perform designer.factor;
            perform designer.ramp_frames;
            perform designer.svf_fit_g;
            perform designer.svf_fit_g_q26;
            perform designer.svf_times_factor;
            perform fixedKernel.twos_complement;
            perform fixedKernel.low_word;
            perform svf_frame;
            perform svf_ramp_row;
            perform svf_derived;
            perform svf_divisor;
            perform svf_newton;
            perform svf_reciprocal;
            perform svf_ramp_step;
        }
        action :>> run_held {
            perform designer.rest;
        }
        action from_spec : SvfControlledFromSpec {
            perform designer.from_spec;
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
        action :>> from_spec {
            in :>> spec : SvfSpec;
            perform stage.svf_half_damping;
        }
        action from_table : SvfFromTable {
            perform stage.svf_derived;
            perform stage.svf_damped;
            perform stage.svf_sum_fits;
            perform stage.svf_word_of;
            perform svf_finite_number;
            perform stage.svf_finite;
        }
        ref part controlled : SvfControlledDesign {
            doc /* The controlled design, whose functions this designer's source defines. */
        }
        action svf_finite_number { @Unchecked { reason = "a function of its detail namespace"; } }
        action svf_shelf_factor { @Unchecked { reason = "overloaded, declared in the controlled design's header"; } }
        action svf_control_words_of { @Unchecked { reason = "declared in the controlled design's header"; } }
        action svf_controlled_fixed {
            @Unchecked { reason = "declared in the controlled design's header"; }
            perform controlled.svf_fit_g_q26;
            perform controlled.svf_times_factor;
        }
        action svf_controlled_numbers {
            @Unchecked { reason = "overloaded, declared in the controlled design's header"; }
            perform controlled.svf_fit_g;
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


    part def SvfControlledDesign :> Component {
        doc /* svf_controlled_design<S, Sections>: a design at rest and the range a control of its
             * corner reaches, its fit's words checked over that range when it is made. */
        @Owns { paths = "include/catenae/svf_controlled_design.h"; }
        @Public { header = "include/catenae/svf_controlled_design.h"; }
        @Specified { documents = "requirements/svf_controlled_design.sdoc"; }
        #TemplateParameter attribute S : Format;
        #TemplateParameter attribute Sections : Size;

        ref part atRest : SvfDesign {
            doc /* The design it rests at, held by value, and the designer whose source defines the
                 * functions it makes its range's words with. */
        }
        ref part stage : Svf {
            doc /* The kernel's test of a finite word. */
        }
        action from_spec : SvfControlledFromSpec {
            perform atRest.from_spec;
            perform atRest.svf_shelf_factor;
            perform atRest.svf_control_words_of;
            perform atRest.svf_controlled_fixed;
            perform atRest.svf_controlled_numbers;
            perform stage.svf_finite;
        }
        action from_table : SvfControlledFromTable {
            perform atRest.svf_finite_number;
            perform stage.svf_finite;
        }
        action design : SvfInnerOf;
        action lowest : SvfCorner;
        action highest : SvfCorner;
        action rest : SvfCorner;
        action factor : SvfFactorOf;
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
        action svf_fit_g { @Unchecked { reason = "a function template of its detail namespace"; } }
        action svf_fit_g_q26 { @Unchecked { reason = "a function of its detail namespace"; } }
        action svf_times_factor { @Unchecked { reason = "a function of its detail namespace"; } }
    }
    part def RecursiveFiltersFamily {
        doc /* The family's components, and the library requirements each satisfies. */
        part biquad : Biquad;
        part biquadDesign : BiquadDesign;
        part biquadKernel : BiquadKernel;
        part iirFixed : IirFixed;
        part rampedBiquad : RampedBiquad;
        part svf : SvfPlain;
        part svfFrequency : SvfFrequency;
        part svfDesign : SvfDesign;
        part svfControlledDesign : SvfControlledDesign;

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
        satisfy 'CAT-LIB-013' by svfControlledDesign;
    }
}

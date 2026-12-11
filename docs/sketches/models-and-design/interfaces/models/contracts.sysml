// Copyright 2026 Timothy Place

package CatenaeMetadata {
    doc /*
     * The metadata the model's parts, transitions and messages carry, which scripts/check_model.py
     * reads. A path is relative to the repository's root; a requirement is named by its UID.
     */
    private import ScalarValues::*;

    metadata def Owns {
        doc /* The files a component owns: each file under include/catenae/, src/, tools/config/
             * and capi/ is owned by one part. */
        attribute paths : String[1..*];
    }
    metadata def Public {
        doc /* A component whose header is public: one of those catenae/catenae.h includes. */
        attribute header : String;
    }
    metadata def Specified {
        doc /* The requirement documents a component's requirements are in, its own or one it
             * shares with another component. */
        attribute documents : String[1..*];
    }
    metadata def Detailed {
        doc /* A component whose detailed design is a design notebook: its Markdown,
             * design/<name>.md, which a component that shares it names too. */
        attribute notebook : String;
    }
    metadata def Unspecified {
        doc /* A component with no requirement document, and why. */
        attribute reason : String;
    }
    metadata def SatisfiesNone {
        doc /* A component that satisfies no library requirement, and why. */
        attribute reason : String;
    }
    metadata def DefaultParents {
        doc /* The library requirements a Promise, a Limit and a Constraint of the component's
             * documents descend from, by kind. */
        attribute promises : String[0..*];
        attribute limits : String[0..*];
        attribute constraints : String[0..*];
    }
    metadata def Operation {
        doc /* The member function an accepted item is: its name and the header the contract it
             * models calls or declares it in. */
        attribute member : String;
        attribute header : String;
    }
    metadata def Pinned {
        doc /* The requirements whose tests pin a transition or a message. */
        attribute requirements : String[1..*];
    }
    metadata def BuildOption {
        doc /* A variation point's option in each of the three builds that define it; a build that
             * does not define it is left out. */
        attribute cmake : String;
        attribute waf : String;
        attribute amalgamate : String[0..1];
    }

    // What the interfaces are, read by the compile check (section 5.7 of the plan).
    metadata def Row {
        doc /* The row of a contract page that documents a member: the page, and the name its
             * first column gives. The page is the member's home; the model names it. */
        attribute page : String;
        attribute member : String;
    }
    metadata def Traits {
        doc /* The trait that holds a contract's members in C++: the compile check instantiates it
             * and states none of the members it requires again. */
        attribute cpp : String;
    }
    metadata def TemplateParameter {
        doc /* An attribute that is one of the class template's parameters, in the order of the
             * part's attributes so marked. */
    }
    metadata def Static {
        doc /* An operation that is a static member function: called on the type, not on an
             * instance. */
    }
    metadata def Nothrow {
        doc /* An operation that is noexcept. On a contract's operation it says what the page says;
             * an operation without it is not required to be noexcept, and may be. */
    }
    metadata def Mutating {
        doc /* An operation called on the part itself and not on a constant: it changes what it
             * is called on (a stage's set_design, each of a mailbox's). The others are const. */
    }
    metadata def ConstReference {
        doc /* A result returned by const reference; any other result is returned by value. */
    }
    metadata def CallForm {
        doc /* An operation whose member is overloaded or a template, so that no one pointer
             * names it: it is checked by the call its parameters spell, and why is given. */
        attribute reason : String;
    }
    metadata def Spelled {
        doc /* How a part, an enumeration, a literal or an item that crosses an interface is
             * spelled in C++, where it is not catenae:: and its name in snake case. {P} is the part
             * checked and {Name} its template parameter of that name. An item the check must
             * declare gives its declaration. */
        attribute cpp : String;
        attribute declaration : String[0..1];
    }
    metadata def Struct {
        doc /* A part whose class is declared with the key struct, as its forward declaration must
             * be. */
    }
    metadata def Underlying {
        doc /* An enumeration's underlying type, as its forward declaration must state it. */
        attribute type : String;
    }
    metadata def Unchecked {
        doc /* A public part the compile check cannot state, and why: a function template or an
             * alias template has no class to specialize over. */
        attribute reason : String;
    }
    metadata def Holds {
        doc /* A part that holds the stages its template parameter of this name gives, a pack or
             * one: the check holds each of them too, and the part takes controls as they do. */
        attribute parameter : String;
    }
    metadata def Side {
        doc /* Which of a junction's or a mailbox's two sides calls an operation: each is called
             * from one thread, the two sides' from two. */
        attribute side : String;
    }
    metadata def TypeLevel {
        doc /* A lifeline that is a part's type and not an instance: what receives a static
             * call, owned by no thread. */
    }
}
package CatenaeContracts {
    doc /*
     * The contract layer: the ports, the sample formats, what crosses an interface, and what a
     * stage, a chain, a junction, an analyzer, a generator and a mailbox provide. Each member is
     * named and points at the row of its contract page that documents it; what it means is the
     * page's. A component specializes one contract, and one facet for each optional part of its
     * contract it has. An operation is an action whose name is the C++ member's: an in parameter
     * is a scalar by value or an item by const reference, an inout one a reference the call
     * writes, a result is the one return parameter, and frames are the view of the port of the
     * parameter's name.
     */
    private import ScalarValues::*;
    private import CatenaeMetadata::*;

    enum def Format {
        doc /* A port's sample format: the floating types and the fixed-point tags. */
        float32 { @Spelled { cpp = "float"; } }
        float64 { @Spelled { cpp = "double"; } }
        q15 { @Spelled { cpp = "catenae::q15"; } }
        q31 { @Spelled { cpp = "catenae::q31"; } }
        q4_27 { @Spelled { cpp = "catenae::q4_27"; } }
    }
    enum def Layout {
        doc /* Whether a port's channels are interleaved or each a span of its own. */
        @Underlying { type = "std::uint8_t"; }
        interleaved;
        planar;
    }

    // The kinds of a template parameter and of a scalar, each one C++ type.
    attribute def Size :> Natural {
        doc /* std::size_t. */
        @Spelled { cpp = "std::size_t"; }
    }
    attribute def Word32 :> Natural {
        doc /* std::uint32_t. */
        @Spelled { cpp = "std::uint32_t"; }
    }
    attribute def Int :> Integer {
        doc /* int. */
        @Spelled { cpp = "int"; }
    }
    attribute def Flag :> Boolean {
        doc /* bool. */
        @Spelled { cpp = "bool"; }
    }
    attribute def Real32 :> Real {
        doc /* float. */
        @Spelled { cpp = "float"; }
    }
    attribute def Type {
        doc /* Any type: a typename parameter that is not a sample format. */
    }

    item def Frames {
        doc /* Audio frames: one sample of each channel. */
    }
    item def Bins {
        doc /* A spectrum's frame: complex values of each channel. */
    }
    item def Bytes {
        doc /* A wire format's frames as bytes. */
    }
    item def State {
        doc /* What one instance remembers. */
        @Spelled { cpp = "typename {P}::state"; }
    }
    item def Workspace {
        doc /* What one call needs. */
        @Spelled { cpp = "typename {P}::workspace"; }
    }
    item def Design {
        doc /* What a stage is configured by. */
        @Spelled { cpp = "typename {P}::design_type"; }
    }
    item def Itself {
        doc /* The part itself, by value: what a designer's from_table returns. */
        @Spelled { cpp = "{P}"; }
    }
    item def Spec {
        doc /* What a designer is asked for: each designer spells its own. */
    }
    item def Made {
        doc /* A designer's result: what it made, or why it could not. */
        @Spelled { cpp = "catenae::expected<{P}, catenae::status>"; }
    }
    item def StageLatency {
        doc /* A stage's latency. */
        @Spelled { cpp = "catenae::stage_latency"; }
    }
    item def JunctionLatency {
        doc /* A junction's latency. */
        @Spelled { cpp = "catenae::junction_latency"; }
    }
    item def Report {
        doc /* A junction's report. */
        @Spelled { cpp = "typename {P}::report_type"; }
    }
    item def Value {
        doc /* What a mailbox carries: its template parameter. */
        @Spelled { cpp = "{T}"; }
    }
    item def Apply {
        doc /* What a taken value is applied to: any callable that takes it. */
        @Spelled { cpp = "catenae_model::apply_value<const {T}&>"; }
    }
    item def Result {
        doc /* An analyzer's result. */
        @Spelled { cpp = "typename {P}::result_type"; }
    }
    attribute def Ratio {
        doc /* A reduced ratio of two counts. */
        @Spelled { cpp = "catenae::ratio"; }
    }
    attribute def Clocks {
        doc /* Whether a junction's two threads share a clock. */
        @Spelled { cpp = "catenae::clocks"; }
    }
    item def ControlList {
        doc /* The control ports a stage takes. */
    }

    port def AudioPort {
        doc /* port<S, Ch, L>: frames of channels of a format, interleaved or planar. */
        out item frames : Frames;
        attribute format : Format;
        attribute channels : Size;
        attribute arrangement : Layout;
    }
    port def SpectrumPort {
        doc /* spectrum<S, Ch, Bins>: a kind of port no time-domain stage accepts. */
        out item bins : Bins;
        attribute format : Format;
        attribute channels : Size;
        attribute binCount : Size;
    }
    port def WirePort {
        doc /* wire_port<Format, Ch>: bytes, read by unpack and written by pack alone. */
        out item bytes : Bytes;
        attribute channels : Size;
    }
    port def ControlPort {
        doc /* control_port<Format, Unit>: one value a frame, in a unit. */
        out item frames : Frames;
        attribute format : Format;
    }

    // The stage contract's operations (docs/contracts/stage.md).
    calc def Run {
        doc /* The work. */
        @Row { page = "docs/contracts/stage.md"; member = "run"; }
        @Nothrow;
        inout st : State;
        inout ws : Workspace;
        in input : Frames;
        out output : Frames;
        return written : Size;
    }
    calc def RunControlled {
        doc /* The work, each control's frames after the output. */
        @Row { page = "docs/contracts/control.md"; member = "run"; }
        @Nothrow;
        inout st : State;
        inout ws : Workspace;
        in input : Frames;
        out output : Frames;
        in control : Frames[1..*] ordered;
        return written : Size;
    }
    calc def RunHeld {
        doc /* The work, every control held. */
        @Row { page = "docs/contracts/control.md"; member = "run_held"; }
        @Nothrow;
        inout st : State;
        inout ws : Workspace;
        in input : Frames;
        out output : Frames;
        return written : Size;
    }
    calc def Process {
        doc /* A chain's entry. */
        @Row { page = "docs/contracts/chain.md"; member = "process"; }
        inout st : State;
        inout ws : Workspace;
        in input : Frames;
        out output : Frames;
        return written : Size;
    }
    calc def OutputsFor {
        doc /* What the next call writes. */
        @Row { page = "docs/contracts/stage.md"; member = "outputs_for"; }
        in st : State;
        in n : Size;
        return frames : Size;
    }
    calc def FramesNeeded {
        doc /* The input a count of output needs. */
        @Row { page = "docs/contracts/stage.md"; member = "frames_needed"; }
        in st : State;
        in k : Size;
        return n : Size;
    }
    calc def MaxOutputsFor {
        doc /* A bound on any call's output. */
        @Row { page = "docs/contracts/stage.md"; member = "max_outputs_for"; }
        @Static;
        in n : Size;
        return frames : Size;
    }
    calc def OutputsFromRest {
        doc /* The output after reset. */
        @Row { page = "docs/contracts/stage.md"; member = "outputs_from_rest"; }
        @Static;
        in n : Size;
        return frames : Size;
    }
    action def Reset {
        doc /* Brings a state to rest. */
        @Row { page = "docs/contracts/stage.md"; member = "reset"; }
        @Nothrow;
        inout st : State;
    }
    calc def DesignOf {
        doc /* The design it runs. */
        @Row { page = "docs/contracts/stage.md"; member = "design"; }
        return design : Design { @ConstReference; }
    }
    action def SetDesign {
        doc /* A new design. */
        @Row { page = "docs/contracts/stage.md"; member = "set_design"; }
        @Mutating;
        in design : Design;
    }
    calc def FromSpec {
        doc /* The stage of a designer's design. */
        @Row { page = "docs/contracts/stage.md"; member = "from_spec"; }
        @Static;
        in spec : Spec;
        return made : Made;
    }
    calc def LatencyOf {
        doc /* A stage's latency. */
        @Row { page = "docs/contracts/stage.md"; member = "latency"; }
        return frames : StageLatency;
    }
    calc def Tail {
        doc /* A tail. */
        @Row { page = "docs/contracts/stage.md"; member = "tail_frames"; }
        return frames : Size;
    }
    calc def PracticalTail {
        doc /* The practical tail. */
        @Row { page = "docs/contracts/stage.md"; member = "practical_tail_frames"; }
        return frames : Size;
    }
    calc def Residue {
        doc /* The residue a tail ends within. */
        @Row { page = "docs/contracts/stage.md"; member = "flush_residue"; }
        return bound : Real32;
    }

    // The junction contract's operations (docs/contracts/junction.md).
    calc def Push {
        doc /* The producer's side. */
        @Row { page = "docs/contracts/junction.md"; member = "push"; }
        @Nothrow;
        inout st : State;
        in sink : Frames;
        return kept : Size;
    }
    calc def Pull {
        doc /* The consumer's side. */
        @Row { page = "docs/contracts/junction.md"; member = "pull"; }
        @Nothrow;
        inout st : State;
        out source : Frames;
        return real : Size;
    }
    calc def Serves {
        doc /* Whether pulls are served. */
        @Row { page = "docs/contracts/junction.md"; member = "serves"; }
        @Static;
        in largest_pull : Size;
        in quantum : Size;
        return serves : Flag;
    }
    calc def JunctionLatencyOf {
        doc /* A junction's latency. */
        @Row { page = "docs/contracts/junction.md"; member = "latency"; }
        in st : State;
        return frames : JunctionLatency;
    }
    calc def ReportOf {
        doc /* A junction's report. */
        @Row { page = "docs/contracts/junction.md"; member = "report"; }
        in st : State;
        return report : Report;
    }
    action def Restart {
        doc /* The consumer's restart. */
        @Row { page = "docs/contracts/junction.md"; member = "restart"; }
        @Nothrow;
        inout st : State;
    }
    action def Empty {
        doc /* Empties a junction. */
        @Row { page = "docs/contracts/junction.md"; member = "reset"; }
        @Nothrow;
        inout st : State;
    }
    calc def Tolerance {
        doc /* What an independent clock's junction absorbs. */
        @Row { page = "docs/contracts/junction.md"; member = "tolerance_ppm"; }
        return ppm : Real32;
    }

    // The mailbox contract's operations (docs/contracts/mailbox.md).
    action def Post {
        doc /* The poster's side. */
        @Row { page = "docs/contracts/mailbox.md"; member = "post"; }
        @Nothrow;
        @Mutating;
        in value : Value;
    }
    calc def Take {
        doc /* The taker's side. */
        @Row { page = "docs/contracts/mailbox.md"; member = "take"; }
        @Nothrow;
        @Mutating;
        @CallForm { reason = "a member template over the callable"; }
        in apply : Apply;
        return taken : Flag;
    }
    action def Clear {
        doc /* Empty again. */
        @Row { page = "docs/contracts/mailbox.md"; member = "reset"; }
        @Nothrow;
        @Mutating;
    }

    // The analyzer's and the generator's (docs/contracts/analyzer.md, generator.md).
    action def Analyze {
        doc /* Reads frames. */
        @Row { page = "docs/contracts/analyzer.md"; member = "analyze"; }
        @Nothrow;
        inout st : State;
        in input : Frames;
    }
    calc def ResultOf {
        doc /* The latest result. */
        @Row { page = "docs/contracts/analyzer.md"; member = "result"; }
        in st : State;
        return result : Result;
    }
    calc def ResultsReady {
        doc /* The running count of results. */
        @Row { page = "docs/contracts/analyzer.md"; member = "results_ready"; }
        in st : State;
        return count : Word32;
    }
    action def Generate {
        doc /* Writes frames. */
        @Row { page = "docs/contracts/generator.md"; member = "generate"; }
        @Nothrow;
        inout st : State;
        out output : Frames;
    }
    action def GenerateControlled {
        doc /* Writes frames, each control's view after the output. */
        @Row { page = "docs/contracts/generator.md"; member = "generate"; }
        @Nothrow;
        inout st : State;
        out output : Frames;
        in control : Frames[1..*] ordered;
    }
    action def GenerateHeld {
        doc /* Writes frames, every control held. */
        @Row { page = "docs/contracts/generator.md"; member = "generate_held"; }
        @Nothrow;
        inout st : State;
        out output : Frames;
    }

    abstract part def Stage {
        doc /* A stage: it specializes Plain or Controlled, unless it forwards the one it holds. */
        @Traits { cpp = "catenae::stage_traits"; }
        port input : ~AudioPort { @Row { page = "docs/contracts/stage.md"; member = "input_port"; } }
        port output : AudioPort { @Row { page = "docs/contracts/stage.md"; member = "output_port"; } }
        attribute rate_ratio : Ratio { @Row { page = "docs/contracts/stage.md"; member = "rate_ratio"; } }
        item 'state' : State { @Row { page = "docs/contracts/stage.md"; member = "state"; } }
        item workspace : Workspace { @Row { page = "docs/contracts/stage.md"; member = "workspace"; } }
        attribute input_group : Size { @Row { page = "docs/contracts/stage.md"; member = "input_group"; } }
        attribute max_shortfall : Ratio { @Row { page = "docs/contracts/stage.md"; member = "max_shortfall"; } }
        attribute max_lead : Ratio { @Row { page = "docs/contracts/stage.md"; member = "max_lead"; } }
        attribute output_quantum : Size { @Row { page = "docs/contracts/stage.md"; member = "output_quantum"; } }
        attribute is_in_place : Flag { @Row { page = "docs/contracts/stage.md"; member = "is_in_place"; } }
        attribute has_exact_latency : Flag { @Row { page = "docs/contracts/stage.md"; member = "has_exact_latency"; } }
        action outputs_for : OutputsFor;
        action frames_needed : FramesNeeded;
        action max_outputs_for : MaxOutputsFor;
        action latency : LatencyOf;
        action tail_frames : Tail;
        action practical_tail_frames : PracticalTail;
        action flush_residue : Residue;
        exhibit state lifecycle : CatenaeLifecycle::StageLifecycle;
    }
    abstract part def Resets {
        doc /* A stage, an analyzer or a generator whose rest depends on its configuration. */
        action reset : Reset;
    }
    abstract part def RestsAtZero {
        doc /* One whose rest is all zero. */
        attribute rests_at_zero : Flag { @Row { page = "docs/contracts/stage.md"; member = "rests_at_zero"; } }
    }
    abstract part def ExactLatency {
        doc /* A stage that delays every frequency alike. */
        attribute exact_latency : Ratio { @Row { page = "docs/contracts/stage.md"; member = "exact_latency"; } }
    }
    abstract part def Grouped {
        doc /* A stage whose input group is above one. */
        action outputs_from_rest : OutputsFromRest;
    }
    abstract part def Controlled {
        doc /* A stage that takes controls. */
        item controls : ControlList { @Row { page = "docs/contracts/control.md"; member = "controls"; } }
        action run : RunControlled;
        action run_held : RunHeld;
    }
    abstract part def Plain {
        doc /* A stage that takes no control. */
        action run : Run;
    }
    abstract part def Designed {
        doc /* A stage or a generator whose parameters can change. */
        item design_type : Design { @Row { page = "docs/contracts/stage.md"; member = "design_type"; } }
        action design : DesignOf;
        action set_design : SetDesign;
    }
    abstract part def MadeByDesigner {
        doc /* A stage whose design a designer makes from a spec. */
        action from_spec : FromSpec;
    }
    abstract part def Junction {
        doc /* A junction. */
        @Traits { cpp = "catenae::junction_traits"; }
        port sink : ~AudioPort { @Row { page = "docs/contracts/junction.md"; member = "sink_port"; } }
        port source : AudioPort { @Row { page = "docs/contracts/junction.md"; member = "source_port"; } }
        attribute clocking : Clocks { @Row { page = "docs/contracts/junction.md"; member = "clocking"; } }
        attribute rate_ratio : Ratio { @Row { page = "docs/contracts/junction.md"; member = "rate_ratio"; } }
        item 'state' : State { @Row { page = "docs/contracts/junction.md"; member = "state"; } }
        attribute capacity_frames : Size { @Row { page = "docs/contracts/junction.md"; member = "capacity_frames"; } }
        attribute largest_push : Size { @Row { page = "docs/contracts/junction.md"; member = "largest_push"; } }
        action push : Push { @Side { side = "producer"; } }
        action pull : Pull { @Side { side = "consumer"; } }
        action serves : Serves;
        action report : ReportOf;
        action latency : JunctionLatencyOf;
        action reset : Empty;
        action restart : Restart { @Side { side = "consumer"; } }
    }
    abstract part def Independent {
        doc /* A junction between two clocks. */
        action tolerance_ppm : Tolerance;
    }
    abstract part def Analyzer {
        doc /* An analyzer. */
        @Traits { cpp = "catenae::analyzer_traits"; }
        port input : ~AudioPort { @Row { page = "docs/contracts/analyzer.md"; member = "input_port"; } }
        attribute hop_frames : Size { @Row { page = "docs/contracts/analyzer.md"; member = "hop_frames"; } }
        attribute window_frames : Size { @Row { page = "docs/contracts/analyzer.md"; member = "window_frames"; } }
        item 'state' : State { @Row { page = "docs/contracts/analyzer.md"; member = "state"; } }
        item result_type : Result { @Row { page = "docs/contracts/analyzer.md"; member = "result_type"; } }
        action analyze : Analyze;
        action result : ResultOf;
        action results_ready : ResultsReady;
    }
    abstract part def Generator {
        doc /* A generator: it specializes PlainGenerator or ControlledGenerator. */
        @Traits { cpp = "catenae::generator_traits"; }
        port output : AudioPort { @Row { page = "docs/contracts/generator.md"; member = "output_port"; } }
        item 'state' : State { @Row { page = "docs/contracts/generator.md"; member = "state"; } }
    }
    abstract part def PlainGenerator {
        doc /* A generator that takes no control. */
        action generate : Generate;
    }
    abstract part def ControlledGenerator {
        doc /* A generator that takes controls. */
        item controls : ControlList { @Row { page = "docs/contracts/generator.md"; member = "controls"; } }
        action generate : GenerateControlled;
        action generate_held : GenerateHeld;
    }
    abstract part def Mailbox {
        doc /* A mailbox. */
        item value : Value { @Row { page = "docs/contracts/mailbox.md"; member = "T"; } }
        action post : Post { @Side { side = "poster"; } }
        action take : Take { @Side { side = "taker"; } }
        action reset : Clear;
    }
    abstract part def Designer {
        doc /* A designer: makes a design outside the audio path. */
        action from_spec : FromSpec;
    }
    abstract part def Component {
        doc /* A component of the library that is none of the above: a header of the contract
             * layer, a kernel. */
    }
}

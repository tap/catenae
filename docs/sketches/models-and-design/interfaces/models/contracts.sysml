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
        doc /* The member function an accepted item or a message is: its name and the header the
             * contract it models calls or declares it in. */
        attribute member : String;
        attribute header : String;
    }
    metadata def Pinned {
        doc /* The requirements whose tests pin a transition or a message. */
        attribute requirements : String[1..*];
    }
    metadata def Mutating {
        doc /* An operation called on the part itself and not on a constant: it changes what it
             * is called on (a stage's set_design, each of a mailbox's). The others are const. */
    }
    metadata def BuildOption {
        doc /* A variation point's option in each of the three builds that define it; a build that
             * does not define it is left out. */
        attribute cmake : String;
        attribute waf : String;
        attribute amalgamate : String[0..1];
    }
}
package CatenaeContracts {
    doc /*
     * The contract layer: the ports, the sample formats, what crosses an interface, and what a
     * stage, a chain, a junction, an analyzer, a generator and a mailbox provide. A component of
     * a family specializes one of these, and one facet for each optional part of its contract it
     * has; the files that state each contract are the contracts family's
     * (families/contracts.sysml), whose chain is a stage. Each operation is an action whose name
     * is the C++ member's; an in parameter is a value or a const reference, inout a reference the
     * call writes, and the one out parameter that is not frames is what the member returns.
     * Frames are read from or written to the port of the parameter's name.
     */
    private import ScalarValues::*;

    enum def Format {
        doc /* A port's sample format: the floating types and the fixed-point tags. */
        float32;
        float64;
        q15;
        q31;
        q4_27;
    }
    enum def Layout {
        interleaved;
        planar;
    }

    item def Frames {
        doc /* Audio frames: one sample of each channel. */
    }
    item def Bins {
        doc /* A spectrum's frame: Bins complex values of each channel. */
    }
    item def Bytes {
        doc /* A wire format's frames as bytes. */
    }
    item def State {
        doc /* What one instance remembers: plain storage, all zero until it is reset. */
    }
    item def Workspace {
        doc /* What one call needs and nothing keeps: plain storage, never reset. */
    }
    item def Design {
        doc /* What a stage is configured by, its design_type: made outside the audio path. */
    }
    item def Spec {
        doc /* What a designer is asked for: a spec, or the designer's own arguments. */
    }
    item def Made {
        doc /* A designer's result, expected<T, status>: what it made, or why it could not. */
    }
    item def StageLatency {
        doc /* stage_latency{nominal, deviation}: in output frames. */
    }
    item def JunctionLatency {
        doc /* junction_latency{nominal, range}: in source frames, breathing with the fill. */
    }
    item def Report {
        doc /* A junction's report type: each field one atomic 32-bit word. */
    }
    item def Value {
        doc /* What a mailbox carries: trivially copyable, owning all it refers to. */
    }

    port def AudioPort {
        doc /* port<S, Ch, L>: frames of Ch channels of the format S, interleaved or planar. */
        out item frames : Frames;
        attribute format : Format;
        attribute channels : Natural;
        attribute layout : Layout;
    }
    port def SpectrumPort {
        doc /* spectrum<S, Ch, Bins>: a kind of port no time-domain stage accepts. */
        out item bins : Bins;
        attribute format : Format;
        attribute channels : Natural;
        attribute binCount : Natural;
    }
    port def WirePort {
        doc /* wire_port<Format, Ch>: bytes, read by unpack and written by pack alone. */
        out item bytes : Bytes;
        attribute channels : Natural;
    }

    // The stage contract's operations (docs/contracts/stage.md).
    action def Run {
        doc /* The work, trusted: consumes all of input, returns the frames written to output. No
             * allocation, no failure, no boundary check. */
        inout st : State;
        inout ws : Workspace;
        in input : Frames;
        out output : Frames;
        out written : Natural;
    }
    action def Process {
        doc /* A chain's entry, checked at the boundary: the caller's buffers enter here, and run
             * is reached through it. */
        inout st : State;
        inout ws : Workspace;
        in input : Frames;
        out output : Frames;
        out written : Natural;
    }
    action def OutputsFor {
        doc /* Exactly what the next call of n frames writes. */
        in st : State;
        in n : Natural;
        out frames : Natural;
    }
    action def FramesNeeded {
        doc /* The smallest n whose call writes at least k frames. */
        in st : State;
        in k : Natural;
        out n : Natural;
    }
    action def Reset {
        doc /* Brings a state to rest, before its first use and whenever the caller asks. */
        inout st : State;
    }
    action def DesignOf {
        doc /* The design it runs. */
        out design : Design;
    }
    action def SetDesign {
        doc /* A new design, between calls and never during one; it cannot fail. */
        @CatenaeMetadata::Mutating;
        in design : Design;
    }
    action def Make {
        doc /* Static, outside the audio path: the designer's arguments in, the stage or the
             * designer's status out. */
        in spec : Spec;
        out made : Made;
    }
    action def LatencyOf {
        doc /* A stage's latency in output frames. */
        out latency : StageLatency;
    }
    action def Tail {
        doc /* Zero input frames after which the output is silence within the residue. */
        out frames : Natural;
    }

    // The junction contract's operations (docs/contracts/junction.md).
    action def Push {
        doc /* Exactly one thread, the producer: the frames accepted. */
        inout st : State;
        in sink : Frames;
        out kept : Natural;
    }
    action def Pull {
        doc /* Exactly one other thread, the consumer: always fills its output, silence where it
             * could not supply; returns the real frames. */
        inout st : State;
        out source : Frames;
        out real : Natural;
    }
    action def JunctionLatencyOf {
        doc /* A junction's latency in source frames, which breathes with its fill. */
        in st : State;
        out latency : JunctionLatency;
    }
    action def Restart {
        doc /* The consumer's thread, while the producer runs: discards what is buffered. */
        inout st : State;
    }
    action def ReportOf {
        doc /* Any thread: the junction's report, with no snapshot across its fields. */
        in st : State;
        out report : Report;
    }

    // The mailbox contract's operations (docs/contracts/mailbox.md).
    action def Post {
        doc /* Exactly one thread, the poster: never waits; a value not yet taken is replaced. */
        @CatenaeMetadata::Mutating;
        in value : Value;
    }
    action def Take {
        doc /* Exactly one other thread, the taker: applies the newest value if one arrived since
             * the last take, and says whether one did. */
        @CatenaeMetadata::Mutating;
        out value : Value;
        out taken : Boolean;
    }
    action def Empty {
        doc /* Empty again, while neither side runs. */
        @CatenaeMetadata::Mutating;
    }

    part def Stage {
        doc /*
         * A configuration, a small trivially copyable constant; what an instance remembers is a
         * state and what a call needs a workspace, both plain aggregates. Its output arrives as
         * it publishes (input group, largest shortfall and lead, output quantum).
         */
        port input : ~AudioPort;
        port output : AudioPort;
        attribute input_group : Natural;
        attribute output_quantum : Natural;
        attribute is_in_place : Boolean;
        attribute has_exact_latency : Boolean;
        action run : Run;
        action outputs_for : OutputsFor;
        action frames_needed : FramesNeeded;
        action latency : LatencyOf;
        action tail_frames : Tail;
        action practical_tail_frames : Tail;
        exhibit state lifecycle : CatenaeLifecycle::StageLifecycle;
    }
    part def Resets {
        doc /* A stage whose rest depends on its configuration: it writes reset. The other kind
             * rests at zero and is zeroed in place. */
        action reset : Reset;
    }
    part def RestsAtZero {
        doc /* A stage whose rest is all zero: it declares rests_at_zero and writes no reset. */
        attribute rests_at_zero : Boolean;
    }
    part def Designed {
        doc /* A stage whose parameters can change: made from a design, which it returns and
             * takes a new one of. */
        action design : DesignOf;
        action set_design : SetDesign;
    }
    part def MadeByDesigner {
        doc /* A stage whose design a designer makes: make() returns the stage or the
             * designer's status. */
        action make : Make;
    }
    part def Junction {
        doc /* Joins two chains across threads or clocks: one thread on each side. */
        port sink : ~AudioPort;
        port source : AudioPort;
        attribute capacity_frames : Natural;
        attribute largest_push : Natural;
        action push : Push;
        action pull : Pull;
        action restart : Restart;
        action report : ReportOf;
        action latency : JunctionLatencyOf;
        action reset : Reset;
    }
    part def Analyzer {
        doc /* Reads a signal and writes none. */
        port input : ~AudioPort;
    }
    part def Generator {
        doc /* Writes a signal and reads none. */
        port output : AudioPort;
    }
    part def Mailbox {
        doc /* Carries one value between two threads, the newest replacing the last. */
        action post : Post;
        action take : Take;
        action reset : Empty;
    }
    part def Designer {
        doc /* Makes a design outside the audio path: from a spec, or from a table that it
             * checks; never on the audio path. */
        action make : Make;
    }
    part def Component {
        doc /* A component of the library that is none of the above: a header of the contract
             * layer, a kernel. */
    }
}

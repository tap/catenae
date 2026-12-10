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
     * The contract layer: the ports, the sample formats, and what a stage, a chain, a junction, an
     * analyzer, a generator and a mailbox are. A component of a family specializes one of these;
     * the files that state each contract are the contracts family's (families/contracts.sysml),
     * whose chain is a stage.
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

    part def Stage {
        doc /*
         * A configuration, a small trivially copyable constant; what an instance remembers is a
         * state and what a call needs a workspace, both plain aggregates. Its output arrives as
         * it publishes (input group, largest shortfall and lead, output quantum).
         */
        port input : ~AudioPort;
        port output : AudioPort;
        exhibit state lifecycle : CatenaeLifecycle::StageLifecycle;
    }
    part def Junction {
        doc /* Joins two chains across threads or clocks: one thread on each side. */
        port input : ~AudioPort;
        port output : AudioPort;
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
    }
    part def Component {
        doc /* A component of the library that is none of the above: a header of the contract
             * layer, a kernel, a designer. */
    }
}

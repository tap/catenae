// Copyright 2026 Timothy Place

package Contracts {
    doc /*
     * The contracts family: the headers that state what a stage, a junction, an analyzer and a
     * generator are, the chain, the ports, the formats and their arithmetic, the checks and the
     * namespace. The lowest layer: it depends on no other family.
     */
    private import ScalarValues::*;
    private import CatenaeMetadata::*;
    private import CatenaeContracts::Format;
    private import CatenaeContracts::Layout;
    private import CatenaeLibraryRequirements::*;

    part def Namespace :> CatenaeContracts::Component {
        doc /* The namespace macros, and the inline namespaces that spell the check level and each FFT
             * back end into every name. */
        @Owns { paths = "include/catenae/namespace.h"; }
        @Public { header = "include/catenae/namespace.h"; }
        @Specified { documents = "requirements/namespace.sdoc"; }
    }
    part def Compiler :> CatenaeContracts::Component {
        doc /* The compiler's macros, the atomic operations on a word, and the build's configuration
             * header, written from tools/config/config.h.in. */
        @Owns {
            paths = (
                "include/catenae/compiler.h",
                "tools/config/config.h.in"
            );
        }
        @Public { header = "include/catenae/compiler.h"; }
        @Specified { documents = "requirements/compiler.sdoc"; }
    }
    part def Version :> CatenaeContracts::Component {
        doc /* The version, and the one the compiled core was built as. */
        @Owns {
            paths = (
                "include/catenae/version.h",
                "src/version.cpp"
            );
        }
        @Public { header = "include/catenae/version.h"; }
        @Specified { documents = "requirements/version.sdoc"; }
    }
    part def Check :> CatenaeContracts::Component {
        doc /* The checks, their codes and their handler; the default handler traps. */
        @Owns {
            paths = (
                "include/catenae/check.h",
                "src/handler/trap.cpp"
            );
        }
        @Public { header = "include/catenae/check.h"; }
        @Specified { documents = "requirements/check.sdoc"; }
    }
    part def Fwd :> CatenaeContracts::Component {
        doc /* The library's types declared ahead of their headers. */
        @Owns { paths = "include/catenae/fwd.h"; }
        @Public { header = "include/catenae/fwd.h"; }
        @Specified { documents = "requirements/fwd.sdoc"; }
    }
    part def Span :> CatenaeContracts::Component {
        doc /* span<T, Extent>: std::span's interface in C++17. */
        @Owns { paths = "include/catenae/span.h"; }
        @Public { header = "include/catenae/span.h"; }
        @Specified { documents = "requirements/span.sdoc"; }
        #TemplateParameter attribute T : CatenaeContracts::Type;
        #TemplateParameter attribute Extent : CatenaeContracts::Size;
    }
    part def Expected :> CatenaeContracts::Component {
        doc /* expected<T, E> and status: what can fail returns one. */
        @Owns { paths = "include/catenae/expected.h"; }
        @Public { header = "include/catenae/expected.h"; }
        @Specified { documents = "requirements/expected.sdoc"; }
        #TemplateParameter attribute T : CatenaeContracts::Type;
        #TemplateParameter attribute E : CatenaeContracts::Type;
    }
    part def Ratio :> CatenaeContracts::Component {
        doc /* ratio and ratio_t<Up, Down>: an exact fraction, a type when compiling. */
        @Owns { paths = "include/catenae/ratio.h"; }
        @Public { header = "include/catenae/ratio.h"; }
        @Specified { documents = "requirements/ratio.sdoc"; }
        @Spelled { cpp = "catenae::ratio_t"; }
        @Struct;
        #TemplateParameter attribute Up : CatenaeContracts::Word32;
        #TemplateParameter attribute Down : CatenaeContracts::Word32;
    }
    part def Ports :> CatenaeContracts::Component {
        doc /* port<S, Ch, L>, spectrum and wire_port, and the joint between two ports. */
        @Owns { paths = "include/catenae/port.h"; }
        @Public { header = "include/catenae/port.h"; }
        @Specified { documents = "requirements/port.sdoc"; }
        @Spelled { cpp = "catenae::port"; }
        @Struct;
        #TemplateParameter attribute S : Format;
        #TemplateParameter attribute Ch : CatenaeContracts::Size;
        #TemplateParameter attribute L : Layout;
    }
    part def SampleFormat :> CatenaeContracts::Component {
        doc /* The sample formats: float, double, and fixed<Storage, F> tags over raw integers. */
        @Owns { paths = "include/catenae/sample_format.h"; }
        @Public { header = "include/catenae/sample_format.h"; }
        @Specified { documents = "requirements/sample_format.sdoc"; }
    }
    part def SampleTraits :> CatenaeContracts::Component {
        doc /* Each format's coefficients, accumulator and one rounding point. */
        @Owns { paths = "include/catenae/sample_traits.h"; }
        @Public { header = "include/catenae/sample_traits.h"; }
        @Specified { documents = "requirements/sample_traits.sdoc"; }
    }
    part def Narrow :> CatenaeContracts::Component {
        doc /* narrow, round_sat and clamp_sat: integer conversions that keep the value or saturate. */
        @Owns { paths = "include/catenae/narrow.h"; }
        @Public { header = "include/catenae/narrow.h"; }
        @Specified { documents = "requirements/narrow.sdoc"; }
    }
    part def Shift :> CatenaeContracts::Component {
        doc /* The signed shifts, defined for every operand. */
        @Owns { paths = "include/catenae/detail/shift.h"; }
        @Specified { documents = "requirements/shift.sdoc"; }
    }
    part def TableView :> CatenaeContracts::Component {
        doc /* table_view<T, N>: a table a configuration holds by view. */
        @Owns { paths = "include/catenae/table_view.h"; }
        @Public { header = "include/catenae/table_view.h"; }
        @Specified { documents = "requirements/table_view.sdoc"; }
        #TemplateParameter attribute T : CatenaeContracts::Type;
        #TemplateParameter attribute N : CatenaeContracts::Size;
    }
    part def Named :> CatenaeContracts::Stage {
        doc /* named<Name, Stage>: a stage a chain finds by a name, at no byte. */
        @Owns { paths = "include/catenae/named.h"; }
        @Public { header = "include/catenae/named.h"; }
        @Specified { documents = "requirements/named.sdoc"; }
        @Holds { parameter = "Stage"; }
        #TemplateParameter attribute Name : CatenaeContracts::Type;
        #TemplateParameter attribute Stage : CatenaeContracts::Type;
    }
    part def OneToOne :> CatenaeContracts::Component {
        doc /* What a stage that writes a frame for each frame it reads declares. */
        @Owns { paths = "include/catenae/one_to_one.h"; }
        @Public { header = "include/catenae/one_to_one.h"; }
        @Specified { documents = "requirements/one_to_one.sdoc"; }
    }
    part def StageHeader :> CatenaeContracts::Component {
        doc /* What a stage's header includes, and a helper it writes a stage with: a parameter's bits. */
        @Owns {
            paths = (
                "include/catenae/stage.h",
                "include/catenae/detail/bits.h"
            );
        }
        @Public { header = "include/catenae/stage.h"; }
        @Specified { documents = "requirements/stage.sdoc"; }
    }
    part def With :> CatenaeContracts::Component {
        doc /* A spec's or a design's setters, one for each member, a line each. */
        @Owns { paths = "include/catenae/with.h"; }
        @Public { header = "include/catenae/with.h"; }
        @Specified { documents = "requirements/with.sdoc"; }
        @SatisfiesNone { reason = "Its setters write a spec or a design and add no property of the library's own."; }
    }
    part def Made :> CatenaeContracts::Component {
        doc /* A stage made by its designer: the stage, or the designer's status. */
        @Owns { paths = "include/catenae/made.h"; }
        @Public { header = "include/catenae/made.h"; }
        @Specified { documents = "requirements/made.sdoc"; }
    }
    part def StageTraits :> CatenaeContracts::Component {
        doc /* What a stage is, read and checked when compiling. */
        @Owns {
            paths = (
                "include/catenae/stage_traits.h",
                "include/catenae/detail/detect.h"
            );
        }
        @Public { header = "include/catenae/stage_traits.h"; }
        @Specified { documents = "requirements/stage.sdoc"; }
    }
    part def JunctionTraits :> CatenaeContracts::Component {
        doc /* What a junction is, read and checked when compiling. */
        @Owns { paths = "include/catenae/junction_traits.h"; }
        @Public { header = "include/catenae/junction_traits.h"; }
        @Specified { documents = "requirements/junction.sdoc"; }
    }
    part def AnalyzerTraits :> CatenaeContracts::Component {
        doc /* What an analyzer is, read and checked when compiling. */
        @Owns { paths = "include/catenae/analyzer_traits.h"; }
        @Public { header = "include/catenae/analyzer_traits.h"; }
        @Specified { documents = "requirements/analyzer.sdoc"; }
    }
    part def GeneratorTraits :> CatenaeContracts::Component {
        doc /* What a generator is, read and checked when compiling. */
        @Owns { paths = "include/catenae/generator_traits.h"; }
        @Public { header = "include/catenae/generator_traits.h"; }
        @Specified { documents = "requirements/generator.sdoc"; }
        @SatisfiesNone {
            reason = "requirements/library.sdoc does not yet bring generators into the library's scope.";
        }
    }
    part def Chain :> CatenaeContracts::Stage {
        doc /* chain<Stages...>: a stage whose joints are proven when its type is formed. */
        @Owns {
            paths = (
                "include/catenae/chain.h",
                "include/catenae/detail/residue.h",
                "include/catenae/detail/views.h",
                "include/catenae/detail/arrival.h"
            );
        }
        @Public { header = "include/catenae/chain.h"; }
        @Specified { documents = "requirements/chain.sdoc"; }
        @Holds { parameter = "Stages"; }
        #TemplateParameter attribute Stages : CatenaeContracts::Type[1..*] ordered;
        action process : CatenaeContracts::Process {
            @CallForm { reason = "overloaded: the entries over spans, over containers and with controls"; }
        }
        exhibit state :>> lifecycle : CatenaeLifecycle::ChainLifecycle;
        // chain.md's other rows, each named by its member: a template, a construction or a type
        // is listed by the compile check, not stated (choice E of the audit).
        action 'C' {
            doc /* A chain with no argument, where every stage has a default. */
            @Row { page = "docs/contracts/chain.md"; member = "C"; }
            @Unchecked { reason = "a construction, not a member function"; }
        }
        action make_chain {
            doc /* A chain of one stage. */
            @Row { page = "docs/contracts/chain.md"; member = "chain"; }
            @Unchecked { reason = "a function template of the namespace"; }
        }
        action with_chunk {
            doc /* A chain run in chunks of a set length. */
            @Row { page = "docs/contracts/chain.md"; member = "with_chunk"; }
            @Unchecked { reason = "a function template of the namespace"; }
        }
        action run {
            doc /* The work with no check, what an enclosing chain calls. */
            @Row { page = "docs/contracts/chain.md"; member = "run"; }
            @Unchecked { reason = "held by stage_traits, which a chain meets as a stage"; }
        }
        action reset {
            doc /* Each stage resets its own part of the state. */
            @Row { page = "docs/contracts/chain.md"; member = "reset"; }
            @Unchecked { reason = "held by stage_traits, which a chain meets as a stage"; }
        }
        action stage {
            doc /* One stage's configuration, by position or by type. */
            @Row { page = "docs/contracts/chain.md"; member = "stage"; }
            @Unchecked { reason = "a member template and a function template of the namespace"; }
        }
        action stage_state {
            doc /* One stage's part of a state, by position or by type. */
            @Row { page = "docs/contracts/chain.md"; member = "stage_state"; }
            @Unchecked { reason = "a member template"; }
        }
        action apply_design {
            doc /* One stage's set_design, from a function of the namespace. */
            @Row { page = "docs/contracts/chain.md"; member = "apply_design"; }
            @Unchecked { reason = "a function template of the namespace"; }
        }
        action controls {
            doc /* The entries of the stages with a control, in order. */
            @Row { page = "docs/contracts/chain.md"; member = "controls"; }
            @Unchecked { reason = "a type alias over the stages it holds"; }
        }
        action latency_before {
            doc /* The latency of the stages ahead of one. */
            @Row { page = "docs/contracts/chain.md"; member = "latency_before"; }
            @Unchecked { reason = "a member template"; }
        }
    }

    part def ContractsFamily {
        doc /* The family's components, and the library requirements each satisfies. */
        part namespace : Namespace;
        part compiler : Compiler;
        part version : Version;
        part check : Check;
        part fwd : Fwd;
        part span : Span;
        part expected : Expected;
        part ratio : Ratio;
        part ports : Ports;
        part sampleFormat : SampleFormat;
        part sampleTraits : SampleTraits;
        part narrow : Narrow;
        part shift : Shift;
        part tableView : TableView;
        part named : Named;
        part oneToOne : OneToOne;
        part stageHeader : StageHeader;
        part with : With;
        part made : Made;
        part stageTraits : StageTraits;
        part junctionTraits : JunctionTraits;
        part analyzerTraits : AnalyzerTraits;
        part generatorTraits : GeneratorTraits;
        part chain : Chain;

        satisfy 'CAT-LIB-022' by namespace;
        satisfy 'CAT-LIB-028' by namespace;
        satisfy 'CAT-LIB-023' by compiler;
        satisfy 'CAT-LIB-026' by compiler;
        satisfy 'CAT-LIB-028' by compiler;
        satisfy 'CAT-LIB-027' by version;
        satisfy 'CAT-LIB-021' by check;
        satisfy 'CAT-LIB-022' by check;
        satisfy 'CAT-LIB-027' by fwd;
        satisfy 'CAT-LIB-021' by span;
        satisfy 'CAT-LIB-026' by span;
        satisfy 'CAT-LIB-013' by expected;
        satisfy 'CAT-LIB-002' by ratio;
        satisfy 'CAT-LIB-015' by ratio;
        satisfy 'CAT-LIB-015' by ports;
        satisfy 'CAT-LIB-016' by ports;
        satisfy 'CAT-LIB-025' by sampleFormat;
        satisfy 'CAT-LIB-024' by sampleTraits;
        satisfy 'CAT-LIB-025' by sampleTraits;
        satisfy 'CAT-LIB-025' by narrow;
        satisfy 'CAT-LIB-025' by shift;
        satisfy 'CAT-LIB-018' by tableView;
        satisfy 'CAT-LIB-005' by named;
        satisfy 'CAT-LIB-014' by named;
        satisfy 'CAT-LIB-001' by oneToOne;
        satisfy 'CAT-LIB-017' by oneToOne;
        satisfy 'CAT-LIB-013' by made;
        satisfy 'CAT-LIB-017' by stageHeader;
        satisfy 'CAT-LIB-020' by stageHeader;
        satisfy 'CAT-LIB-017' by stageTraits;
        satisfy 'CAT-LIB-018' by stageTraits;
        satisfy 'CAT-LIB-019' by stageTraits;
        satisfy 'CAT-LIB-020' by stageTraits;
        satisfy 'CAT-LIB-007' by junctionTraits;
        satisfy 'CAT-LIB-023' by junctionTraits;
        satisfy 'CAT-LIB-006' by analyzerTraits;
        satisfy 'CAT-LIB-005' by chain;
        satisfy 'CAT-LIB-014' by chain;
        satisfy 'CAT-LIB-016' by chain;
        satisfy 'CAT-LIB-021' by chain;
    }
}

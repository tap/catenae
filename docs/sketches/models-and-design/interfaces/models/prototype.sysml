// Copyright 2026 Timothy Place

package Prototype {
    doc /*
     * The prototype choice G asks for before PR I, not the library's: a stage whose run depends
     * on a template argument, in the form D61 gives a controlled svf (toggled.h, a sketch beside
     * the generator), and the battery's controlled fixture. The generic part declares the
     * template; each refinement binds the argument its operations depend on, and the compile
     * check gives each refinement a specialization of its own.
     */
    private import CatenaeMetadata::*;
    private import CatenaeContracts::*;

    enum def Toggle {
        doc /* Whether a toggled stage takes a level control. */
        @Spelled { cpp = "catenae_sketch::toggle"; }
        @Underlying { type = "std::uint8_t"; }
        none;
        level;
    }
    enum def FixtureFlaw {
        doc /* What a broken fixture gets wrong. */
        @Spelled { cpp = "catenae_fixtures::flaw"; }
        @Underlying { type = "int"; }
        none;
        cut;
        scaled;
        held_at_rest;
        unclamped;
        reset_reads;
    }

    abstract part def Toggled :> Stage, RestsAtZero {
        doc /* toggled<S, Ch, Control>: a copy without a control, a level applied with one. */
        @Spelled { cpp = "catenae_sketch::toggled"; }
        #TemplateParameter attribute S : Format;
        #TemplateParameter attribute Ch : Size;
        #TemplateParameter attribute Control : Toggle;
        port :>> input {
            attribute :>> format = S;
            attribute :>> channels = Ch;
        }
        port :>> output {
            attribute :>> format = S;
            attribute :>> channels = Ch;
        }
    }
    part def ToggledPlain :> Toggled, Plain {
        doc /* toggled<S, Ch, toggle::none>: run of four arguments. */
        attribute :>> Control = Toggle::none;
    }
    part def ToggledLevel :> Toggled, Controlled {
        doc /* toggled<S, Ch, toggle::level>: run of five arguments and run_held. */
        attribute :>> Control = Toggle::level;
    }

    part def Swept :> Stage, Controlled, Resets, ExactLatency {
        doc /* The battery's controlled fixture: a frame late and scaled by a level control. */
        @Spelled { cpp = "catenae_fixtures::swept"; }
        #TemplateParameter attribute Ch : Size;
        #TemplateParameter attribute Flaw : FixtureFlaw;
        port :>> input {
            attribute :>> format = Format::float32;
            attribute :>> channels = Ch;
        }
        port :>> output {
            attribute :>> format = Format::float32;
            attribute :>> channels = Ch;
        }
    }
}

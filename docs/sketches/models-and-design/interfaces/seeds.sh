# Copyright 2026 Timothy Place
#
# The seeds measure.sh runs (its step 4), sourced by it: every seed the audit's four reviewers
# made (named A-, B-, D- for the reviewer, as docs/audits/2026-12-11-interfaces-amendment.md
# cites them), the amendment's own first seeds (orig-), and the revision's for its new checks
# (rev-), each carried onto the revised draft. `seed` changes the draft, `cseed` a copy of the
# headers. See measure.sh for the expectation's form.

# --- The compile check: a part's own operations, its template parameters, its bindings --------
seed orig-run-without-workspace 'compile:run is not' contracts.sysml 'calc def Run {' '        inout ws : Workspace;\n' ''
seed A-s05-run-input-inout 'compile:run is not' contracts.sysml 'calc def Run {' 'in input : Frames;' 'inout input : Frames;'
seed orig-format-after-channels 'compile:template parameter' families/recursive_filters.sysml 'part def Biquad ' \
    '#TemplateParameter attribute S : Format;\n        #TemplateParameter attribute Ch : Size;' \
    '#TemplateParameter attribute Ch : Size;\n        #TemplateParameter attribute S : Format;'
seed B-biquad-ch-sections-swapped 'compile:channels is not Ch' families/recursive_filters.sysml 'part def Biquad ' \
    '#TemplateParameter attribute Ch : Size;\n        #TemplateParameter attribute Sections : Size;' \
    '#TemplateParameter attribute Sections : Size;\n        #TemplateParameter attribute Ch : Size;'
seed B-D-biquad-without-overflow 'compile:template parameter' families/recursive_filters.sysml 'part def Biquad ' \
    '        #TemplateParameter attribute Overflow : BiquadOverflow;\n' ''
seed B-handoff-capacity-target-swapped 'compile:capacity_frames is not Capacity' families/threads_and_clocks.sysml 'part def Handoff ' \
    '#TemplateParameter attribute Capacity : Size;\n        #TemplateParameter attribute Target : Size;' \
    '#TemplateParameter attribute Target : Size;\n        #TemplateParameter attribute Capacity : Size;'
seed orig-handoff-without-push 'validate:feature-reference-referent' families/threads_and_clocks.sysml 'part def Handoff ' \
    '        #TemplateParameter attribute Push : Size;\n' ''
seed rev-template-parameter-unmarked 'compile:template parameter' families/recursive_filters.sysml 'part def Biquad ' \
    '#TemplateParameter attribute Sections : Size;' 'attribute Sections : Size;'
seed rev-kind-uint32 'compile:template (non-type )?parameter' families/recursive_filters.sysml 'part def Biquad ' \
    '#TemplateParameter attribute Ch : Size;' '#TemplateParameter attribute Ch : Word32;'
seed orig-set-design-const 'compile:set_design is not' contracts.sysml 'action def SetDesign {' '        @Mutating;\n' ''
seed B-design-of-mutating 'compile:design is not' contracts.sysml 'calc def DesignOf {' '@Row { page = "docs/contracts/stage.md"; member = "design"; }' \
    '@Row { page = "docs/contracts/stage.md"; member = "design"; }\n        @Mutating;'
seed B-make-unchecked 'compile:make is not' contracts.sysml 'calc def Make {' 'return made : Made;' 'return made : Size;'
seed rev-make-not-static 'compile:make is not' contracts.sysml 'calc def Make {' '        @Static;\n' ''
seed D-handoff-made-by-designer 'generate:has no C\+\+ spelling' families/threads_and_clocks.sysml 'part def Handoff :> Junction' \
    'part def Handoff :> Junction' 'part def Handoff :> Junction, MadeByDesigner'
seed D-resets 'compile:reset is not' families/recursive_filters.sysml 'part def Biquad :> Stage, Plain, RestsAtZero' \
    'RestsAtZero' 'Resets'
seed orig-take-value-in 'compile:take compiles with its out argument' contracts.sysml 'calc def Take {' 'in apply : Apply;' 'out apply : Apply;'
seed rev-design-noexcept 'layer:Tail is @Nothrow' contracts.sysml 'calc def Tail {' '@Row { page = "docs/contracts/stage.md"; member = "tail_frames"; }' \
    '@Row { page = "docs/contracts/stage.md"; member = "tail_frames"; }\n        @Nothrow;'
seed rev-design-latency-retyped 'compile:latency is not' families/recursive_filters.sysml 'part def BiquadDesign ' \
    'action latency : LatencyOf {' 'action latency : Tail {'
seed rev-port-format-wrong 'compile:format is not float' families/recursive_filters.sysml 'part def Svf ' \
    'attribute :>> format = S;' 'attribute :>> format = Format::float32;'
seed rev-controlled-plain 'compile:ToggledLevel: run is not' prototype.sysml 'part def ToggledLevel :> Toggled, Controlled' \
    'Toggled, Controlled' 'Toggled, Plain'
seed rev-toggled-literal 'compile:redefinition of' prototype.sysml 'part def ToggledLevel ' \
    'attribute :>> Control = Toggle::level;' 'attribute :>> Control = Toggle::none;'
seed rev-holds-wrong 'compile:cutoff_name' families/contracts.sysml 'part def Named ' '@Holds { parameter = "Stage"; }' \
    '@Holds { parameter = "Name"; }'

# --- Redefinitions and the effective parameters (choice G) ------------------------------------
seed A-s06-redefine-misspelled 'validate:unresolved reference: mkae' families/recursive_filters.sysml 'part def Svf ' 'action :>> make {' 'action :>> mkae {'
seed A-s07-redefine-without-redefines 'validate:Duplicate of inherited member name' families/recursive_filters.sysml 'part def Svf ' 'action :>> make {' 'action make {'
seed A-s07b-redefine-retyped 'generate:adds the parameter spec' families/recursive_filters.sysml 'part def Svf ' 'action :>> make {' 'action :>> make : Tail {'
seed A-s15-param-in-redefinition 'generate:adds the parameter extra' families/recursive_filters.sysml 'part def Svf ' \
    'in :>> spec : SvfSpec;' 'in :>> spec : SvfSpec;\n            in extra : Size;'
seed A-s19-param-direction-redefined 'validate:redefinition-direction-conformance' families/recursive_filters.sysml 'part def Svf ' \
    'in :>> spec : SvfSpec;' 'out :>> spec : SvfSpec;'
seed A-s14-specialized-run 'validate:Duplicate of inherited member name' families/recursive_filters.sysml 'part def Biquad ' \
    'action :>> run {' 'action :>> run : RunHeld {'

# --- What the traits hold, which check 11 does not restate (choice B) -------------------------
seed A-s01-outputs-for-st-inout 'miss: the traits hold this member by its call, which this form also meets; check 11 does not restate a member a trait requires (choice B), open question O24' contracts.sysml 'calc def OutputsFor {' 'in st : State;' 'inout st : State;'
seed D-outputs-for-st-workspace 'miss: the traits hold this member by its call, which this form also meets; check 11 does not restate a member a trait requires (choice B), open question O24' contracts.sysml 'calc def OutputsFor {' 'in st : State;' 'in st : Workspace;'
seed D-frames-needed-k-dropped 'miss: the traits hold this member by its call, which this form also meets; check 11 does not restate a member a trait requires (choice B), open question O24' contracts.sysml 'calc def FramesNeeded {' '        in k : Size;\n' ''
seed A-s02-set-design-design-inout 'compile:set_design is not' contracts.sysml 'action def SetDesign {' 'in design : Design;' 'inout design : Design;'
seed A-s03-B-junction-latency-st-inout 'miss: the traits hold this member by its call, which this form also meets; check 11 does not restate a member a trait requires (choice B), open question O24' contracts.sysml 'calc def JunctionLatencyOf {' 'in st : State;' 'inout st : State;'
seed A-s04-B-push-sink-out 'miss: the traits hold this member by its call, which this form also meets; check 11 does not restate a member a trait requires (choice B), open question O24' contracts.sysml 'calc def Push {' 'in sink : Frames;' 'out sink : Frames;'
seed A-s05b-pull-source-in 'miss: the traits hold this member by its call, which this form also meets; check 11 does not restate a member a trait requires (choice B), open question O24' contracts.sysml 'calc def Pull {' 'out source : Frames;' 'in source : Frames;'
seed orig-pull-without-real 'miss: the traits hold this member by its call, which this form also meets; check 11 does not restate a member a trait requires (choice B), open question O24' contracts.sysml 'calc def Pull {' '        return real : Size;\n' ''
seed B-serves-quantum-boolean 'miss: the traits hold this member by its call, which this form also meets; check 11 does not restate a member a trait requires (choice B), open question O24' contracts.sysml 'calc def Serves {' 'in quantum : Size;' 'in quantum : Flag;'

# --- The contract layer held to its pages and traits (choice B) -------------------------------
seed rev-row-misnamed 'layer:names tail_frames' contracts.sysml 'calc def Tail {' 'member = "tail_frames"' 'member = "tail_frame"'
seed rev-row-dropped 'layer:names flush_residue' contracts.sysml 'calc def Residue {' \
    '        @Row { page = "docs/contracts/stage.md"; member = "flush_residue"; }\n' ''
seed rev-nothrow-dropped 'layer:Reset is not @Nothrow' contracts.sysml 'action def Reset {' '        @Nothrow;\n' ''
seed rev-number-in-doc 'layer:holds the number' contracts.sysml 'calc def Tail {' 'doc /* A tail. */' 'doc /* A tail, in 2 parts. */'

# --- Messages (choice F) ----------------------------------------------------------------------
seed A-s11-message-wrong-def 'messages:is of CatenaeContracts::Pull' threads.sysml 'occurrence def HandoffThreads' 'message push of Push' 'message push of Pull'
seed A-s12-message-wrong-receiver 'messages:Junction::restart is' threads.sysml 'occurrence def HandoffThreads' 'to ring.push {' 'to ring.restart {'
seed A-s20-set-before-take 'messages:not ordered' threads.sysml 'occurrence def RedesignAcrossThreads' 'first take then set;' 'first set then take;'
seed rev-messages-unordered 'messages:not ordered' threads.sysml 'occurrence def RedesignAcrossThreads' '        first take then set;\n' ''
seed rev-crossing-without-junction 'messages:held by audio and called from control' threads.sysml 'occurrence def RedesignAcrossThreads' \
    'message set of SetDesign from audio' 'message set of SetDesign from control'
seed rev-static-to-instance 'messages:make is static' threads.sysml 'occurrence def RedesignAcrossThreads' 'to biquadType.make' 'to audio.stage.make'
seed rev-one-side-two-threads 'messages:called from 2 threads' threads.sysml 'occurrence def HandoffThreads' \
    'message restart of Restart from consumer' 'message restart of Restart from producer'
seed A-s13-message-tail-ambiguous 'validate:unresolved reference: stage' threads.sysml 'occurrence def RedesignAcrossThreads' 'to audio.stage.run' 'to stage.run'

# --- Part-level edges and performs (choices C and H) ------------------------------------------
seed orig-svf-performs-what-it-does-not-call 'edges:NOT NAMED' families/recursive_filters.sysml 'part def Svf ' \
    'perform designer.rows;' 'perform designer.from_table;'
seed A-s08-perform-missing-action 'validate:unresolved member: tabel' families/recursive_filters.sysml 'part def Biquad ' \
    'perform designer.table;' 'perform designer.tabel;'
seed A-s09-perform-by-qualified-name 'miss: not a defect; a perform by its qualified name is the same call (finding A10, fixed)' families/recursive_filters.sysml 'part def Biquad ' \
    'perform kernel.biquad_cascade_block;' 'perform BiquadKernel::biquad_cascade_block;'
seed A-s10-perform-wrong-ref-part 'validate:Duplicate of other owned member name' families/recursive_filters.sysml 'part def Biquad ' \
    'perform kernel.biquad_cascade_block;' 'perform fixedKernel.biquad_fixed_block;'
seed rev-detail-call-unperformed 'edges:performs it nowhere' families/recursive_filters.sysml 'part def RampedBiquad ' \
    '            perform kernel.biquad_cascade_frame;\n' ''
seed rev-own-perform-unnamed 'edges:NOT NAMED in its code' families/recursive_filters.sysml 'part def Svf ' \
    'perform svf_ramp_row;' 'perform svf_finite_number;'
seed A-s18-designer-composite 'miss: not a defect; a composite part declares what it holds as a ref part does (finding A12)' families/recursive_filters.sysml 'part def Biquad ' \
    'ref part designer : BiquadDesign {' 'part designer : BiquadDesign {'
seed rev-declared-not-reached 'edges:reaches none of its files' families/recursive_filters.sysml 'part def BiquadKernel ' \
    '        action biquad_cascade_block;\n' '        ref part svf : Svf;\n        action biquad_cascade_block;\n'

# --- The lifecycles and the rest of the model, which check_model.py holds ---------------------
seed A-s16-attribute-value-in-part 'generate:has a value' families/recursive_filters.sysml 'part def Svf ' \
    '#TemplateParameter attribute Sections : Size;' '#TemplateParameter attribute Sections : Size = 2;'
seed A-s17-transition-accepts-action-def 'validate:unresolved reference: Run' lifecycle.sysml 'state def StageLifecycle' 'accept Reset' 'accept Run'

# --- Code seeds: a copy of the headers changed, the draft's check unchanged --------------------
cseed D-biquad-has-no-make 'compile:make is not' biquad.h 'make(const biquad_spec& spec)' 'make_renamed(const biquad_spec& spec)'
cseed D-serves-ushort-and-bool 'miss: the traits hold this member by its call, which this form also meets; check 11 does not restate a member a trait requires (choice B), open question O24' handoff.h \
    'static constexpr bool serves(std::size_t largest_pull, std::size_t quantum) noexcept' \
    'static constexpr bool serves(unsigned short largest_pull, bool quantum) noexcept'
cseed D-push-extra-defaulted 'miss: the traits hold this member by its call, which this form also meets; check 11 does not restate a member a trait requires (choice B), open question O24' handoff.h 'std::size_t push(state& st, span<const value_type> in) const noexcept' \
    'std::size_t push(state& st, span<const value_type> in, [[maybe_unused]] bool partial = false) const noexcept'
cseed D-restart-const-state 'miss: the traits hold this member by its call, which this form also meets; check 11 does not restate a member a trait requires (choice B), open question O24' handoff.h 'void restart(state& st) const noexcept' 'void restart(const state& st) const noexcept'
cseed D-latency-state-by-value 'miss: the traits hold this member by its call, which this form also meets; check 11 does not restate a member a trait requires (choice B), open question O24' handoff.h 'junction_latency latency(const state&) const noexcept' \
    'junction_latency latency(state) const noexcept'
cseed D-post-by-value 'compile:post is not' mailbox.h 'void post(const T& value) noexcept' 'void post(T value) noexcept'
cseed B-biquad-ch-is-uint32 'compile:template (non-type )?parameter' biquad.h 'template <typename S, std::size_t Ch, std::size_t Sections = 1,' \
    'template <typename S, std::uint32_t Ch, std::size_t Sections = 1,'
cseed rev-design-not-noexcept 'compile:tail_frames is not noexcept' biquad_design.h 'constexpr std::size_t tail_frames() const noexcept' \
    'constexpr std::size_t tail_frames() const'
cseed rev-set-design-by-value 'compile:set_design is not' biquad.h 'constexpr void set_design(const design_type& design) noexcept' \
    'constexpr void set_design(design_type design) noexcept'

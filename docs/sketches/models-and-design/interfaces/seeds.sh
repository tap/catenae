# Copyright 2026 Timothy Place
#
# The seeds measure.sh runs (its step 4), sourced by it: the seeds the audit's four reviewers
# made that apply to the revised draft (named A-, B-, D- for the reviewer, as
# docs/audits/2026-12-11-interfaces-amendment.md cites them), the amendment's own first seeds
# (orig-), the revision's for its new checks (rev-), and the second audit's. `seed` changes the
# draft, `cseed` and `rseed` a copy of the tree (a header, or any path), `rmseed` both. See
# measure.sh for the expectation's form.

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
seed B-make-unchecked 'compile:from_spec is not' contracts.sysml 'calc def FromSpec {' 'return made : Made;' 'return made : Size;'
seed rev-make-not-static 'compile:from_spec is not' contracts.sysml 'calc def FromSpec {' '        @Static;\n' ''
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

# --- Redefinitions and the effective parameters (audit choice G) ------------------------------------
seed A-s06-redefine-misspelled 'validate:unresolved reference: from_sepc' families/recursive_filters.sysml 'part def Svf ' 'action :>> from_spec {' 'action :>> from_sepc {'
seed A-s07-redefine-without-redefines 'validate:Duplicate of inherited member name' families/recursive_filters.sysml 'part def Svf ' 'action :>> from_spec {' 'action from_spec {'
seed A-s07b-redefine-retyped 'generate:adds the parameter spec' families/recursive_filters.sysml 'part def Svf ' 'action :>> from_spec {' 'action :>> from_spec : Tail {'
seed A-s15-param-in-redefinition 'generate:adds the parameter extra' families/recursive_filters.sysml 'part def Svf ' \
    'in :>> spec : SvfSpec;' 'in :>> spec : SvfSpec;\n            in extra : Size;'
seed A-s19-param-direction-redefined 'validate:redefinition-direction-conformance' families/recursive_filters.sysml 'part def Svf ' \
    'in :>> spec : SvfSpec;' 'out :>> spec : SvfSpec;'
seed A-s14-specialized-run 'validate:Duplicate of inherited member name' families/recursive_filters.sysml 'part def Biquad ' \
    'action :>> run {' 'action :>> run : RunHeld {'

# --- What the traits hold, which check 11 does not restate (audit choice B) -------------------------
seed A-s01-outputs-for-st-inout 'miss: the traits hold this member by its call, which this form also meets; check 11 does not restate a member a trait requires (audit choice B), the answer to O24' contracts.sysml 'calc def OutputsFor {' 'in st : State;' 'inout st : State;'
seed D-outputs-for-st-workspace 'miss: the traits hold this member by its call, which this form also meets; check 11 does not restate a member a trait requires (audit choice B), the answer to O24' contracts.sysml 'calc def OutputsFor {' 'in st : State;' 'in st : Workspace;'
seed D-frames-needed-k-dropped 'miss: the traits hold this member by its call, which this form also meets; check 11 does not restate a member a trait requires (audit choice B), the answer to O24' contracts.sysml 'calc def FramesNeeded {' '        in k : Size;\n' ''
seed A-s02-set-design-design-inout 'compile:set_design is not' contracts.sysml 'action def SetDesign {' 'in design : Design;' 'inout design : Design;'
seed A-s03-B-junction-latency-st-inout 'miss: the traits hold this member by its call, which this form also meets; check 11 does not restate a member a trait requires (audit choice B), the answer to O24' contracts.sysml 'calc def JunctionLatencyOf {' 'in st : State;' 'inout st : State;'
seed A-s04-B-push-sink-out 'miss: the traits hold this member by its call, which this form also meets; check 11 does not restate a member a trait requires (audit choice B), the answer to O24' contracts.sysml 'calc def Push {' 'in sink : Frames;' 'out sink : Frames;'
seed A-s05b-pull-source-in 'miss: the traits hold this member by its call, which this form also meets; check 11 does not restate a member a trait requires (audit choice B), the answer to O24' contracts.sysml 'calc def Pull {' 'out source : Frames;' 'in source : Frames;'
seed orig-pull-without-real 'miss: the traits hold this member by its call, which this form also meets; check 11 does not restate a member a trait requires (audit choice B), the answer to O24' contracts.sysml 'calc def Pull {' '        return real : Size;\n' ''
seed B-serves-quantum-boolean 'miss: the traits hold this member by its call, which this form also meets; check 11 does not restate a member a trait requires (audit choice B), the answer to O24' contracts.sysml 'calc def Serves {' 'in quantum : Size;' 'in quantum : Flag;'

# --- The contract layer held to its pages and traits (audit choice B) -------------------------------
seed rev-row-misnamed 'layer:names tail_frames' contracts.sysml 'calc def Tail {' 'member = "tail_frames"' 'member = "tail_frame"'
seed rev-row-dropped 'layer:names flush_residue' contracts.sysml 'calc def Residue {' \
    '        @Row { page = "docs/contracts/stage.md"; member = "flush_residue"; }\n' ''
seed rev-nothrow-dropped 'layer:Reset is not @Nothrow' contracts.sysml 'action def Reset {' '        @Nothrow;\n' ''
seed rev-number-in-doc 'layer:holds the number' contracts.sysml 'calc def Tail {' 'doc /* A tail. */' 'doc /* A tail, in 2 parts. */'

# --- Messages (audit choice F) ----------------------------------------------------------------------
seed A-s11-message-wrong-def 'messages:is of CatenaeContracts::Pull' threads.sysml 'occurrence def HandoffThreads' 'message push of Push' 'message push of Pull'
seed A-s12-message-wrong-receiver 'messages:Junction::restart is' threads.sysml 'occurrence def HandoffThreads' 'to ring.push {' 'to ring.restart {'
seed A-s20-set-before-take 'messages:not ordered' threads.sysml 'occurrence def RedesignAcrossThreads' 'first take then set;' 'first set then take;'
seed rev-messages-unordered 'messages:not ordered' threads.sysml 'occurrence def RedesignAcrossThreads' '        first take then set;\n' ''
seed rev-crossing-without-junction 'messages:held by audio and called from control' threads.sysml 'occurrence def RedesignAcrossThreads' \
    'message set of SetDesign from audio' 'message set of SetDesign from control'
seed rev-static-to-instance 'messages:from_spec is static' threads.sysml 'occurrence def RedesignAcrossThreads' 'to biquadType.from_spec' 'to audio.stage.from_spec'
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
cseed D-biquad-has-no-make 'compile:from_spec is not' biquad.h 'from_spec(const biquad_spec& spec)' 'from_spec_renamed(const biquad_spec& spec)'
cseed D-serves-ushort-and-bool 'miss: the traits hold this member by its call, which this form also meets; check 11 does not restate a member a trait requires (audit choice B), the answer to O24' handoff.h \
    'static constexpr bool serves(std::size_t largest_pull, std::size_t quantum) noexcept' \
    'static constexpr bool serves(unsigned short largest_pull, bool quantum) noexcept'
cseed D-push-extra-defaulted 'miss: the traits hold this member by its call, which this form also meets; check 11 does not restate a member a trait requires (audit choice B), the answer to O24' handoff.h 'std::size_t push(state& st, span<const value_type> in) const noexcept' \
    'std::size_t push(state& st, span<const value_type> in, [[maybe_unused]] bool partial = false) const noexcept'
cseed D-restart-const-state 'miss: the traits hold this member by its call, which this form also meets; check 11 does not restate a member a trait requires (audit choice B), the answer to O24' handoff.h 'void restart(state& st) const noexcept' 'void restart(const state& st) const noexcept'
cseed D-latency-state-by-value 'miss: the traits hold this member by its call, which this form also meets; check 11 does not restate a member a trait requires (audit choice B), the answer to O24' handoff.h 'junction_latency latency(const state&) const noexcept' \
    'junction_latency latency(state) const noexcept'
cseed D-post-by-value 'compile:post is not' mailbox.h 'void post(const T& value) noexcept' 'void post(T value) noexcept'
cseed B-biquad-ch-is-uint32 'compile:template (non-type )?parameter' biquad.h 'template <typename S, std::size_t Ch, std::size_t Sections = 1,' \
    'template <typename S, std::uint32_t Ch, std::size_t Sections = 1,'
cseed rev-design-not-noexcept 'compile:tail_frames is not noexcept' biquad_design.h 'constexpr std::size_t tail_frames() const noexcept' \
    'constexpr std::size_t tail_frames() const'
cseed rev-set-design-by-value 'compile:set_design is not' biquad.h 'constexpr void set_design(const design_type& design) noexcept' \
    'constexpr void set_design(design_type design) noexcept'

# --- The second audit's: its own seeds (S2-), each on a path a reviewer found open, the first
# draft's seed the revision had dropped (orig-junction-latency-without-state; its other,
# ramped-biquad-undeclared, needs a declaration within a family, which audit choice C removed),
# the prototype reviewer's (R-), and changes that are not defects (N-). A `clean` change must pass
# every check. Two N- changes are refused, each by a rule as chosen: the number rule refuses
# x86-64 as it refuses any digit in prose (audit choice B), and an overload added to an operation
# the model states as one function is a change the model must follow (audit choice D).
cseed S2-B-run-catch-all 'compile:run is not one function' biquad.h \
    'std::size_t run(state& st, workspace&, span<const value_type> in, span<value_type> out) const noexcept {' \
    'template <typename... A>\n    std::size_t run(A&&...) const noexcept {\n        return 0;\n    }\n    std::size_t run_was(state& st, workspace&, span<const value_type> in, span<value_type> out) const noexcept {'
cseed S2-make-template 'compile:from_spec is not one function' biquad.h 'static expected<biquad, status> from_spec(const biquad_spec& spec) noexcept {' \
    'template <typename Spec>\n    static expected<biquad, status> from_spec(const Spec& spec) noexcept {'
seed orig-junction-latency-without-state 'miss: the traits hold this member by its call, which this form also meets; check 11 does not restate a member a trait requires (audit choice B), the answer to O24' contracts.sysml 'part def Junction {' 'action latency : JunctionLatencyOf;' 'action latency : LatencyOf;'
seed S2-calc-run-performs-unnamed 'edges:svf_finite_number: NOT NAMED' families/recursive_filters.sysml \
    'part def Svf ' 'action :>> run {' 'calc :>> run {' \
    'part def Svf ' 'perform svf_ramp_row;' 'perform svf_finite_number;'
seed S2-message-in-a-part 'messages:not an interaction' threads.sysml 'occurrence def HandoffThreads' 'occurrence def HandoffThreads' \
    'part def HandoffWiring {\n        part producer : Thread;\n        part ring : ThreadsAndClocks::Handoff;\n        message pull of Push from producer to ring.pull;\n    }\n    occurrence def HandoffThreads'
seed R-fromtable-gainshift-word32 'compile:from_table is not' families/recursive_filters.sysml 'calc def BiquadFromTable {' 'in gain_shift : Int;' 'in gain_shift : Word32;'
seed R-table-nothrow-dropped 'compile:table is noexcept, which the model does not say' families/recursive_filters.sysml 'calc def BiquadTable {' '        @Nothrow;\n' ''
seed R-port-channels-literal 'generate:bound to a literal' families/recursive_filters.sysml 'part def Biquad ' 'attribute :>> channels = Ch;' 'attribute :>> channels = 3;'
seed R-handoff-target-literal 'generate:bound to a literal' families/threads_and_clocks.sysml 'part def Handoff ' 'attribute target_frames : Size = Target' 'attribute target_frames : Size = 64'
seed R-numbers-untyped 'generate:numbers is an action with no definition' families/recursive_filters.sysml 'part def BiquadDesign ' 'action numbers : BiquadNumbersOf;' 'action numbers;'
seed R-design-sections-named-ch 'miss: a template parameter name is no part of the C++ type, and nothing binds this one, so its kind alone is checked' families/recursive_filters.sysml 'part def BiquadDesign ' '#TemplateParameter attribute Sections : Size;' '#TemplateParameter attribute Ch : Size;'
seed R-mailbox-T-format 'miss: a format and a type are both typename in C++, and nothing binds this parameter, so its kind alone is checked' families/threads_and_clocks.sysml 'part def Mailbox ' 'attribute T : Type;' 'attribute T : Format;'
seed R-stage-held-by-no-thread 'messages:held by no thread' threads.sysml \
    'occurrence def RedesignAcrossThreads' 'part box : ThreadsAndClocks::Mailbox;' 'part box : ThreadsAndClocks::Mailbox;\n        part shared : RecursiveFilters::Biquad;' \
    'occurrence def RedesignAcrossThreads' 'to audio.stage.set_design' 'to shared.set_design'
seed R-third-thread-pulls 'messages:called from 2 threads' threads.sysml \
    'occurrence def HandoffThreads' 'part consumer : Thread;' 'part consumer : Thread;\n        part monitor : Thread;' \
    'occurrence def HandoffThreads' 'message pull of Pull from consumer' 'message pull of Pull from monitor'
seed R-reset-while-running 'miss: reset carries no side until PR I gives it the side neither (the answer to O32); while neither side runs is the page rule, which check 9 does not read' threads.sysml \
    'occurrence def HandoffThreads' 'first restart then report;' 'first restart then report;\n        first report then clear;\n        first clear then push;' \
    'occurrence def HandoffThreads' 'message report of' 'message clear of Empty from producer to ring.reset {\n            @Pinned { requirements = "CAT-HANDOFF-004"; }\n        }\n        message report of'
seed R-message-wrong-op-consistent 'miss: a message whose definition and target agree states another call; whether its requirement pins that call is not read, and the answer to O32 holds a requirement to its receiver part'"'"'s documents, which this one is' threads.sysml 'occurrence def HandoffThreads' 'message report of ReportOf from consumer to ring.report' 'message report of JunctionLatencyOf from consumer to ring.latency'
seed R-pinned-nonexistent 'messages:CAT-HANDOFF-999, which no requirements' threads.sysml 'occurrence def HandoffThreads' 'requirements = "CAT-HANDOFF-004"' 'requirements = "CAT-HANDOFF-999"'
seed R-run-before-set 'miss: check 9 holds that each thread'"'"'s messages are ordered, not that the order is the right one' threads.sysml 'occurrence def RedesignAcrossThreads' 'first take then set;\n        first set then run;' 'first take then run;\n        first run then set;'
# --- The maintainer's answers to O25 and O26 -----------------------------------------------------
seed O25-both-sides-one-thread 'clean' threads.sysml \
    'occurrence def HandoffThreads' 'message push of Push from producer' 'message push of Push from consumer' \
    'occurrence def HandoffThreads' 'first pull then restart;' 'first push then pull;\n        first pull then restart;'
seed O26-consumer-unordered 'messages:of consumer are not ordered' threads.sysml 'occurrence def HandoffThreads' '        first pull then restart;\n' ''
seed O26-order-without-a-value 'messages:no value passes between them' threads.sysml \
    'occurrence def RedesignAcrossThreads' 'first post then take;' 'first from_spec then take;'
seed O26-push-then-pull 'clean' threads.sysml 'occurrence def HandoffThreads' 'first pull then restart;' 'first push then pull;\n        first pull then restart;'
seed R-perform-in-wrong-op 'edges:detail::biquad_cascade_block' families/recursive_filters.sysml 'part def Biquad ' '            perform kernel.biquad_cascade_block;\n' ''
seed R-svfdesign-finite-unperformed 'edges:detail::svf_finite,' families/recursive_filters.sysml 'part def SvfDesign ' '            perform stage.svf_finite;\n' ''
seed M-perform-dropped-from-one-refinement 'miss: check 12 reads svf.h as one code for its two specializations, so a call the controlled one makes is held by the perform in the plain one (finding I33)' families/recursive_filters.sysml 'part def SvfFrequency ' '            perform fixedKernel.twos_complement;\n' ''
seed R-number-in-comment 'layer:the number 8' families/recursive_filters.sysml 'part def Biquad ' '@Owns { paths = "include/catenae/biquad.h"; }' '@Owns { paths = "include/catenae/biquad.h"; }\n        comment /* At most 8 sections. */'
seed R-number-in-reason 'layer:the number 2' families/recursive_filters.sysml 'calc def GainShift {' 'reason = "static in floating point' 'reason = "2 forms: static in floating point'
seed R-control-shift-unperformed 'edges:detail::shift_toward_zero' families/recursive_filters.sysml 'part def RampedBiquad ' '            perform fixedKernel.shift_toward_zero;\n' ''
cseed R-code-table-not-noexcept 'compile:table is not noexcept' biquad_design.h 'constexpr const table_type& table() const noexcept {' 'constexpr const table_type& table() const {'
cseed R-code-numbers-removed 'compile:numbers is not one function' biquad_design.h 'constexpr const biquad_numbers& numbers() const noexcept {' 'constexpr const biquad_numbers& numbers_of() const noexcept {'
cseed R-code-svf-from-table-not-noexcept 'compile:from_table is not noexcept' svf_design.h 'std::uint32_t ramp_frames = 0) noexcept {' 'std::uint32_t ramp_frames = 0) {'
cseed R-code-svf-from-table-uint16 'compile:from_table is not static' svf_design.h 'std::uint32_t ramp_frames = 0) noexcept {' 'std::uint16_t ramp_frames = 0) noexcept {'
cseed R-code-ramp-frames-size 'compile:ramp_frames is not' svf_design.h 'constexpr std::uint32_t ramp_frames() const noexcept {' 'constexpr std::size_t ramp_frames() const noexcept {'
cseed R-code-post-not-noexcept 'compile:post is not noexcept' mailbox.h 'void post(const T& value) noexcept' 'void post(const T& value)'
rseed R-page-member-renamed 'layer:names tail_length' docs/contracts/stage.md '| `tail_frames()`' '| `tail_length()`'
rseed R-page-run-noexcept-dropped 'layer:does not say noexcept' docs/contracts/stage.md '| `run(state&, workspace&, in, out) const noexcept`' '| `run(state&, workspace&, in, out) const`'
rseed R-page-member-added 'layer:names warmup_frames' docs/contracts/stage.md '| `latency()` |' '| `warmup_frames() const noexcept` | Frames before the output is valid. |\n| `latency()` |'
rseed R-code-cross-family-include 'model:check 3' include/catenae/svf.h '#include "catenae/svf_design.h"' '#include "catenae/svf_design.h"\n#include "catenae/handoff.h"'
rmseed R-shift-unqualified-unperformed 'edges:calls shift_toward_zero' include/catenae/ramped_biquad.h \
    'return narrow<joint>(detail::shift_toward_zero(std::int64_t{v}, by));' \
    'using detail::shift_toward_zero;\n        return narrow<joint>(shift_toward_zero(std::int64_t{v}, by));' \
    families/recursive_filters.sysml 'part def RampedBiquad ' '            perform fixedKernel.shift_toward_zero;\n' ''
seed N-reorder-ops clean families/recursive_filters.sysml 'part def BiquadDesign ' 'action table : BiquadTable;\n        action numbers : BiquadNumbersOf;' 'action numbers : BiquadNumbersOf;\n        action table : BiquadTable;'
seed N-rename-ref-part clean families/recursive_filters.sysml \
    'part def Biquad ' 'ref part kernel : BiquadKernel;' 'ref part floatKernel : BiquadKernel;' \
    'part def Biquad ' 'perform kernel.biquad_cascade_block;' 'perform floatKernel.biquad_cascade_block;'
seed N-rename-lifeline clean threads.sysml \
    'occurrence def RedesignAcrossThreads' 'part box : ThreadsAndClocks::Mailbox;' 'part inbox : ThreadsAndClocks::Mailbox;' \
    'occurrence def RedesignAcrossThreads' 'to box.post' 'to inbox.post' \
    'occurrence def RedesignAcrossThreads' 'to box.take' 'to inbox.take'
seed N-redundant-succession clean threads.sysml 'occurrence def RedesignAcrossThreads' 'first from_spec then post;' 'first from_spec then post;\n        first from_spec then take;'
seed N-doc-x86-64 'layer:the number 64' contracts.sysml 'calc def Tail {' 'doc /* A tail. */' 'doc /* A tail, the same on x86-64 and Hexagon. */'
cseed N-code-nodiscard clean biquad_design.h 'constexpr const table_type& table() const noexcept {' '[[nodiscard]] constexpr const table_type& table() const noexcept {'
cseed N-code-overload-added 'compile:table is not one function' biquad_design.h '    constexpr const table_type& table() const noexcept {' '    constexpr const table_type& table(std::size_t /*unused*/) const noexcept {\n        return table();\n    }\n    constexpr const table_type& table() const noexcept {'
rseed N-code-angle-include clean include/catenae/svf_design.h '#include "catenae/detail/svf_kernel.h"' '#include <catenae/detail/svf_kernel.h>'
rseed N-code-reordered-includes clean include/catenae/biquad.h '#include "catenae/biquad_design.h"\n#include "catenae/compiler.h"' '#include "catenae/compiler.h"\n#include "catenae/biquad_design.h"'

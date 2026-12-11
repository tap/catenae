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

    part def Biquad :> CatenaeContracts::Stage {
        doc /* biquad<S, Ch, Sections, Overflow>: a cascade of second-order sections. */
        @Owns { paths = "include/catenae/biquad.h"; }
        @Public { header = "include/catenae/biquad.h"; }
        @Specified { documents = "requirements/biquad.sdoc"; }
        attribute S : Format;
        attribute Ch : Natural;
        attribute Sections : Natural;
        attribute Overflow : BiquadOverflow;
    }
    part def BiquadDesign :> CatenaeContracts::Component {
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
    }
    part def BiquadKernel :> CatenaeContracts::Component {
        doc /* The floating section, transposed direct form II, a frame at a time or over a buffer. */
        @Owns { paths = "include/catenae/detail/biquad_kernel.h"; }
        @Specified { documents = "requirements/biquad_kernel.sdoc"; }
    }
    part def IirFixed :> CatenaeContracts::Component {
        doc /* The fixed-point sections, wrapping or saturating. */
        @Owns { paths = "include/catenae/detail/iir_fixed.h"; }
        @Specified { documents = "requirements/iir_fixed.sdoc"; }
    }
    part def RampedBiquad :> CatenaeContracts::Stage {
        doc /* ramped_biquad<S, Ch, Sections, Overflow>: a biquad at rest that ramps every
             * coefficient to a new filter. */
        @Owns { paths = "include/catenae/ramped_biquad.h"; }
        @Public { header = "include/catenae/ramped_biquad.h"; }
        @Specified { documents = "requirements/ramped_biquad.sdoc"; }
        attribute S : Format;
        attribute Ch : Natural;
        attribute Sections : Natural;
        attribute Overflow : BiquadOverflow;
    }
    part def Svf :> CatenaeContracts::Stage {
        doc /* svf<S, Ch, Sections>: the state-variable filter whose design moves, ramped to. */
        @Owns { paths = ("include/catenae/svf.h", "include/catenae/detail/svf_kernel.h"); }
        @Public { header = "include/catenae/svf.h"; }
        @Specified { documents = "requirements/svf.sdoc"; }
        @Detailed { notebook = "design/svf.md"; }
        attribute S : Format;
        attribute Ch : Natural;
        attribute Sections : Natural;
    }
    part def SvfDesign :> CatenaeContracts::Component {
        doc /* svf_design<S, Sections>: the designer that works in the stage's own type. */
        @Owns { paths = ("include/catenae/svf_design.h", "src/svf_design.cpp"); }
        @Public { header = "include/catenae/svf_design.h"; }
        @Specified { documents = "requirements/svf_design.sdoc"; }
        @Detailed { notebook = "design/svf.md"; }
        attribute S : Format;
        attribute Sections : Natural;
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
        satisfy 'CAT-LIB-013' by svfDesign;
    }
}

// Copyright 2026 Timothy Place

package Catenae {
    doc /*
     * catenae as a library: a usage of each family, the umbrella header above them, and the
     * build's variation points. The model owns which files each component owns, the dependencies
     * allowed between families, the lifecycles, the threads, the variation points and which
     * library requirements each part satisfies; the numbers, the requirements' text and the
     * algorithms are the cards', the documents' and the design notebooks'.
     */
    private import ScalarValues::*;
    private import CatenaeMetadata::*;

    part def Umbrella :> CatenaeContracts::Component {
        doc /* catenae/catenae.h: every public header, above every family. */
        @Owns { paths = "include/catenae/catenae.h"; }
        @Unspecified { reason = "It includes the public headers and declares nothing of its own."; }
        @SatisfiesNone { reason = "What it includes satisfies; it adds nothing."; }
    }

    enum def CheckLevel {
        doc /* The checks a build makes: a caller's buffers always, the library's own promises at
             * the audit level. Each level is its own build tree. */
        @BuildOption { cmake = "CATENAE_CHECKS"; waf = "--checks"; amalgamate = "--checks"; }
        boundary;
        audit;
    }
    enum def FlushToZero {
        doc /* Whether the host flushes subnormals to zero. */
        @BuildOption { cmake = "CATENAE_FLUSH_TO_ZERO"; waf = "--flush-to-zero"; amalgamate = "--flush-to-zero"; }
        on;
        off;
    }
    enum def CxxStandard {
        doc /* The C++ standard catenae's own build compiles at; the files are the same at each. */
        @BuildOption { cmake = "CATENAE_CXX_STANDARD"; waf = "--std"; }
        '17';
        '20';
        '23';
    }
    enum def FftF32 {
        doc /* The float FFT's back end, or none. */
        @BuildOption { cmake = "CATENAE_FFT_F32"; waf = "--fft-f32"; amalgamate = "--fft-f32"; }
        own;
        cmsis;
        vdsp;
        none;
    }
    enum def FftF64 {
        doc /* The double FFT's back end, or none. */
        @BuildOption { cmake = "CATENAE_FFT_F64"; waf = "--fft-f64"; amalgamate = "--fft-f64"; }
        own;
        vdsp;
        none;
    }
    enum def FftQ15 {
        doc /* The q15 FFT's back end, or none. */
        @BuildOption { cmake = "CATENAE_FFT_Q15"; waf = "--fft-q15"; amalgamate = "--fft-q15"; }
        own;
        cmsis;
        none;
    }
    enum def FftQ31 {
        doc /* The q31 FFT's back end, or none. */
        @BuildOption { cmake = "CATENAE_FFT_Q31"; waf = "--fft-q31"; amalgamate = "--fft-q31"; }
        own;
        cmsis;
        none;
    }

    part def Library {
        doc /* The library as built: its families, its umbrella and the build's choices. */
        part contracts : Contracts::ContractsFamily;
        part recursiveFilters : RecursiveFilters::RecursiveFiltersFamily;
        part threadsAndClocks : ThreadsAndClocks::ThreadsAndClocksFamily;
        part umbrella : Umbrella;

        attribute checks : CheckLevel;
        attribute flushToZero : FlushToZero;
        attribute cxxStandard : CxxStandard;
        attribute fftF32 : FftF32;
        attribute fftF64 : FftF64;
        attribute fftQ15 : FftQ15;
        attribute fftQ31 : FftQ31;
    }
    part catenae : Library;
}

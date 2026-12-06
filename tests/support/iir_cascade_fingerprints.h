/// @file iir_cascade_fingerprints.h
/// @brief The recursive cascades by 6, 12 and 24, their pins (tests/test_iir_chain_reference.h).
//
// Copyright 2026 Timothy Place
//
// catenae's own (docs/contracts/conventions.md, "Pins"), taken from the battery's "[ pin by3 ]"
// lines (GCC 13, glibc 2.39, x86-64, contraction off; flush-to-zero on, and off for the gradual
// column): a row moves only in a change that means to move the numbers. Each row is iir_down_by
// or iir_up_by in one variant at a profile, as iir_chain_fingerprints.h's are: run from rest over
// 480 frames of the reference input, then flushed a stage at a time (each stage its window in
// turn), FNV-1a-64 of what both wrote in double, Q15 and Q31, and the chain's own latency.

#ifndef CATENAE_TESTS_SUPPORT_IIR_CASCADE_FINGERPRINTS_H
#define CATENAE_TESTS_SUPPORT_IIR_CASCADE_FINGERPRINTS_H

#include "iir_chain_fingerprints.h"

namespace catenae_test {

    namespace iir_cascade_fingerprints {

        using iir_chain_fingerprints::row;

        /// Each variant, each profile, down by 6, 12, 24 then up.
        constexpr row rows[48] = {
            {0, 0, 6, 0, 8170, 8170, 229, 369, 0x1.c9fcap+0, 0x1.c86918p-1, 0x9908d4e70a5dabc5u, 0x801e37c02267ef73u,
             0x53d282b696e6317bu, 0x2fc8d1a358b66ecdu},
            {0, 0, 12, 0, 8022, 8022, 185, 319, 0x1.dffaa8p+0, 0x1.c652d6p-1, 0xc42b0e1d45a88d92u, 0x885f25ee0dfcba8fu,
             0x4e333ce288448eeeu, 0x1c861f2f6bb22476u},
            {0, 0, 24, 0, 7904, 7904, 164, 297, 0x1.f1fa1p+0, 0x1.c6b61p-1, 0x3eb3d0619483b637u, 0x7ed3a9e9d657e4d4u,
             0x47556ce73c2aa7d5u, 0x1a8d18e4583b93bcu},
            {0, 1, 6, 0, 51411, 51411, 3765, 4602, 0x1.577d78p+3, 0x1.564ed4p+2, 0xcd06cd788ac3e206u,
             0x8f24b1cda3a1974au, 0x900a6b66b4185345u, 0xe9a24157a857b4b4u},
            {0, 1, 12, 0, 101514, 101514, 7476, 9081, 0x1.67fbfcp+4, 0x1.54be2p+3, 0x31ab2fe8a69f757au,
             0x4bae210d5435a7b8u, 0xc2da1829c72cdaf6u, 0x56e5759932016ad6u},
            {0, 1, 24, 0, 200679, 200679, 14925, 18102, 0x1.757b8cp+5, 0x1.55088cp+4, 0xc122103ddb7714dau,
             0x41d3c3740ff091ecu, 0x6e3ed8db33643527u, 0x5b672dc26f6c58f7u},
            {0, 0, 6, 1, 9222, 9222, 246, 404, 0x1.b7f43cp+0, 0x1.58a5bcp+0, 0x07d5aac11fe890f1u, 0xee0ba31ababcb372u,
             0xb7aa296f3756285au, 0xdb4024e1631f25dfu},
            {0, 0, 12, 1, 9055, 9055, 201, 354, 0x1.ce053ap+0, 0x1.57430ap+0, 0xaa0d3e65a73f30b0u, 0xe1361064522a4f7cu,
             0x49f239db4173bf5fu, 0xf1bd0ea98aa9f4cbu},
            {0, 0, 24, 1, 8935, 8935, 180, 331, 0x1.e0014ap+0, 0x1.5782p+0, 0xe395c8dab9c00e25u, 0x218a3d4be8ffa12eu,
             0xe439ab62ccd62078u, 0xa3bb77c10f7ccac3u},
            {0, 1, 6, 1, 57723, 57723, 3867, 4815, 0x1.49f72ep+3, 0x1.027c4cp+3, 0x59bd7170c90fcf91u,
             0x252412f4617dfe21u, 0x775a409d0da867c0u, 0x48c36bb585de086cu},
            {0, 1, 12, 1, 113910, 113910, 7668, 9498, 0x1.5a83ecp+4, 0x1.017248p+4, 0x512311a3f0012c2bu,
             0xe062c82af9483fb0u, 0x6b00365da8d55802u, 0x1675107b5fff661fu},
            {0, 1, 24, 1, 225429, 225429, 15309, 18930, 0x1.6800f8p+5, 0x1.01a17ep+5, 0x4d4c7c94b8303a95u,
             0x8fd2868bc6177394u, 0xdcc4f5090a481301u, 0x8bce39356ec74b4du},
            {0, 0, 6, 2, 10027, 10027, 258, 429, 0x1.ac774p+0, 0x1.b01efep+0, 0xb5e12c6d9da6ca4cu, 0xfd172ef224f75adfu,
             0x8b9817b1e69f543fu, 0x5f1404daf18517e0u},
            {0, 0, 12, 2, 9980, 9980, 218, 386, 0x1.cfd77cp+0, 0x1.af0156p+0, 0x209902a24dab289bu, 0x5d6064f9b31a803au,
             0x8e4228d78b9c23abu, 0x4e3a460d745d3d76u},
            {0, 0, 24, 2, 9728, 9728, 193, 356, 0x1.d4910cp+0, 0x1.aecf2cp+0, 0x83fab103f29149fbu, 0xd521f5d7c738d48bu,
             0xca9080086e6d5a1au, 0xeefbd3207e307f8cu},
            {0, 1, 6, 2, 62550, 62550, 3939, 4965, 0x1.41597p+3, 0x1.44174p+3, 0x5e01ead1f65b7751u, 0xad53e68b6b757f57u,
             0x5ef0091cafba4ed1u, 0x7ae42a52da13acbeu},
            {0, 1, 12, 2, 125013, 125013, 7866, 9885, 0x1.5be19cp+4, 0x1.4341p+4, 0x84fc680450bf43d0u,
             0x5cbabd831ba513a9u, 0xba1f70a0f14e7394u, 0x95a937612fe3084au},
            {0, 1, 24, 2, 244452, 244452, 15609, 19524, 0x1.5f6ccap+5, 0x1.431b62p+5, 0x6306fbaf974240eau,
             0xb1c076659803f571u, 0x3d1c4dc47f337c5au, 0x07eabc05ee6259bfu},
            {0, 0, 6, 3, 22144, 22144, 505, 927, 0x1.7f29a2p+1, 0x1.016992p+2, 0xbad246445c26dc30u, 0x0fcc85bb1bc68c3fu,
             0xd6992cca2bf2dbeau, 0xf7596467853f4a73u},
            {0, 0, 12, 3, 20776, 20776, 444, 842, 0x1.91f1e2p+1, 0x1.009f86p+2, 0x184aa5a878bc833au,
             0x6c4bedc74848d555u, 0xb84b76414c0e2aa2u, 0x2e20738470187e38u},
            {0, 0, 24, 3, 20384, 20384, 418, 811, 0x1.97bd2cp+1, 0x1.008e0ap+2, 0x95478bc847b2c172u,
             0x3f3625a754f1b39bu, 0x4d700c33f26bd3edu, 0x13fbe138e55b476du},
            {0, 1, 6, 3, 135252, 135252, 5421, 7953, 0x1.1f5f38p+4, 0x1.821e5cp+4, 0x36985d27f1190e8fu,
             0xaceb0b990bb662ddu, 0xd6cd9b0d5437a806u, 0x24b3f785ce2e68acu},
            {0, 1, 12, 3, 254568, 254568, 10578, 15357, 0x1.2d7568p+5, 0x1.80ef48p+5, 0xd2ce08605b9603b5u,
             0x710e92da81060bfbu, 0x601b77f4f521c243u, 0x954836aab3e37674u},
            {0, 1, 24, 3, 500202, 500202, 21027, 30441, 0x1.31cddep+6, 0x1.80d51p+6, 0xbcb4a9f162af9c7bu,
             0xd8ebb44386c7b623u, 0x5b275078a3d61ef9u, 0xe86307d3a3bdc568u},
            {1, 0, 6, 0, 5805, 5805, 334, 568, 0x1.8p+2, 0x1.5eb03p-7, 0x86440f24fe824f87u, 0xab592bc4509edf38u,
             0x3422a830f960a37eu, 0x3c7c6e6a41fca8c2u},
            {1, 0, 12, 0, 5690, 5690, 294, 526, 0x1.ap+2, 0x1.9046fep-7, 0x0ee0783d4d5f6283u, 0x2f1fe82fabfdf3d4u,
             0xa13058b32932081cu, 0x4e83f60e65715ff9u},
            {1, 0, 24, 0, 5873, 5873, 281, 519, 0x1.a8p+2, 0x1.5d2288p-7, 0x73dfa8e9211bf17fu, 0xc914e98d42220d5bu,
             0xb4d1b9ff1d66faefu, 0x305b83bb243c0d8du},
            {1, 1, 6, 0, 37221, 37221, 4392, 5796, 0x1.2p+5, 0x1.070424p-4, 0x73b9d61948466f36u, 0x08227b831538cbb1u,
             0x5558502efbc20223u, 0x651433cafa2e0d01u},
            {1, 1, 12, 0, 73530, 73530, 8778, 11562, 0x1.38p+6, 0x1.2c354p-3, 0x35de993a46610b22u, 0xe6d20863f81ae4c7u,
             0x35e7a372f4c03c17u, 0x99e3736f5ad11492u},
            {1, 1, 24, 0, 151947, 151947, 17727, 23433, 0x1.3ep+7, 0x1.05d9e6p-2, 0xf40b25fb0815800fu,
             0x43908bbad909eddbu, 0x8b715fff816abd07u, 0xbf494b03e4bba407u},
            {1, 0, 6, 1, 7325, 7325, 441, 776, 0x1p+3, 0x1.ba695cp-7, 0x91a872b704651ba6u, 0xb8b4b33bde718636u,
             0xaff5b698366d908fu, 0xe1bce604f18806abu},
            {1, 0, 12, 1, 7660, 7660, 426, 782, 0x1.2p+3, 0x1.3314bap-7, 0xccbbe58b7a26abc5u, 0x162735460e0fa4a6u,
             0x3e49f617f8db16f8u, 0xdab746c7b640a29eu},
            {1, 0, 24, 1, 7614, 7614, 406, 761, 0x1.24p+3, 0x1.414756p-7, 0xd06ba73f8c255fadu, 0x119bd09e964fbde6u,
             0x910cd32202499d9au, 0x9642ab88764317f7u},
            {1, 1, 6, 1, 46341, 46341, 5034, 7044, 0x1.8p+5, 0x1.4bcf04p-4, 0x06b3555e0f97d358u, 0xffc1cea77ee28ffau,
             0x2bf2d0ac046a6421u, 0x88fc95b8eee0694du},
            {1, 1, 12, 1, 97170, 97170, 10368, 14640, 0x1.bp+6, 0x1.cc9f16p-4, 0xebf2f94515a4afb7u, 0x99c4f6472f206f77u,
             0x5b955d8e1f92684du, 0xefe6dcb7c4f078a5u},
            {1, 1, 24, 1, 193713, 193713, 20739, 29253, 0x1.b6p+7, 0x1.e1ebp-3, 0x9fc373788e65aea6u,
             0x03357ed7bcdb9c4fu, 0xa841eefcc04670bbu, 0xdf495e5b3248c3b9u},
            {1, 0, 6, 2, 8301, 8301, 491, 876, 0x1.3p+3, 0x1.1a7d4ap-6, 0x945c8ec6ece492dfu, 0x256cc8c9b7abd721u,
             0xf606e5ec417eff5cu, 0xe9b6a13516ef44aau},
            {1, 0, 12, 2, 8631, 8631, 475, 882, 0x1.4p+3, 0x1.d37aap-7, 0xf772fc7b0326b9a0u, 0x8506267ee4fa9ec8u,
             0xa450c2aee8cc4e25u, 0xa28da0ef948bf537u},
            {1, 0, 24, 2, 8585, 8585, 455, 861, 0x1.44p+3, 0x1.e337ep-7, 0x5e2c434119e471d6u, 0xb4ce1dec0cf07619u,
             0xb223405f3c2e08eau, 0x731f78a1d3313a06u},
            {1, 1, 6, 2, 52194, 52194, 5337, 7647, 0x1.c8p+5, 0x1.a7bbfp-4, 0x56d2e7d5763612c0u, 0x342c1330cab63279u,
             0x0b41afd10d39a967u, 0xe1290e84ac4284d3u},
            {1, 1, 12, 2, 108831, 108831, 10956, 15840, 0x1.ep+6, 0x1.5e9bf8p-3, 0x9e8dd10fa561f4bau,
             0xb670452c6f58fbbbu, 0x9d2953f7b06c1bc2u, 0xe37927f144e0b567u},
            {1, 1, 24, 2, 217026, 217026, 21915, 31653, 0x1.e6p+7, 0x1.6a69e8p-2, 0x22954312167f47c5u,
             0x9dbb016fd2e04489u, 0xe08085629fd7e9e6u, 0x45562d94c8029570u},
            {1, 0, 6, 3, 14055, 14055, 1173, 2207, 0x1.58p+4, 0x1.08b952p-12, 0x4a5500fba29df232u, 0xc273b087baba51e1u,
             0x9437455cf1ff9c6eu, 0x6cca9c79b53c69d5u},
            {1, 0, 12, 3, 13938, 13938, 1139, 2178, 0x1.64p+4, 0x1.0bd0a4p-12, 0x6df3af1e0ca9d4f1u, 0x0b8343bf25397592u,
             0xda9b26ff4afe9480u, 0xa020828f3d66dd4cu},
            {1, 0, 24, 3, 13935, 13935, 1121, 2160, 0x1.68p+4, 0x1.10d778p-12, 0xed5d5eeaee569a7fu, 0x502804d34bac5dd9u,
             0xc52ae48e6bf373c8u, 0xc1236c7a0f361a26u},
            {1, 1, 6, 3, 86721, 86721, 9429, 15633, 0x1.02p+7, 0x1.8d15fcp-10, 0xcfc41f168bf7bd39u, 0x925c4f544cd7e7fcu,
             0x18a82d31219bd2aeu, 0x2d9638ad40a916f8u},
            {1, 1, 12, 3, 172509, 172509, 18921, 31389, 0x1.0bp+8, 0x1.91b8f6p-9, 0xf06c15b2882a7a60u,
             0x540fb8b2273aa184u, 0x1729c71448b4cbbau, 0x8556c6c939d12cbcu},
            {1, 1, 24, 3, 345435, 345435, 37890, 62832, 0x1.0ep+9, 0x1.994334p-8, 0xc91fbaaa83921721u,
             0x844a5957b152dc26u, 0x1856d5991f05861du, 0xb37f95bfe76e8658u},
        };

    } // namespace iir_cascade_fingerprints

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_IIR_CASCADE_FINGERPRINTS_H

/// @file iir_thirdband_fingerprints.h
/// @brief The recursive stage by 3, its pins (tests/test_iir_thirdband_reference.cpp).
//
// Copyright 2026 Timothy Place
//
// catenae's own (docs/contracts/conventions.md, "Pins"): recorded from the battery's own output
// when the stage was written (GCC 13, glibc 2.39, x86-64, contraction off; the flushed column
// with the build's flush-to-zero on, the gradual one with -DCATENAE_FLUSH_TO_ZERO=off; Q15 and
// Q31 with its fixed-point arithmetic, the same either way), and a row moves only in a change
// that means to move the numbers. A hosted battery prints every row as it runs (its "[ pin ]"
// lines, a near-linear stage's "[ pin near ]"), in this form. Each row is the stage in a variant
// at a profile relaxed to a design divisor, run from rest over the battery's reference input in
// one call and then over its tail of zeros: FNV-1a-64 of what both wrote in double, Q15 and Q31,
// one sample word per step, and its latency and tails as the stage states them.

#ifndef CATENAE_TESTS_SUPPORT_IIR_THIRDBAND_FINGERPRINTS_H
#define CATENAE_TESTS_SUPPORT_IIR_THIRDBAND_FINGERPRINTS_H

#include <cstddef>
#include <cstdint>

namespace catenae_test {

    namespace iir_thirdband_fingerprints {

        /// One stage's pins.
        struct row {
            std::uint32_t up;          ///< L
            std::uint32_t down;        ///< M
            std::size_t   profile;     ///< 0 super_economy, 1 economy, 2 balanced, 3 transparent
            std::size_t   divisor;     ///< the design divisor
            std::size_t   processed;   ///< the frames the run wrote
            std::size_t   frames;      ///< with the tail's, in double
            std::size_t   window_f32;  ///< tail_frames() in float
            std::size_t   window_f64;  ///< in double
            std::size_t   window_q15;  ///< in Q15
            std::size_t   window_q31;  ///< in Q31
            double        nominal;     ///< latency().nominal, in output frames
            double        deviation;   ///< latency().deviation
            std::uint64_t f64;         ///< FNV-1a-64 of its double output, the tail's included
            std::uint64_t f64_gradual; ///< the same with flush-to-zero off, IEEE's gradual underflow
            std::uint64_t q15;         ///< of its Q15 output
            std::uint64_t q31;         ///< of its Q31 output
        };

        /// The nonlinear stage: each profile, each divisor, up then down.
        constexpr row rows[32] = {
            {3, 1, 0, 1, 720, 29622, 1202, 9634, 165, 327, 0x1.f86412p+1, 0x1.33e2f6p+1, 0x2698ffa8d80f6c29u,
             0x3850af0e3340a71fu, 0xe971fe5bed7185a5u, 0xd37f8292db2782c6u},
            {1, 3, 0, 1, 80, 9715, 3609, 28905, 498, 984, 0x1.5042b6p+0, 0x1.9a83f4p-1, 0x844ca5691894dbf3u,
             0x2c58f3e21f7b8130u, 0xbe91d6d810082816u, 0xffdfc7acbb5868f5u},
            {3, 1, 0, 2, 720, 14049, 556, 4443, 79, 154, 0x1.913798p+1, 0x1.37fa36p-2, 0x387a17736d38e3b3u,
             0xaf55ca361ccb06d3u, 0xa94da6c963ce6732u, 0x348a218571a11637u},
            {1, 3, 0, 2, 80, 4524, 1671, 13332, 240, 465, 0x1.0b7a66p+0, 0x1.9ff848p-4, 0x9006f22c42771586u,
             0x01ffed9463a15196u, 0x7b6265d2daa8dfdbu, 0xdf47a4c9aecf8470u},
            {3, 1, 0, 4, 720, 11760, 460, 3680, 60, 115, 0x1.48a0e8p+1, 0x1.c622fap-5, 0x6eec064fdba84128u,
             0x960d524445fcf585u, 0xb86b32d574857d8fu, 0x44867f1d393ce614u},
            {1, 3, 0, 4, 80, 3761, 1383, 11043, 183, 348, 0x1.b62bep-1, 0x1.2ec1fcp-6, 0x4b68a02479434521u,
             0xc90182ed40fe425cu, 0x0740f2875265121fu, 0x9db10281468e65cdu},
            {3, 1, 0, 8, 720, 6891, 258, 2057, 35, 66, 0x1.ff4444p+0, 0x1.788654p-7, 0xe38f9e2410c81c97u,
             0x6693b69ecc4525b6u, 0x1e1762b58068c715u, 0x05599973cd62c2c8u},
            {1, 3, 0, 8, 80, 2138, 777, 6174, 108, 201, 0x1.54d82ep-1, 0x1.f6086ep-9, 0x46be2dafb673a8d0u,
             0xfe428b60b4a0848fu, 0xe30f91fec2371f29u, 0x855277886ab29b06u},
            {3, 1, 1, 1, 720, 46782, 1913, 15354, 262, 522, 0x1.116486p+2, 0x1.0426e6p+2, 0x233ac481a45cb4efu,
             0x709930c100db62cdu, 0x29b6684bc8b024dbu, 0x087c1034b0ef30beu},
            {1, 3, 1, 1, 80, 15435, 5742, 46065, 789, 1569, 0x1.6c860ap+0, 0x1.5ade88p+0, 0x690a7fabcff46f1fu,
             0xdc9e1166e6ccf138u, 0x19e85c8fc8a40696u, 0x2ca0e0e5cfcfcd40u},
            {3, 1, 1, 2, 720, 14337, 567, 4539, 81, 157, 0x1.8e88dp+1, 0x1.9589f6p-2, 0xa3647d45f7a4fc84u,
             0xe5b30bd3cf19281du, 0x5394690abcf84dbau, 0x94b92fc23650aeb0u},
            {1, 3, 1, 2, 80, 4620, 1704, 13620, 246, 474, 0x1.09b08ap+0, 0x1.0e5bf8p-3, 0xe944481c5547dc6fu,
             0xa7f07ecde239fcd2u, 0xf41054419b47a3c5u, 0x1734ffaa4be7df63u},
            {3, 1, 1, 4, 720, 11814, 462, 3698, 60, 116, 0x1.48277cp+1, 0x1.2129fp-4, 0x04aa51e54d7d0d8au,
             0x2a25aef51171cbf1u, 0xf8b83d950818a99bu, 0xfe0e6c773589ebd4u},
            {1, 3, 1, 4, 80, 3779, 1389, 11097, 183, 351, 0x1.b589fap-1, 0x1.818d4p-6, 0x7b739f8223b45eebu,
             0xb725cd94a966242eu, 0x281403198fec5e7bu, 0x1db1d7a723e82c33u},
            {3, 1, 1, 8, 720, 6897, 258, 2059, 35, 66, 0x1.ff1236p+0, 0x1.dd49cp-7, 0xc47ed2865d0b7da3u,
             0xc4403455b863a841u, 0xceb220049f1eebd4u, 0x2e1b45e19cbf31c7u},
            {1, 3, 1, 8, 80, 2140, 777, 6180, 108, 201, 0x1.54b6cep-1, 0x1.3e312ap-8, 0xfada593fb03d5b63u,
             0xb73d6f06bcd398d6u, 0x250cc34172df5e30u, 0x28c93325c5813755u},
            {3, 1, 2, 1, 720, 54684, 2240, 17988, 308, 620, 0x1.290cfep+2, 0x1.7865d2p+2, 0x84e48825071845c2u,
             0x92a4dbfdf93a6111u, 0x9761fa1a8a5535bau, 0x58a4b12806b15f84u},
            {1, 3, 2, 1, 80, 18069, 6723, 53967, 927, 1863, 0x1.8c1152p+0, 0x1.f5dd16p+0, 0xcef44ceeeead0a9fu,
             0xbffa205e49c2813du, 0xc56b7677c4760203u, 0x294f4c838a58fe1bu},
            {3, 1, 2, 2, 720, 14502, 574, 4594, 81, 159, 0x1.8cfe64p+1, 0x1.caaba6p-2, 0x74094d6f4704ff8au,
             0x3ba46cd07eb5a17eu, 0xf366fc95667b132fu, 0xdd98e1b93960eea3u},
            {1, 3, 2, 2, 80, 4675, 1725, 13785, 246, 480, 0x1.08a998p+0, 0x1.31c7c4p-3, 0x136b72577fbba594u,
             0xfef7f53356e66493u, 0x6687d44f6e789ca5u, 0x2e03ee3250dbfa89u},
            {3, 1, 2, 4, 720, 13425, 530, 4235, 76, 147, 0x1.976902p+1, 0x1.9d94f8p-4, 0x9bdbe45adf412f4au,
             0xc02aceddfb07b215u, 0x42fc2792a8b3b145u, 0xdf5f5ed646e304f1u},
            {1, 3, 2, 4, 80, 4316, 1593, 12708, 231, 444, 0x1.0f9b58p+0, 0x1.13b8a6p-5, 0x1613a8a7c4c794dfu,
             0xe3f690cdef532737u, 0x87252c1ad60c0b5bu, 0xd9d2695838ae5122u},
            {3, 1, 2, 8, 720, 6900, 258, 2060, 35, 66, 0x1.fef6fp+0, 0x1.0a1fccp-6, 0x4e54a92d9f88c7c3u,
             0x8ad68dc125d95e85u, 0x2cdb67b4b69ecffau, 0xe66704bbb2033226u},
            {1, 3, 2, 8, 80, 2141, 777, 6183, 108, 201, 0x1.54a4ap-1, 0x1.62d51p-8, 0xe981f6722478fa56u,
             0xe385d4d8932a88deu, 0x820afc3c5c439b27u, 0x24f2be2a99e6ede5u},
            {3, 1, 3, 1, 720, 129942, 5360, 43074, 735, 1507, 0x1.d83418p+2, 0x1.91232ap+3, 0xe9068fa20a9426e4u,
             0x3b6ce52f9421ca49u, 0xd6fc4477c579bb17u, 0xc32c1edba83e326du},
            {1, 3, 3, 1, 80, 43155, 16083, 129225, 2208, 4524, 0x1.3acd64p+1, 0x1.0b6cc6p+2, 0x34bbceb1088494d9u,
             0x701466736bd1a746u, 0xc17c256b507f61cdu, 0xa0ff44ac3c034c0eu},
            {3, 1, 3, 2, 720, 32532, 1324, 10604, 189, 375, 0x1.5dd464p+2, 0x1.bf8e78p-1, 0x0aa30da1803b2a17u,
             0x4ec201fdaa3866f1u, 0x000ab32ec836e0a0u, 0xf098568b15d93e31u},
            {1, 3, 3, 2, 80, 10685, 3975, 31815, 570, 1128, 0x1.d27086p+0, 0x1.2a5efap-2, 0x35aa66396691ce73u,
             0xc2fa07dd15308617u, 0x9a73b53457942c18u, 0x6a11e50f508451deu},
            {3, 1, 3, 4, 720, 21096, 849, 6792, 120, 235, 0x1.196024p+2, 0x1.39e4f6p-3, 0xbe24e61dd4bec73au,
             0x83e33935c07f1723u, 0x0a2dbc05ca54b891u, 0xcf926cfaecf2faa6u},
            {1, 3, 3, 4, 80, 6873, 2550, 20379, 363, 708, 0x1.772adcp+0, 0x1.a2869cp-5, 0x5f8bc1f9bd1734ddu,
             0xea5a7c2e468736f5u, 0x1c2556560adc4d06u, 0x617fac0da9b88477u},
            {3, 1, 3, 8, 720, 13200, 520, 4160, 75, 145, 0x1.99bad8p+1, 0x1.bfcd5p-6, 0xaabc72a0ac195830u,
             0x89234662eb0a6368u, 0x09c835437e9cb55cu, 0x79b589f40f5d231au},
            {1, 3, 3, 8, 80, 4241, 1563, 12483, 228, 438, 0x1.11273ap+0, 0x1.2a88ep-7, 0x96eca22a7d5c139du,
             0x133cd56904c810f3u, 0x5e699f58cab2748eu, 0xe78be1f24e5c66e3u},
        };

        /// The near-linear stage, in the same order.
        constexpr row near_linear_rows[32] = {
            {3, 1, 0, 1, 720, 18759, 754, 6013, 221, 429, 0x1.ep+3, 0x1.7ec206p-5, 0xed44e0172439d301u,
             0x1a50743ccfe66e26u, 0x879a16ebbdeaf7afu, 0x4d9aabf12c134c34u},
            {1, 3, 0, 1, 80, 6094, 2265, 18042, 666, 1290, 0x1.4p+2, 0x1.fe5808p-7, 0x823f5ebcfc74851fu,
             0xf249d4f3e4b31a79u, 0x6dd317e3acd54a91u, 0x99e2c4e6c988d803u},
            {3, 1, 0, 2, 720, 10215, 396, 3165, 102, 198, 0x1.8p+2, 0x1.1ac89cp-6, 0x127cf969231f3150u,
             0x296e4f918ffe55f7u, 0x4f51afd8e9bcad1au, 0xa5609968456b4521u},
            {1, 3, 0, 2, 80, 3246, 1191, 9498, 309, 597, 0x1p+1, 0x1.790b7ap-8, 0x16671bd2c4e7ab67u,
             0xb29f735568124934u, 0x74f107b36d6c9780u, 0x9e3b8eb66dd8c1fdu},
            {3, 1, 0, 4, 720, 6972, 262, 2084, 70, 134, 0x1.8p+2, 0x1.870932p-6, 0xd6a448834b00b604u,
             0x3afaffb49970896au, 0x79e58d90b6f5f519u, 0xbac507436dcada11u},
            {1, 3, 0, 4, 80, 2165, 789, 6255, 213, 405, 0x1p+1, 0x1.04b0ccp-7, 0xc7c38e8f28f2a8b4u, 0x244dfd62ad514fe2u,
             0x103fc1450ecc72f7u, 0x3cf5569613ce5284u},
            {3, 1, 0, 8, 720, 6891, 258, 2057, 69, 131, 0x1.8p+1, 0x1.1aa75cp-7, 0x5e1858fee8e27c2bu,
             0xf229984fae4ea11fu, 0x156c5fbac7c12cf0u, 0xda7231bea7890811u},
            {1, 3, 0, 8, 80, 2138, 777, 6174, 210, 396, 0x1p+0, 0x1.78df26p-9, 0x6548d592c42cdf8fu, 0xc7d76f00e3e452fau,
             0x60593621ea99a5abu, 0x2a767aee90a6224eu},
            {3, 1, 1, 1, 720, 26172, 1062, 8484, 344, 668, 0x1.2p+4, 0x1.0bf4d4p-4, 0x741ffde448c659d4u,
             0x4879b15b6cffe8e6u, 0x0d55738126bc65c0u, 0xf424fcb43cdeadd9u},
            {1, 3, 1, 1, 80, 8565, 3189, 25455, 1035, 2007, 0x1.8p+2, 0x1.654672p-6, 0xfa712e0e5837abdfu,
             0x170b4d45c24c4b44u, 0x116a4ed3af76cad6u, 0x8efe352b7557d5a1u},
            {3, 1, 1, 2, 720, 10413, 404, 3231, 104, 202, 0x1.8p+2, 0x1.d3840cp-6, 0xd01a142b392fde6au,
             0x803803c8cee24f7au, 0x0f79a7ad9b916b82u, 0xf573ba40fcf99a61u},
            {1, 3, 1, 2, 80, 3312, 1215, 9696, 315, 609, 0x1p+1, 0x1.37ad5ep-7, 0xf0b76f51c470cc5du,
             0xff264fde985de15du, 0x36c5f1a133636f9bu, 0x410d26927cfa8089u},
            {3, 1, 1, 4, 720, 9756, 377, 3012, 98, 190, 0x1.8p+2, 0x1.a395ccp-10, 0x67c77c909708f2b1u,
             0xd14dfc63c0f5bd7cu, 0x0dd45d6e0fbcf6e2u, 0x69a004989ec99b23u},
            {1, 3, 1, 4, 80, 3093, 1134, 9039, 297, 573, 0x1p+1, 0x1.17b934p-11, 0xa34e67d9be01733au,
             0xbc511b54e2c31263u, 0xf1c7fb5ab62a1b2au, 0x34a93952a3308ff3u},
            {3, 1, 1, 8, 720, 6897, 258, 2059, 69, 131, 0x1.8p+1, 0x1.6662bep-7, 0x2888c68dc75c7cdfu,
             0x5c3930542db03e65u, 0x65d051501082976cu, 0xe063562057471013u},
            {1, 3, 1, 8, 80, 2140, 777, 6180, 210, 396, 0x1p+0, 0x1.ddd8fep-9, 0xce1a7d4567d38d8fu, 0xac056483d590650cu,
             0x26ec2c2309580166u, 0xc463c55b09c516f8u},
            {3, 1, 2, 1, 720, 30930, 1261, 10070, 446, 868, 0x1.8p+4, 0x1.0c03b8p-4, 0x9ff86d7ab4c481dau,
             0x179bde55ab577f8au, 0x429d1df9e98dab82u, 0x2d24e35e4bceae57u},
            {1, 3, 2, 1, 80, 10151, 3786, 30213, 1341, 2607, 0x1p+3, 0x1.655a4ap-6, 0xf7cbbff481aff615u,
             0x620199915230b80eu, 0xb644d89850cc06c9u, 0x1d26a87037ec66f4u},
            {3, 1, 2, 2, 720, 10530, 411, 3270, 107, 205, 0x1.2p+3, 0x1.79469cp-6, 0x2fb3945a0c7a3cc6u,
             0x875d4388208ab38cu, 0xf5923c25a3056c48u, 0xb8a9fd039012eb14u},
            {1, 3, 2, 2, 80, 3351, 1236, 9813, 324, 618, 0x1.8p+1, 0x1.f708dp-8, 0x52ccd60e546ee13au,
             0x5a31e4e3ed2b3ef5u, 0x71294af7056eb2acu, 0x92919d7022f5084cu},
            {3, 1, 2, 4, 720, 9777, 378, 3019, 98, 190, 0x1.8p+2, 0x1.05751ep-9, 0xf8c81611ae153eadu,
             0xaa9ef1b5d2e5a0b5u, 0x2e73729ab135a2c0u, 0x6b583a18596171adu},
            {1, 3, 2, 4, 80, 3100, 1137, 9060, 297, 573, 0x1p+1, 0x1.5c9c28p-11, 0x167319254bcba6a6u,
             0x85412b2493cd8399u, 0xaf9f2d5a2b7367b8u, 0x35f5a44b287ac4fbu},
            {3, 1, 2, 8, 720, 6900, 258, 2060, 69, 131, 0x1.8p+1, 0x1.8fb578p-7, 0xa8731ab2577cf6a0u,
             0xf104ae969c2e9ecfu, 0x46eca08044890d3du, 0xe3d67604e07fa044u},
            {1, 3, 2, 8, 80, 2141, 777, 6183, 210, 396, 0x1p+0, 0x1.0a78fap-8, 0x23d771498d3dd87bu, 0x29496fccc099e23cu,
             0xa0d9cedc16bf9ebfu, 0x7bf24c10cfd58ab9u},
            {3, 1, 3, 1, 720, 54582, 2255, 17954, 1083, 2119, 0x1.c8p+5, 0x1.1f3704p-10, 0x6fcf78f25bf33482u,
             0x553cca277bd5bf87u, 0x87b85089738dceb6u, 0xb019242f7cb0b44fu},
            {1, 3, 3, 1, 80, 18035, 6768, 53865, 3252, 6360, 0x1.3p+4, 0x1.7ef406p-12, 0x73994ef1dff005bcu,
             0x8cfc65984258fe78u, 0x2de4fdb6ce04c5a6u, 0x8d47af6878686cf4u},
            {3, 1, 3, 2, 720, 16629, 666, 5303, 221, 425, 0x1.ep+3, 0x1.30a258p-13, 0xb009d23118277c74u,
             0x61b44d615b96edcdu, 0x1cd98411cc349316u, 0x42fe27b11649afc3u},
            {1, 3, 3, 2, 80, 5384, 2001, 15912, 666, 1278, 0x1.4p+2, 0x1.962dccp-15, 0x4b67bc801a2de18cu,
             0x064fe8bff5a8f89cu, 0x374e44a43b93f627u, 0x1d5da41a6317d4c4u},
            {3, 1, 3, 4, 720, 11925, 469, 3735, 141, 273, 0x1.2p+3, 0x1.88b352p-14, 0x7453c5de8e177146u,
             0x4170630b11d2cd48u, 0xc8b220b3b0728a64u, 0xc14b2e9635f8743fu},
            {1, 3, 3, 4, 80, 3816, 1410, 11208, 426, 822, 0x1.8p+1, 0x1.05cce2p-15, 0x05a75e75e69e6367u,
             0xca27df7cd00e31cfu, 0x085b3d4a9e170c51u, 0x6778c0752390664cu},
            {3, 1, 3, 8, 720, 9621, 371, 2967, 96, 186, 0x1.8p+2, 0x1.38708cp-13, 0xf4ffaec4c7184154u,
             0x14c7c141f061d87eu, 0xd7e10075fa950023u, 0x86d99432b23d9bc1u},
            {1, 3, 3, 8, 80, 3048, 1116, 8904, 291, 561, 0x1p+1, 0x1.a0961p-15, 0xe68b2b9d69758f9eu,
             0xbf80fa8919fb3199u, 0x19be13a2b0587c12u, 0xfa011bff8d8e13fdu},
        };

    } // namespace iir_thirdband_fingerprints

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_IIR_THIRDBAND_FINGERPRINTS_H

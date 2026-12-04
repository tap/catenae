/// @file iir_chain_fingerprints.h
/// @brief The recursive cascades by 4, 8 and 16, their pins
/// (tests/test_iir_chain_reference.h).
//
// Copyright 2026 Timothy Place
//
// First recorded from SampleRateTap at 4496888 with DspTap at 4b30a02, by a generator built out of
// tree (GCC 13, glibc 2.39, x86-64, contraction off, flush-to-zero on), and from those commits
// again, identical, on 2026-12-03. catenae's own since (docs/contracts/conventions.md, "Pins"):
// a row moves only in a change that means to move the numbers. Each row is iir_down_by or
// iir_up_by in one variant at a profile, each stage relaxed to its divisor, run from rest over
// 480 frames of the reference input in one call of process(), then flushed a stage at a time
// (each stage its window in turn): FNV-1a-64 of what both wrote in double, Q15 and Q31, and the
// nominal latency as recorded.

#ifndef CATENAE_TESTS_SUPPORT_IIR_CHAIN_FINGERPRINTS_H
#define CATENAE_TESTS_SUPPORT_IIR_CHAIN_FINGERPRINTS_H

#include <cstddef>
#include <cstdint>

namespace catenae_test {

    namespace iir_chain_fingerprints {

        /// One cascade's pins.
        struct row {
            int           phase;              ///< 0 nonlinear, 1 near-linear
            int           up;                 ///< 1 up by the factor, 0 down
            std::size_t   factor;             ///< 4, 8 or 16
            std::size_t   profile;            ///< 0 super_economy, 1 economy, 2 balanced, 3 transparent
            std::size_t   frames_f64;         ///< process() and flush() wrote in double
            std::size_t   frames_f64_gradual; ///< with flush-to-zero off: the same frames
            std::size_t   frames_q15;         ///< in Q15
            std::size_t   frames_q31;         ///< in Q31
            double        nominal;            ///< nominal_latency_output_frames()
            double        deviation;          ///< latency_deviation_output_frames()
            std::uint64_t f64;                ///< FNV-1a-64 of its double output, the flush's included
            std::uint64_t f64_gradual;        ///< the same with flush-to-zero off, IEEE's gradual underflow
            std::uint64_t q15;                ///< of its Q15 output
            std::uint64_t q31;                ///< of its Q31 output
        };

        /// Each variant, each profile, down by 4, 8, 16 then up.
        constexpr row rows[48] = {
            {0, 0, 4, 0, 7181, 7181, 250, 370, 0x1.a9352bbf40c1bp+0, 0x1.c3f552d13d21cp-1, 0x43b128c3ea5968beu,
             0x99d877a7b8189f05u, 0x1dfa5a395a603e76u, 0x8b69390a36db4b75u},
            {0, 0, 8, 0, 7687, 7687, 200, 328, 0x1.dcac8e495377cp+0, 0x1.c6775056293bbp-1, 0x25cc219bd7bfc5e3u,
             0x9abf035b496183bbu, 0x83196615b1d0a2b0u, 0xb138c3bf7e5c4942u},
            {0, 0, 16, 0, 7819, 7819, 173, 304, 0x1.eca5f50c4b0dap+0, 0x1.c6ac45ed0aa3ap-1, 0xc1dc37b408ce3725u,
             0x0fb75375dea77e4fu, 0xb97fbfc301e75b91u, 0xd4b3ba4f14c91669u},
            {0, 1, 4, 0, 30158, 30158, 2432, 2912, 0x1.a9352bbf40c1bp+2, 0x1.c3f552d13d21cp+1, 0x20356b4040ef1e90u,
             0x3cb5bba112528d5au, 0x6c8bbc0a29223df0u, 0x7528afae6ef7fac3u},
            {0, 1, 8, 0, 64836, 64836, 4940, 5968, 0x1.dcac8e495377cp+3, 0x1.c6775056293bcp+2, 0xd39b12685ad851cfu,
             0xa756eb04a91183c9u, 0x403a99ba6b20ea87u, 0xe47a8e7800a08426u},
            {0, 1, 16, 0, 132266, 132266, 9926, 12020, 0x1.eca5f50c4b0dap+4, 0x1.c6ac45ed0aa3bp+3, 0x11e1e54e1d22a381u,
             0x22ba161fe91d59f6u, 0x44c0892c2992f658u, 0xc1f08de011b97736u},
            {0, 0, 4, 1, 8210, 8210, 266, 404, 0x1.9753fbe584586p+0, 0x1.55c17e4614f4ap+0, 0x09a211381c99053cu,
             0x3a545cd1f46dc456u, 0x7c3739d173c8d5e1u, 0xcdcbb5cb8fb6b295u},
            {0, 0, 8, 1, 8718, 8718, 216, 363, 0x1.cab5de128e39ap+0, 0x1.575a39ab1627ep+0, 0xa74dd1a387c882bcu,
             0x6425578570c0b862u, 0xd0323a2e4c1b6d4cu, 0xca1194e0bab323aeu},
            {0, 0, 16, 1, 8850, 8850, 189, 338, 0x1.daad828045b25p+0, 0x1.577bcb05ce32p+0, 0x6a231a7c562c0008u,
             0x31490dfada78948du, 0x60c9091798e0eb04u, 0xe2592e9f8f5b1d37u},
            {0, 1, 4, 1, 34272, 34272, 2496, 3050, 0x1.9753fbe584586p+2, 0x1.55c17e4614f4ap+2, 0x5757612de1b3e35au,
             0x61fa3946dddefff5u, 0xd397e241a3f8777du, 0x1e6d11a54f7de545u},
            {0, 1, 8, 1, 73084, 73084, 5068, 6244, 0x1.cab5de128e39ap+3, 0x1.575a39ab1627ep+3, 0x320ac87ead8babe5u,
             0x82d31eb4f88aa0b9u, 0x21fff4f033c5c149u, 0x4598f25297dba732u},
            {0, 1, 16, 1, 148766, 148766, 10182, 12572, 0x1.daad828045b26p+4, 0x1.577bcb05ce32p+4, 0xd21556ab427d71b9u,
             0x42856c5bd0cefd57u, 0x4df4ba0be24dfb46u, 0x36844944442757bbu},
            {0, 0, 4, 2, 9001, 9001, 278, 429, 0x1.8bf0a52310cd6p+0, 0x1.acd9e53268832p+0, 0x275b50d79bb9f716u,
             0x24dce0934aaf3e4du, 0x076262427fc34c83u, 0x405a0283b81a76cbu},
            {0, 0, 8, 2, 9510, 9510, 228, 387, 0x1.bf46c327b5a46p+0, 0x1.aea2d17e4a09bp+0, 0x549e60f7e5044aacu,
             0xf064b72662d0f572u, 0xcafdd4c873419a48u, 0x1c0a4b23cce35d49u},
            {0, 0, 16, 2, 9643, 9643, 201, 363, 0x1.cf3d7242cfbd6p+0, 0x1.aec840a978fe6p+0, 0x9d4c88ab050b3f5cu,
             0x73d6abd5436b6c17u, 0x9a3d47b95d182befu, 0x8a6d388e41908cf8u},
            {0, 1, 4, 2, 37436, 37436, 2546, 3148, 0x1.8bf0a52310cd6p+2, 0x1.acd9e53268832p+2, 0x46601d4aafb223aau,
             0xcfe6727ba180fce8u, 0xf729fd7c05da05bfu, 0x6a55a947362f3169u},
            {0, 1, 8, 2, 79424, 79424, 5168, 6442, 0x1.bf46c327b5a45p+3, 0x1.aea2d17e4a09ap+3, 0x0d9747d22fd9223du,
             0xa56080f22bd4aa26u, 0x7a8d60beb62a14ecu, 0xc963fe99c18282d5u},
            {0, 1, 16, 2, 161448, 161448, 10382, 12968, 0x1.cf3d7242cfbd5p+4, 0x1.aec840a978fe5p+4, 0xce498a05e314eabau,
             0x57ffd61dbf3342e3u, 0x601c4a9420ae4c45u, 0x978792c709d7c76eu},
            {0, 0, 4, 3, 19158, 19158, 493, 863, 0x1.630c85bd16a15p+1, 0x1.ff9c85318338fp+1, 0x69c29832630263c2u,
             0x720170011f748eb5u, 0xa604af8d7c8d3920u, 0x1dce9d01125ab2c9u},
            {0, 0, 8, 3, 19904, 19904, 449, 832, 0x1.86aab6fd1bce6p+1, 0x1.007b61f3c7e7p+2, 0xddc91d357f05f39cu,
             0xa08ba4a203ee3823u, 0xc45cff4b6ed430b6u, 0x529b86a5218d8ea3u},
            {0, 0, 16, 3, 20154, 20154, 424, 811, 0x1.9394bea28160bp+1, 0x1.008ad799a000dp+2, 0x6e80a4d19ec9450fu,
             0xefd14b8215f10fccu, 0xd06c2b29b450e7a7u, 0xcfbd404892ba7db8u},
            {0, 1, 4, 3, 78064, 78064, 3406, 4884, 0x1.630c85bd16a15p+3, 0x1.ff9c85318338fp+3, 0xbddee72c1d656ceeu,
             0xb88ba33587680610u, 0xb7621ccbb8893407u, 0x5658805b1e409387u},
            {0, 1, 8, 3, 162574, 162574, 6934, 10002, 0x1.86aab6fd1bce6p+4, 0x1.007b61f3c7e71p+5, 0x0355603a064feba4u,
             0x304593e15c1baf7eu, 0x30838aca80df26d7u, 0x4fd9b44cd612d5f5u},
            {0, 1, 16, 3, 329622, 329622, 13944, 20146, 0x1.9394bea28160ap+5, 0x1.008ad799a000ep+6, 0xbea8fd00b619d08bu,
             0x2f75865ab156429cu, 0x8cc8adcc3d4ef2bbu, 0x2cc41fe4115e2212u},
            {1, 0, 4, 0, 5248, 5248, 356, 572, 0x1.8p+2, 0x1.4f1acb8d3cp-7, 0xca17479565efa1c5u, 0xcc3c46cd223e678bu,
             0xe5827da1b687350fu, 0x232e667acdc70105u},
            {1, 0, 8, 0, 5656, 5656, 312, 542, 0x1.ap+2, 0x1.515b8e0c369p-7, 0xc61497c00bd75462u, 0xaf1e948f9ce92940u,
             0x0b47224ff19fceebu, 0xba576cb6d1d35de4u},
            {1, 0, 16, 0, 5789, 5789, 288, 523, 0x1.a8p+2, 0x1.5b4c553d44c7p-7, 0xc0c90e7db4a4e443u,
             0x1344ed00ca3da32du, 0xfb9bb885f8c402d7u, 0xdceafb4d8e0de95du},
            {1, 1, 4, 0, 22426, 22426, 2856, 3720, 0x1.8p+4, 0x1.4f1acb8d3cp-5, 0x96f77883efd78075u,
             0xe7de2ccc7cb65d00u, 0x87cfd41020faf76du, 0x1620668f20c8aa48u},
            {1, 1, 8, 0, 48592, 48592, 5840, 7680, 0x1.ap+5, 0x1.515b8e0c369p-4, 0x6478521960a487adu,
             0x202ad79634d860dbu, 0x29bc2e74a7e9eba8u, 0xaf23b3cc2e2a2763u},
            {1, 1, 16, 0, 99780, 99780, 11770, 15530, 0x1.a8p+6, 0x1.5b4c553d44c7p-3, 0xa423944f86e577e5u,
             0x97e381942a180d20u, 0x481e1c07b0f77559u, 0x76c6befd00f3e442u},
            {1, 0, 4, 1, 6986, 6986, 481, 814, 0x1.1p+3, 0x1.2eb5d41e5f5p-7, 0xe6ce27e3d7fe8e60u, 0xa7c3b48b75a26276u,
             0x59806569d77f3407u, 0x7dd638d4ff66124cu},
            {1, 0, 8, 1, 7396, 7396, 438, 785, 0x1.2p+3, 0x1.32588d63b7ecp-7, 0xcdce5be47cfd05cdu, 0x101878a252c42bf6u,
             0x14b1149c46805f04u, 0x0903b88bcbfa741bu},
            {1, 0, 16, 1, 7529, 7529, 413, 765, 0x1.24p+3, 0x1.3ef37191e6dfp-7, 0x3b7de127b7d4c1eau,
             0x436befc5f87a248eu, 0xa43b7de036b3bd03u, 0xb94f7dbbc67a6b50u},
            {1, 1, 4, 1, 29378, 29378, 3358, 4690, 0x1.1p+5, 0x1.2eb5d41e5f5p-5, 0x52dbbfc96f1a3149u,
             0x225ee6b2697a750bu, 0x62c9a338463d028bu, 0xa2963beffcb5db6fu},
            {1, 1, 8, 1, 62512, 62512, 6844, 9620, 0x1.2p+6, 0x1.32588d63b7ecp-4, 0x4d04f54737159910u,
             0xe59910c997131122u, 0x732adf1646fd88c7u, 0x65ef96e8a89ca8c1u},
            {1, 1, 16, 1, 127624, 127624, 13778, 19410, 0x1.24p+7, 0x1.3ef37191e6dfp-3, 0x3e0bb33516b2e622u,
             0xf60e9e2c4569b6aau, 0x8caf60c408043f35u, 0x8c8ab0695b28249au},
            {1, 0, 4, 2, 7956, 7956, 530, 914, 0x1.3p+3, 0x1.ce082f4cf278p-7, 0x4863d8554531e117u, 0x3f67a16aec8b6ae6u,
             0xcce92a8c42e916c9u, 0x0971ce738516e825u},
            {1, 0, 8, 2, 8367, 8367, 487, 885, 0x1.4p+3, 0x1.d29050323a0cp-7, 0xbd684bc1cfc0fe03u, 0x99c73f3812801c71u,
             0x561d967877dae988u, 0xa0bbbe7ca9808627u},
            {1, 0, 16, 2, 8500, 8500, 462, 865, 0x1.44p+3, 0x1.e09f7350abecp-7, 0xb4b7f2ba497e2392u,
             0x803b61cffdabd22du, 0x98f76a90fe0bc060u, 0xc424bf33e992a143u},
            {1, 1, 4, 2, 33258, 33258, 3554, 5090, 0x1.3p+5, 0x1.ce082f4cf278p-5, 0xf7b9f716c502894cu,
             0x0aea26d7fb8f58fdu, 0x253e979221c4ffd2u, 0x0c27c590edd369a4u},
            {1, 1, 8, 2, 70282, 70282, 7236, 10420, 0x1.4p+6, 0x1.d29050323a0cp-4, 0x524ff4c8fd99f9ebu,
             0x599eab2915845061u, 0x3eb8ebc952135955u, 0x708ce85465132cb7u},
            {1, 1, 16, 2, 143166, 143166, 14562, 21010, 0x1.44p+7, 0x1.e09f7350abecp-3, 0xc3e275b26ea6ad41u,
             0x9e296849e4f13091u, 0x085bcc6efe4c1959u, 0x98f3936a9a94a50eu},
            {1, 0, 4, 3, 13084, 13084, 1183, 2189, 0x1.58p+4, 0x1.03a23dd7cep-12, 0x1e7968fb25053581u,
             0xa86ec0d6feba3b54u, 0xeb621e2838a7fcbeu, 0xb9871dded658893bu},
            {1, 0, 8, 3, 13604, 13604, 1149, 2177, 0x1.64p+4, 0x1.0a55206ebe8p-12, 0x650a076b6d89a028u,
             0x8f93cca9e7a9d348u, 0x1b0384f5f0c5be84u, 0x21293f7c0bde61c0u},
            {1, 0, 16, 3, 13806, 13806, 1127, 2162, 0x1.68p+4, 0x1.0fbdd438094p-12, 0xfb73f2a06eb81d5du,
             0x9c6fdd5825360f86u, 0x67bc221bd37d0bcau, 0x73f3fa5b4b0d1bf2u},
            {1, 1, 4, 3, 53768, 53768, 6166, 10190, 0x1.58p+6, 0x1.03a23dd7cep-10, 0xc9664efb186420a3u,
             0xfd49d449dc94edddu, 0x2f516d3a20ab2ad1u, 0x0c65963e23c221c4u},
            {1, 1, 8, 3, 112178, 112178, 12534, 20758, 0x1.64p+7, 0x1.0a55206ebe8p-9, 0x4e17fd2a2f264d45u,
             0x690f5fae50a0eb9fu, 0x684b20b705326179u, 0x596392243e290335u},
            {1, 1, 16, 3, 228058, 228058, 25192, 41752, 0x1.68p+8, 0x1.0fbdd438094p-8, 0x39b7feadafa987b3u,
             0xa50cfc17222d7bc6u, 0xf9813d807f5a4208u, 0xfeb51a70e0e32198u},
        };

    } // namespace iir_chain_fingerprints

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_IIR_CHAIN_FINGERPRINTS_H

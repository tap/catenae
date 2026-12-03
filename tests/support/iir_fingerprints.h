/// @file iir_fingerprints.h
/// @brief The recursive stages by 2, their pins (tests/test_iir_reference.h).
//
// Copyright 2026 Timothy Place
//
// First recorded from SampleRateTap at 4496888 with DspTap at 4b30a02, by a generator built out of
// tree (GCC 13, glibc 2.39, x86-64, contraction off, flush-to-zero on), and from those commits
// again, identical, on 2026-12-03. catenae's own since (docs/contracts/conventions.md, "Pins"):
// a row moves only in a change that means to move the numbers. Each row is a recursive
// stage by 2 in one variant at a profile relaxed to a design divisor, run from rest over the
// battery's reference input in one call of process(), then flushed: FNV-1a-64 of what both wrote
// in double, Q15 and Q31, one sample word per step, and its latency and tail as recorded.

#ifndef CATENAE_TESTS_SUPPORT_IIR_FINGERPRINTS_H
#define CATENAE_TESTS_SUPPORT_IIR_FINGERPRINTS_H

#include <cstddef>
#include <cstdint>

namespace catenae_test {

    namespace iir_fingerprints {

        /// One stage's pins.
        struct row {
            int           phase;       ///< 0 nonlinear, 1 near-linear
            std::uint32_t up;          ///< L
            std::uint32_t down;        ///< M
            std::size_t   profile;     ///< 0 super_economy, 1 economy, 2 balanced, 3 transparent
            std::size_t   divisor;     ///< the design divisor
            std::size_t   processed;   ///< the frames process() wrote
            std::size_t   frames;      ///< with the flush's, in double
            std::size_t   window_f32;  ///< window_frames() in float
            std::size_t   window_f64;  ///< in double
            std::size_t   window_q15;  ///< in Q15
            std::size_t   window_q31;  ///< in Q31
            double        nominal;     ///< nominal_latency_output_frames()
            double        deviation;   ///< latency_deviation_output_frames()
            std::uint64_t f64;         ///< FNV-1a-64 of its double output, the flush's included
            std::uint64_t f64_gradual; ///< the same with flush-to-zero off, IEEE's gradual underflow
            std::uint64_t q15;         ///< of its Q15 output
            std::uint64_t q31;         ///< of its Q31 output
        };

        /// Each variant, each profile, each divisor, up then down.
        constexpr row rows[64] = {
            {0, 2, 1, 0, 1, 480, 12214, 732, 5867, 108, 210, 0x1.443f6e22cba96p+1, 0x1.ae6994a8d5dacp+0,
             0xff5d6b4b571baf68u, 0xb646a24b7814a74du, 0xccfb0d1cf4b694cau, 0x0368c035eaefecd5u},
            {0, 1, 2, 0, 1, 120, 5988, 1466, 11736, 218, 422, 0x1.443f6e22cba96p+0, 0x1.ae6994a8d5dacp-1,
             0x504a2ba1444f5172u, 0x762cdf96cdaa9fccu, 0x29a6db5deb6594abu, 0x8909c04cc7bd0ebcu},
            {0, 2, 1, 0, 2, 480, 5250, 298, 2385, 40, 76, 0x1.93d6f671d4613p+0, 0x1.58bbe286746f8p-3,
             0x39d08d95dd8d2648u, 0xee965042ae7cee32u, 0x8fa80d479db91b19u, 0x63230f6468a53705u},
            {0, 1, 2, 0, 2, 120, 2506, 598, 4772, 82, 154, 0x1.93d6f671d4613p-1, 0x1.58bbe286746f8p-4,
             0xe4848a8bde3bd7eeu, 0x692d7b4df3e80f87u, 0x25e3df3dbe0403bbu, 0xa4541aceabe941cdu},
            {0, 2, 1, 0, 4, 480, 5000, 283, 2260, 38, 72, 0x1.9bbb145095b08p+0, 0x1.40fec2760cfcp-5,
             0x511661cf6d554a21u, 0x49d0ed46817bc3d6u, 0x6a05b1dfdac624ccu, 0xf4c9d8dc437bb12fu},
            {0, 1, 2, 0, 4, 120, 2381, 568, 4522, 78, 146, 0x1.9bbb145095b08p-1, 0x1.40fec2760cfcp-6,
             0xf792bdab3ac8ff00u, 0xed3a6aa3f37ee427u, 0x58b416d2ee5e2775u, 0x6d5e1ddee436c0f8u},
            {0, 2, 1, 0, 8, 480, 3074, 162, 1297, 23, 42, 0x1.ff2cd85ef2bc6p-1, 0x1.a7acb70b3f5p-8, 0xeacf72e2351c470au,
             0xfb52ca85a7d4a93eu, 0xeea4208a8b81e6c6u, 0xdfe67c6aec9f8774u},
            {0, 1, 2, 0, 8, 120, 1418, 326, 2596, 48, 86, 0x1.ff2cd85ef2bc6p-2, 0x1.a7acb70b3f5p-9, 0x2e6cd10b818823a4u,
             0x5fd3b02e92e3b68du, 0x3def96b200f0fa6eu, 0xf324004bc25c0afcu},
            {0, 2, 1, 1, 1, 480, 14222, 857, 6871, 124, 244, 0x1.331bf8aa81bdep+1, 0x1.47bffcb662d68p+1,
             0x2e7762a465850774u, 0x756c63e58d2fd6c3u, 0x386169091817f16fu, 0x1a5d377df6a514cbu},
            {0, 1, 2, 1, 1, 120, 6992, 1716, 13744, 250, 490, 0x1.331bf8aa81bdep+0, 0x1.47bffcb662d68p+0,
             0xcc261c23bc8fa05au, 0x48f137c85498a0dfu, 0x6cf14afb3432ce49u, 0xa52816db7c62f7b9u},
            {0, 2, 1, 1, 2, 480, 5348, 304, 2434, 40, 77, 0x1.90e00cec0a6a1p+0, 0x1.c03031f643c3p-3,
             0xca0c9f95654bc3f8u, 0x465f10565282dc64u, 0x218a6a7ec7881e83u, 0x688894afef4901cau},
            {0, 1, 2, 1, 2, 120, 2555, 610, 4870, 82, 156, 0x1.90e00cec0a6a1p-1, 0x1.c03031f643c3p-4,
             0xeb610a4795d86d5du, 0xdd5d103f9793348au, 0x5cac2447316ca11eu, 0x7b96a105ffab3e0eu},
            {0, 2, 1, 1, 4, 480, 5020, 284, 2270, 38, 72, 0x1.9b0f11684f09dp+0, 0x1.98bb65013348p-5,
             0x4d36f12800e11989u, 0x58051754e1efc22cu, 0xcc384ebcc7f53ca3u, 0xc73918ba538ed1aau},
            {0, 1, 2, 1, 4, 120, 2391, 570, 4542, 78, 146, 0x1.9b0f11684f09dp-1, 0x1.98bb65013348p-6,
             0xb8c4d78791ce8feeu, 0xfe0df24ce5b689c7u, 0x0c556309ea4a93f8u, 0x79db3a013b336775u},
            {0, 2, 1, 1, 8, 480, 3078, 163, 1299, 23, 42, 0x1.fef48db6ef17p-1, 0x1.0c8ad5c051p-7, 0xfe846f5ecded174fu,
             0x0a278a6f62aba678u, 0x3b038ff074d805b5u, 0x8143211ec7a02b96u},
            {0, 1, 2, 1, 8, 120, 1420, 328, 2600, 48, 86, 0x1.fef48db6ef17p-2, 0x1.0c8ad5c051p-8, 0xeed50869dc631930u,
             0xdc4b7f69bb559879u, 0x4e724c9d46baecccu, 0x5fe6d4f8755e7df1u},
            {0, 2, 1, 2, 1, 480, 15776, 953, 7648, 136, 268, 0x1.28227409f454ep+1, 0x1.9d0281f2c8baep+1,
             0x1ddb0795b389a602u, 0x06ecf490028fccf5u, 0x205f2c1134099bdcu, 0x95e33feea1cb762bu},
            {0, 1, 2, 2, 1, 120, 7769, 1908, 15298, 274, 538, 0x1.28227409f454ep+0, 0x1.9d0281f2c8baep+0,
             0x013ca375cfdee75bu, 0x82edbb6c4a051100u, 0x1a538fbc8a19f624u, 0x5f6a0d39121bf771u},
            {0, 2, 1, 2, 2, 480, 5404, 308, 2462, 41, 78, 0x1.8f38c46471e22p+0, 0x1.faec67f3f909p-3,
             0xcc442b76a3440061u, 0x009da06ebef5b3c7u, 0x2d9996e9cd7fcbe4u, 0x223014688e9ad71bu},
            {0, 1, 2, 2, 2, 120, 2583, 618, 4926, 84, 158, 0x1.8f38c46471e22p-1, 0x1.faec67f3f909p-4,
             0xd2e3fe2fe8a9f072u, 0x5ecfbcbe5fcd30e9u, 0xe39e36941e9cf598u, 0x7004269ac395174cu},
            {0, 2, 1, 2, 4, 480, 5032, 285, 2276, 38, 73, 0x1.9ab0f02526b78p+0, 0x1.c8ec4be18684p-5,
             0x29bc908a7e4906bdu, 0x3e1e5b53a89dabacu, 0x4425e91551fa81c7u, 0x6663c20493b646c1u},
            {0, 1, 2, 2, 4, 120, 2397, 572, 4554, 78, 148, 0x1.9ab0f02526b78p-1, 0x1.c8ec4be18684p-6,
             0xd881d8c8d459e55bu, 0x0fe9a896c03f4aebu, 0x62cd35acfc58759fu, 0xa0f017055863ccabu},
            {0, 2, 1, 2, 8, 480, 3080, 163, 1300, 23, 42, 0x1.fed5e36343206p-1, 0x1.2b795977a578p-7,
             0xb7a592e1b3e2c3a6u, 0x4b432d133d99ccb2u, 0xdd2a9af1ef6f9849u, 0x97430b56fd857781u},
            {0, 1, 2, 2, 8, 120, 1421, 328, 2602, 48, 86, 0x1.fed5e36343206p-2, 0x1.2b795977a578p-8,
             0xa2abe707e3206195u, 0xdc5278a8c83fd139u, 0xfa21b60e827ae204u, 0x961ad06f04df926eu},
            {0, 2, 1, 3, 1, 480, 34000, 2088, 16760, 329, 658, 0x1.0a8d7fc5cbbadp+2, 0x1.f02d364ea8b35p+2,
             0x2e031e4224a74fb9u, 0x7b8caf76df03d2e5u, 0x764bbb12d0b2bfc4u, 0x9f86ea815656de01u},
            {0, 1, 2, 3, 1, 120, 16881, 4178, 33522, 660, 1318, 0x1.0a8d7fc5cbbadp+1, 0x1.f02d364ea8b35p+1,
             0x5da0895d36eb0b13u, 0x133998f35f5ec427u, 0x2cf6d0ca86cf7f81u, 0x6d8caa33ab999f94u},
            {0, 2, 1, 3, 2, 480, 9584, 569, 4552, 85, 166, 0x1.61fc17dd2b9ap+1, 0x1.ede9dc5b50b38p-2,
             0xdab44dfcbca456dcu, 0x08a5fa9bdc001a84u, 0x2bbe7af8015c8d95u, 0x4c27d04aac2450deu},
            {0, 1, 2, 3, 2, 120, 4673, 1140, 9106, 172, 334, 0x1.61fc17dd2b9ap+0, 0x1.ede9dc5b50b38p-3,
             0x0515b93bb067ec31u, 0x4c3621d89b40a731u, 0xa502e1609a8889b5u, 0x93707c1e30068ac8u},
            {0, 2, 1, 3, 4, 480, 6926, 403, 3223, 61, 117, 0x1.1cf18a002968cp+1, 0x1.5a3eb60c9524p-4,
             0x5603e3c7993ce3fcu, 0x0dc67fa6b0329cb5u, 0xf4a51d3bc871f42cu, 0x676711426dc53512u},
            {0, 1, 2, 3, 4, 120, 3344, 808, 6448, 124, 236, 0x1.1cf18a002968cp+0, 0x1.5a3eb60c9524p-5,
             0x92e0647ee3ff2c6eu, 0x8d86d118b23ba50cu, 0x9531cece01c7a2bau, 0x0d104cac718ed4fcu},
            {0, 2, 1, 3, 8, 480, 4954, 280, 2237, 38, 71, 0x1.9d40f4acb2486p+0, 0x1.eeb4bb033958p-7,
             0x3f5cc6c5943f5ad7u, 0xcfd0fcf4fe035d37u, 0xb061f4e9c24e0f8fu, 0x9824d4dfa6619e21u},
            {0, 1, 2, 3, 8, 120, 2358, 562, 4476, 78, 144, 0x1.9d40f4acb2486p-1, 0x1.eeb4bb033958p-8,
             0x79944e384b8f6ed5u, 0x75a76fe80e42bf7bu, 0x48b5e28a14fad3d4u, 0xe010cac264c9a87au},
            {1, 2, 1, 0, 1, 480, 8762, 521, 4141, 201, 387, 0x1.4p+3, 0x1.006d51f75e2p-6, 0x3ef581c245654569u,
             0x9cccf78af7c65f76u, 0x6f7c3c93a8374be8u, 0x8a4b558d27a5ed69u},
            {1, 1, 2, 0, 1, 120, 4262, 1044, 8284, 404, 776, 0x1.4p+2, 0x1.006d51f75e2p-7, 0xaab5ce35814b7c93u,
             0x26a26d49d491be35u, 0xc013a16adbbb95e5u, 0x5d358b62623a103au},
            {1, 2, 1, 0, 2, 480, 4422, 248, 1971, 66, 126, 0x1p+2, 0x1.3ab5e657778p-7, 0x41649d19ac4212e1u,
             0xcf22ef40b7eb6100u, 0x1ba9fb95d7259be2u, 0xc8e77c52d97d8956u},
            {1, 1, 2, 0, 2, 120, 2092, 498, 3944, 134, 254, 0x1p+1, 0x1.3ab5e657778p-8, 0x0c9099107b8be81du,
             0x68e17352c19e192cu, 0xfc64b99c9c5b7059u, 0x2246de2a74cac2b9u},
            {1, 2, 1, 0, 4, 480, 4220, 235, 1870, 64, 120, 0x1p+2, 0x1.20613f7d48p-11, 0x203943c1520e3005u,
             0x52452e0281a01721u, 0x425c4f6ec29d30d3u, 0x8b343d204d4e599au},
            {1, 1, 2, 0, 4, 120, 1991, 472, 3742, 130, 242, 0x1p+1, 0x1.20613f7d48p-12, 0x8e325c59cc922d11u,
             0x48c0833b09284a31u, 0xa1f94849d53e4102u, 0xda4c9712614c2c45u},
            {1, 2, 1, 0, 8, 480, 3076, 163, 1298, 45, 85, 0x1p+1, 0x1.3e18e621c6ep-8, 0xbf3ae017fe7940c3u,
             0x88b397a678786f58u, 0x20d074668024612eu, 0x326c460eea3b9f8cu},
            {1, 1, 2, 0, 8, 120, 1419, 328, 2598, 92, 172, 0x1p+0, 0x1.3e18e621c6ep-9, 0x3a03b29f14da06dau,
             0x607eb61b86b346dcu, 0x7408a0b614f36402u, 0xb8aacce424bb7867u},
            {1, 2, 1, 1, 1, 480, 11736, 709, 5628, 307, 593, 0x1.cp+3, 0x1.1e92ad2dbe4p-6, 0x0cdae7576978680fu,
             0xad86348ba3f5a11bu, 0x2f448ba724e4c557u, 0x868617aa8a95627eu},
            {1, 1, 2, 1, 1, 120, 5749, 1420, 11258, 616, 1188, 0x1.cp+2, 0x1.1e92ad2dbe4p-7, 0x01ffedec815796a3u,
             0x550e913402978eeeu, 0x70a86b59688fd207u, 0x1ec6c00b64666a99u},
            {1, 2, 1, 1, 2, 480, 5426, 312, 2473, 105, 199, 0x1.8p+2, 0x1.02326f0a11p-9, 0x9a7bab3cfd9af907u,
             0xee8f80af9cdd480cu, 0xe76e7e7e70795d40u, 0x911187210baed335u},
            {1, 1, 2, 1, 2, 120, 2594, 626, 4948, 212, 400, 0x1.8p+1, 0x1.02326f0a11p-10, 0xb86d24d2c5445e33u,
             0x70f47931a3a2292bu, 0x79329858a29e5427u, 0xa9ba72e9823a1aabu},
            {1, 2, 1, 1, 4, 480, 4236, 236, 1878, 64, 120, 0x1p+2, 0x1.d15ca2ac4ep-11, 0x547a530f40686f5fu,
             0xf62de1a6cc29aec1u, 0x1bdc0fea7f66482cu, 0xee91c5827310ad25u},
            {1, 1, 2, 1, 4, 120, 1999, 474, 3758, 130, 242, 0x1p+1, 0x1.d15ca2ac4ep-12, 0x0afbb6c6cd4a5619u,
             0xc36b84c02b3a1504u, 0x244ddb09ac7ebef9u, 0x6d94c49154d2944bu},
            {1, 2, 1, 1, 8, 480, 3080, 164, 1300, 45, 85, 0x1p+1, 0x1.935c85c5de6p-8, 0x5e8b5d76d67c38fdu,
             0xa9807da98cb9ed90u, 0x9f5138dff29c5735u, 0xacbcee8b8d1a33c2u},
            {1, 1, 2, 1, 8, 120, 1421, 330, 2602, 92, 172, 0x1p+0, 0x1.935c85c5de6p-9, 0xda643daa3360aa53u,
             0xe0817e24ca53020cu, 0x50af03b07a26bf07u, 0x9d4f36c779daca50u},
            {1, 2, 1, 2, 1, 480, 13648, 828, 6584, 356, 692, 0x1p+4, 0x1.b7385f63fd4p-6, 0x6c2b8637632ab5a7u,
             0x7b930ac70c7828fdu, 0x0968226acea4223cu, 0xa1fb20d6853c83c4u},
            {1, 1, 2, 2, 1, 120, 6705, 1658, 13170, 714, 1386, 0x1p+3, 0x1.b7385f63fd4p-7, 0x248f067bfc7003a0u,
             0x5a6bbd426b1d7fbcu, 0x527e6206fad7c6b8u, 0x700b16d9df4e3f5fu},
            {1, 2, 1, 2, 2, 480, 5482, 315, 2501, 105, 201, 0x1.8p+2, 0x1.6cfcfe8f538p-9, 0x0583250638ff0e82u,
             0x11423891241a33b6u, 0xd7bd36858ddb2c94u, 0x08e40ee6614cc79bu},
            {1, 1, 2, 2, 2, 120, 2622, 632, 5004, 212, 404, 0x1.8p+1, 0x1.6cfcfe8f538p-10, 0x0fc000e9faa6a2e3u,
             0x27107e8b8b65ffd5u, 0x5b701e927ea1b454u, 0xc6d143a27baf5237u},
            {1, 2, 1, 2, 4, 480, 4246, 237, 1883, 64, 120, 0x1p+2, 0x1.22083951e5p-10, 0x829910ff39939584u,
             0x5e0a8a091f3cb82bu, 0xae525fe7068eef79u, 0x3801f36b482afddbu},
            {1, 1, 2, 2, 4, 120, 2004, 476, 3768, 130, 242, 0x1p+1, 0x1.22083951e5p-11, 0x1b9d1116b02fce53u,
             0x1242060ce18a629eu, 0x543544a4b4a76c98u, 0xa609afc5441496a5u},
            {1, 2, 1, 2, 8, 480, 3082, 164, 1301, 45, 85, 0x1p+1, 0x1.c1e463ce3cp-8, 0x473bb13d9164128du,
             0x4960968e5b037828u, 0x2a9234e8fcf97679u, 0x46f39a49fa809be1u},
            {1, 1, 2, 2, 8, 120, 1422, 330, 2604, 92, 172, 0x1p+0, 0x1.c1e463ce3cp-9, 0xfb41b505e88c9149u,
             0x1511f3502dc03621u, 0x9d1828503540f894u, 0x10d3f52629ebd1dau},
            {1, 2, 1, 3, 1, 480, 23124, 1431, 11322, 981, 1913, 0x1.3p+5, 0x1.deacec452p-12, 0xf48c343e326c7433u,
             0xf435f9b9d7e32861u, 0xe694a1c149dd1393u, 0x2febf60ee51abb25u},
            {1, 1, 2, 3, 1, 120, 11443, 2864, 22646, 1964, 3828, 0x1.3p+4, 0x1.deacec452p-13, 0xbb39fd4207374c8fu,
             0xc327a87eecbdf9fau, 0x1af32e8c6a236ceeu, 0xe3343649420d29ccu},
            {1, 2, 1, 3, 2, 480, 7040, 415, 3280, 161, 309, 0x1.4p+3, 0x1.44bc7b53ep-14, 0xcaab940479f2ad84u,
             0x300dc41effc5954eu, 0x9f73a99ac0cb2166u, 0x363d3eba7868a274u},
            {1, 1, 2, 3, 2, 120, 3401, 832, 6562, 324, 620, 0x1.4p+2, 0x1.44bc7b53ep-15, 0xb84866429c80c383u,
             0x72729ec9a1f2440au, 0xd5221e61dfd246dcu, 0xadd7435b43b655abu},
            {1, 2, 1, 3, 4, 480, 5122, 293, 2321, 101, 189, 0x1.8p+2, 0x1.acb8a5bc2p-15, 0x01ed698b2bbf4949u,
             0x8a5dfe08f647d979u, 0x7406fd630ef07a9du, 0xa99cac46032cb0f4u},
            {1, 1, 2, 3, 4, 120, 2442, 588, 4644, 204, 380, 0x1.8p+1, 0x1.acb8a5bc2p-16, 0xf8765bc87011a1bcu,
             0x4e9a897b4b61afeau, 0xbc2b5f9a7e4be30au, 0xf7f27a557bf030bbu},
            {1, 2, 1, 3, 8, 480, 4182, 233, 1851, 62, 118, 0x1p+2, 0x1.5a2cf252bp-14, 0xb8ae2fd60a76997fu,
             0x990318288fe42595u, 0xef4b5f1df63629fcu, 0x520639ee6fdfe023u},
            {1, 1, 2, 3, 8, 120, 1972, 468, 3704, 126, 238, 0x1p+1, 0x1.5a2cf252bp-15, 0xbe02bd4308a19489u,
             0xe26a177e7f1db16fu, 0x207184d7b48ea308u, 0xb87159d709d6b14du},
        };

    } // namespace iir_fingerprints

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_IIR_FINGERPRINTS_H

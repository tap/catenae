/// @file rational_chain_fingerprints.h
/// @brief The named chains' pins (tests/test_rational_chain_reference.h,
/// CAT-RATIONAL-CHAIN-003).
//
// Copyright 2026 Timothy Place
//
// First recorded from SampleRateTap at 4496888 with DspTap at 4b30a02, by a generator built out of
// tree (GCC 13, glibc 2.39, x86-64, contraction off), and from those commits
// again, identical, on 2026-12-03. catenae's own since (docs/contracts/conventions.md, "Pins"):
// a row moves only in a change that means to move the numbers. Each row is one of the
// 25 named chains at a profile, run from rest over 480 frames of the battery's reference input in
// one call of process(), then flushed: the frames it wrote and FNV-1a-64 of them in double, Q15
// and Q31, one sample word per step. Its flush is the zero-padded stream's prefix.

#ifndef CATENAE_TESTS_SUPPORT_RATIONAL_CHAIN_FINGERPRINTS_H
#define CATENAE_TESTS_SUPPORT_RATIONAL_CHAIN_FINGERPRINTS_H

#include <cstddef>
#include <cstdint>

namespace catenae_test {

    namespace rational_chain_fingerprints {

        /// One chain's pins.
        struct row {
            const char*   name;    ///< the chain's name
            std::size_t   profile; ///< 0 super_economy, 1 economy, 2 balanced, 3 transparent
            std::size_t   frames;  ///< the frames process() and flush() wrote
            std::uint64_t f64;     ///< FNV-1a-64 of its double output
            std::uint64_t q15;     ///< of its Q15 output
            std::uint64_t q31;     ///< of its Q31 output
        };

        /// The 25 chains at each profile in turn.
        constexpr row rows[100] = {
            {"up2_ratio3over2", 0, 1500, 0x3754d510acd3508du, 0xd8a1144f7739f335u, 0xec704218defb6a61u},
            {"up2_up2", 0, 2000, 0x42f1b3da54066e9bu, 0xaa9e3b0dfea0fafau, 0x5637752712ace25cu},
            {"up2_up3", 0, 3000, 0x7acbd529b46e4cbbu, 0xa4ce3acc40fe9972u, 0x145ccf39e32808b6u},
            {"up2_up4", 0, 4000, 0x0040cb060877da5cu, 0x9dbae1caea05495bu, 0x57aa566f561c11efu},
            {"up3_up4", 0, 5984, 0xc739e23e33cfcc6du, 0xabbac687b9beb3b7u, 0x719d290cc7b4d6efu},
            {"up2_up6", 0, 6012, 0x3332b9eac87433d8u, 0x46b663dc371d86d7u, 0xfdb7f3f1cb565a52u},
            {"up2_up4_up2", 0, 8016, 0x6b914941f50a6168u, 0x49a1720df0e076ecu, 0xb3ced98efe52842cu},
            {"up2_up8", 0, 8016, 0x47d309f9debd02d2u, 0x653f2737e0ecc529u, 0x0f1d5c49c299a62au},
            {"up2_up3_up4", 0, 12024, 0xa8ac6ef98d221142u, 0xf7ca0955dd597545u, 0x17c32a14a4d9cbc4u},
            {"up2_up4_up4", 0, 16024, 0x8a2b3c68b9295926u, 0xfe07b01629d100b6u, 0xeb8dc6e142dc0c46u},
            {"up3_up4_up4", 0, 23960, 0xa9907be1c6892f13u, 0x1c5fa8deed66b7d3u, 0x1f06e35c4a44a9dfu},
            {"up2_up6_up4", 0, 24072, 0xea126eb838d024a0u, 0xe6d4400fe4edcfc6u, 0x685cecef60f5e253u},
            {"up2_ratio4over3", 0, 1334, 0xa81b102b5aae3052u, 0xd532fe8097085ff9u, 0x6e6c4fa3c2375fcau},
            {"ratio3over4_down2", 0, 200, 0x94b5ad7833243957u, 0x4efdd9195ee28af7u, 0x7d781bdcb36bb47bu},
            {"down2_down2", 0, 139, 0x7640f63dd860522bu, 0x0b2661a6182fbd09u, 0x3cab2c67b69fde4au},
            {"down3_down2", 0, 99, 0xce7c4eb54c069d02u, 0x79c0b135b2165895u, 0xe180715307e23658u},
            {"down4_down2", 0, 79, 0xb462e177224fb7f6u, 0xc85880bd24f6a03cu, 0x6bff32016b1096f7u},
            {"down4_down3", 0, 58, 0x31509c7d8fc7f7adu, 0x1d36a68b3e5639a5u, 0x4b0b1b4e4e73f34eu},
            {"down6_down2", 0, 60, 0xfd3fe6aaa4637018u, 0xfe6da20bda2da3a3u, 0xd9527f96285fb2b0u},
            {"down2_down4_down2", 0, 50, 0xc44e2165f182cbcdu, 0x8ed62085e42e0c38u, 0x436bac73cd451a84u},
            {"down8_down2", 0, 50, 0x844ac4f0dbdf5e3bu, 0xe31b13ebd7827702u, 0xd6e425448fb1d4c1u},
            {"down4_down3_down2", 0, 40, 0x48a83106ecc285d9u, 0xd026bc40a7ed69e2u, 0x7c2a24abd1799b9cu},
            {"down4_down4_down2", 0, 35, 0x453443708dea6ec8u, 0x91ca507a83e31cdeu, 0x4e04d9b0496e67fdu},
            {"down4_down4_down3", 0, 29, 0x9a69e5f7565e12eau, 0x0af7a100ee11c102u, 0x728bb70b6d550277u},
            {"down4_down6_down2", 0, 31, 0x595f886198c89041u, 0x4995a22b127802e0u, 0x0233ccee62b76489u},
            {"up2_ratio3over2", 1, 1512, 0x2d5205042ff2b03bu, 0x84633c3e2e91d28bu, 0xede12fde7b01c074u},
            {"up2_up2", 1, 2020, 0x1b41c0f6c12bf85au, 0xdb5c7bc82fef82c8u, 0x2e9faac5761f42bfu},
            {"up2_up3", 1, 3024, 0x1d5981f7aab777fbu, 0x8150c1900a496c62u, 0xb52f9e07452baf65u},
            {"up2_up4", 1, 4032, 0x970fee301f5b58dbu, 0xf4d87a96bf7baa01u, 0xcdb1b58b8571c372u},
            {"up3_up4", 1, 6032, 0x4e64a699976f069au, 0xf4b1dfc4a7e1cce3u, 0x7eaeff208bd0fad1u},
            {"up2_up6", 1, 6060, 0xa4733e5cba0b2eb1u, 0x0b4e29b49deec7feu, 0x0c9580d43426ed1du},
            {"up2_up4_up2", 1, 8080, 0xa0bc2b5e1eb9f4e7u, 0xeb9f56050fe7d319u, 0xd788d9ca9abaf42bu},
            {"up2_up8", 1, 8080, 0x9e497d164977cb73u, 0x6b58a2f8f01acf03u, 0x19eeb2308f09654du},
            {"up2_up3_up4", 1, 12120, 0x1510879eb7b03977u, 0xcfaf940c795ccadeu, 0xb12c52e0b9be08c3u},
            {"up2_up4_up4", 1, 16152, 0xd1ffa15afa192388u, 0x9b7c1fa9ae79aba8u, 0x93d0f1a397765fd2u},
            {"up3_up4_up4", 1, 24152, 0x6e874f5bf1cb9c44u, 0xb64aecb6e6b2f0a5u, 0xe663bdd352f743f9u},
            {"up2_up6_up4", 1, 24264, 0x87740b83c6300617u, 0xbc7beb275f87f81fu, 0x4d866bc409556d43u},
            {"up2_ratio4over3", 1, 1344, 0xb278a4f224f7d242u, 0x3b56a737af126b56u, 0x738c122c6506227du},
            {"ratio3over4_down2", 1, 204, 0x2cb34f03779c1a3bu, 0xb79779a44198ae94u, 0x1cf0e37ae1912168u},
            {"down2_down2", 1, 144, 0xc8f628fb02a35cebu, 0x60731c4dfba427d0u, 0xb92e294d25ea7a2au},
            {"down3_down2", 1, 103, 0x912f8d4bd2487368u, 0x2613471b550563ccu, 0x9c7ebeaa6aee25efu},
            {"down4_down2", 1, 83, 0xa3b70729ec50ebaau, 0x3fe21a2c7fe7836fu, 0x7ab44509a289eb31u},
            {"down4_down3", 1, 62, 0xa6705f8165e043c2u, 0x79133509d7d1b51eu, 0xff931d188b1672c3u},
            {"down6_down2", 1, 64, 0x72a7a825c83a294fu, 0xafee82a03793b754u, 0x5c09f6b1ba9005d0u},
            {"down2_down4_down2", 1, 54, 0x42c3b1ae23158fe6u, 0x4bcc48fa8171deb5u, 0xb397a502c76d8019u},
            {"down8_down2", 1, 54, 0x02a76a12dcb60346u, 0x21b047add1759956u, 0x51e0fd1f8898e483u},
            {"down4_down3_down2", 1, 44, 0x89031a30594423cfu, 0x0961b0d5093640b8u, 0x5b1d08a8ee28b5c7u},
            {"down4_down4_down2", 1, 39, 0xe660452a6521b0beu, 0x5a4d31713826d386u, 0x72cd865df621f814u},
            {"down4_down4_down3", 1, 33, 0xd770e4eb89a574fdu, 0xf87616c0204c9068u, 0x110a52b1666acf05u},
            {"down4_down6_down2", 1, 35, 0x1e2e28a358f05c07u, 0x58b8fe9cf3364724u, 0x284d7fcde64bb4cbu},
            {"up2_ratio3over2", 2, 1527, 0x961f69ebec6f7295u, 0x2a88d449b2154c80u, 0x841bb43d391aa4bfu},
            {"up2_up2", 2, 2036, 0x5a62eb1315884523u, 0x19565c990b320fc1u, 0xb6c25db1311a6a4bu},
            {"up2_up3", 2, 3054, 0x595c78ad5ff49f28u, 0xdad8a5670b979ea5u, 0x5934dcd1fd923a53u},
            {"up2_up4", 2, 4072, 0xba961c1d2cbd012du, 0x44d5f31f118fc881u, 0xbc4f195ddb6f5c4au},
            {"up3_up4", 2, 6080, 0x4198755b9a2317c0u, 0xfde3b463dc9108d3u, 0x12b7bc41615daec0u},
            {"up2_up6", 2, 6108, 0xf8f3b7cc2d3a45a1u, 0x98ef1eb2e3d3103eu, 0x309a8d71b38d9e6bu},
            {"up2_up4_up2", 2, 8160, 0xdea64a7c491fec96u, 0xa75a3a3296e7669eu, 0x529ae599bfe9df37u},
            {"up2_up8", 2, 8144, 0x362f1231abd2b500u, 0xcf8039c9bfa0bd46u, 0xfb17b246181028f7u},
            {"up2_up3_up4", 2, 12240, 0xb352e2c3f32036a5u, 0x4e836b9009aa85f9u, 0xa31cddcffc60d1e3u},
            {"up2_up4_up4", 2, 16312, 0xa08919524adaa28bu, 0x0994f4692678409au, 0x309a0b50f3db176du},
            {"up3_up4_up4", 2, 24344, 0x8893551fae03f5cbu, 0x027555b93fd8883cu, 0x10b6d19d63344b50u},
            {"up2_up6_up4", 2, 24456, 0x2a2db39dcd941ef3u, 0x12fc5e844b8f7229u, 0xae899e440a7d9d3fu},
            {"up2_ratio4over3", 2, 1358, 0x3cb170bc772f46d3u, 0xea4c327ed4d16f07u, 0xa2af86880de082ffu},
            {"ratio3over4_down2", 2, 208, 0xf0f17c61c3942683u, 0xfae1218e4dce5b49u, 0x2e9c362fb009b0f8u},
            {"down2_down2", 2, 148, 0x850f78f8068982e8u, 0x001e0d36f485771fu, 0xf5637bb99232c7feu},
            {"down3_down2", 2, 108, 0x5a24d51e4e0d1a97u, 0xfa67faed967fa89bu, 0xf55f60bf3a9344efu},
            {"down4_down2", 2, 88, 0xf71eba6b773e465fu, 0x6f46387499e30a54u, 0x41132e1b80470caau},
            {"down4_down3", 2, 66, 0x4142d3b9232ff35eu, 0xa483778331b88a87u, 0x5dea52a179f33340u},
            {"down6_down2", 2, 68, 0x9421e0a8dc827b31u, 0x42c06156e1698252u, 0x5d5c4e29d684661bu},
            {"down2_down4_down2", 2, 59, 0xc41968d5ef12dab8u, 0xa0719caba6dc8c51u, 0x34d3d690c3d88c8au},
            {"down8_down2", 2, 58, 0x2f74cb9e7d7c5054u, 0x9fa0e70a061e6a7cu, 0xb5e8d21b75edea80u},
            {"down4_down3_down2", 2, 49, 0xdd43820ba42a5b34u, 0x7f51f533cf95c3c1u, 0x64eba86e82233f1bu},
            {"down4_down4_down2", 2, 44, 0x9b47209c005228afu, 0xb790475c3f581e9du, 0x749c49a54c8b3a80u},
            {"down4_down4_down3", 2, 37, 0x8f45378d64eee818u, 0x1d8e9c7f0c080454u, 0xee46d6bf1ccc5a03u},
            {"down4_down6_down2", 2, 39, 0x90a6ed73458ee306u, 0xc9444c27e4bc0863u, 0x413d01bc4f65fac2u},
            {"up2_ratio3over2", 3, 1614, 0x51471be6a23e85a1u, 0x80f3b6913ac2cab0u, 0x42f86f13d6855d1du},
            {"up2_up2", 3, 2156, 0x2df3b383c23141b1u, 0x72c7d4b8c27a3876u, 0x0829efbcc9c5e363u},
            {"up2_up3", 3, 3228, 0xda202b2faea54c2du, 0x870ef8a456ca299du, 0x9e9c68b33e7c1d06u},
            {"up2_up4", 3, 4304, 0x7a46b976338efe76u, 0x98403b3edb9fee2eu, 0x3d87248acd651d45u},
            {"up3_up4", 3, 6416, 0x2f7d7a75ca51d1eau, 0xd739c51cfd833024u, 0xd640e3f9bfed66f2u},
            {"up2_up6", 3, 6456, 0x9d1dcff2181b3062u, 0x2c37f0acb0016579u, 0x78e1c8d8668c42b5u},
            {"up2_up4_up2", 3, 8644, 0xf37acb7a366e6b5fu, 0xd18f2eb4ebf81fd0u, 0x0f41e370428c79adu},
            {"up2_up8", 3, 8608, 0x63cf28c7c6e71e21u, 0xdaaa6a2db2a74d81u, 0x569ba8c5aff0d5cdu},
            {"up2_up3_up4", 3, 12952, 0xeca7a4dbc3ffaca1u, 0xed1256e43308945au, 0xecbdcbe1960a8cb6u},
            {"up2_up4_up4", 3, 17256, 0x50dd878daec2ac5cu, 0x771b31e82fc2f271u, 0x20b403a3fc1cf996u},
            {"up3_up4_up4", 3, 25704, 0xed91436b489c011fu, 0xe783bc839b47bf1cu, 0xba1c29c580fe2be2u},
            {"up2_up6_up4", 3, 25864, 0x17e28f6a32e00de6u, 0xe453b48820341b4du, 0xa3f1e0ab91b60b59u},
            {"up2_ratio4over3", 3, 1435, 0xc569a59bc3db55ebu, 0xf6275ed416be27dcu, 0x9d15d797594281f5u},
            {"ratio3over4_down2", 3, 237, 0xd868a4ecee825be5u, 0xb860ae609d653645u, 0xe7a31e1e5782279au},
            {"down2_down2", 3, 178, 0xcafbeffe44dfa113u, 0x796d120ddd17666eu, 0xd172b3591b3386d3u},
            {"down3_down2", 3, 137, 0x07a379f57ea38830u, 0x7df428b33965b40eu, 0xa391af439062f24cu},
            {"down4_down2", 3, 117, 0x69f6148b9ca70dd6u, 0xfcc59570da2dc322u, 0x42087b41b28d15fau},
            {"down4_down3", 3, 94, 0xeece04fd33373721u, 0x4d1952965125780au, 0xc8d8a5137255201bu},
            {"down6_down2", 3, 97, 0x59aeb3ee69ead81bu, 0x402d023bd9e4cb36u, 0x600c33436f1ac16cu},
            {"down2_down4_down2", 3, 89, 0xe8b5d9b4a16844d0u, 0x426630d6f214bd83u, 0xd0f79a800b998313u},
            {"down8_down2", 3, 87, 0x38b0a7aeb09d63ceu, 0x97800d944bc8de94u, 0xeb05b945696e973fu},
            {"down4_down3_down2", 3, 79, 0x072f5632f5af1d45u, 0xddc6af3589ae1fc9u, 0x17617b4881245f83u},
            {"down4_down4_down2", 3, 73, 0xb946d3ce407581e3u, 0x8427157ced6a331bu, 0xce3e1e021621fbbfu},
            {"down4_down4_down3", 3, 65, 0xaecc9ba65eb2460cu, 0xd6d591cf73724063u, 0x357d5280132e410cu},
            {"down4_down6_down2", 3, 68, 0xa2fb7ba7cbfcd704u, 0x0c69cd79d0958812u, 0x0eef5b292d7e9278u},
        };

    } // namespace rational_chain_fingerprints

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_RATIONAL_CHAIN_FINGERPRINTS_H

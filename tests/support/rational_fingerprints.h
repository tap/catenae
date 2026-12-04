/// @file rational_fingerprints.h
/// @brief The rational stages' pins (tests/test_rational_reference.h, CAT-RESAMPLE-005).
//
// Copyright 2026 Timothy Place
//
// First recorded from SampleRateTap at 4496888 with DspTap at 4b30a02, by a generator built out of
// tree (GCC 13, glibc 2.39, x86-64, contraction off), and from those commits
// again, identical, on 2026-12-03. catenae's own since (docs/contracts/conventions.md, "Pins"):
// a row moves only in a change that means to move the numbers. Each row is one of
// rational's sixteen stages at a profile's design divisor 1, run from rest over the battery's
// reference input: the frames it wrote and FNV-1a-64 of its output in double, Q15 and Q31, one
// sample word per step.

#ifndef CATENAE_TESTS_SUPPORT_RATIONAL_FINGERPRINTS_H
#define CATENAE_TESTS_SUPPORT_RATIONAL_FINGERPRINTS_H

#include <cstddef>
#include <cstdint>

namespace catenae_test {

    namespace rational_fingerprints {

        /// One stage's pins.
        struct row {
            std::uint32_t up;      ///< L
            std::uint32_t down;    ///< M
            std::size_t   profile; ///< 0 super_economy, 1 economy, 2 balanced, 3 transparent
            std::size_t   frames;  ///< the frames it wrote
            std::uint64_t f64;     ///< FNV-1a-64 of its double output
            std::uint64_t q15;     ///< of its Q15 output
            std::uint64_t q31;     ///< of its Q31 output
        };

        /// The sixteen stages at each profile in turn.
        constexpr row rows[64] = {
            {2, 1, 0, 480, 0x288ed9581b3f02ffu, 0xd62d4cdb5f08f839u, 0x29a0f2204a1766b4u},
            {1, 2, 0, 120, 0x3e8a35b978dc4abdu, 0x94b2c4607255430eu, 0xe97531630370d6bau},
            {3, 1, 0, 720, 0x722f49eda4ed237eu, 0x9ec2d47a9cbf2eafu, 0x0ddde50257c51d76u},
            {1, 3, 0, 80, 0x7ce96e4f3d690073u, 0x02c8c3fc56e1d63bu, 0xdf4d9567fa7bb333u},
            {4, 1, 0, 960, 0x26e8196481e402f1u, 0x9ed679261ad72fecu, 0x43ff4ac7e3826172u},
            {1, 4, 0, 60, 0xfd6c732249ebcc35u, 0x48466f2c36c7f908u, 0x45cbad7791654dedu},
            {6, 1, 0, 1440, 0xab99409935ac6ddbu, 0x534bcbb38408ad7fu, 0x9361165592f6e238u},
            {1, 6, 0, 40, 0xd360a0dd6d39198au, 0x57de88f2ff3c163fu, 0xd36d593f4aee843au},
            {8, 1, 0, 1920, 0xc7ba83ec07104950u, 0x4e37a1f9a7f6c97fu, 0x306e0857357c4e8cu},
            {1, 8, 0, 30, 0xd51e3ce81a02136bu, 0xdf12b30eca4ae1b9u, 0xbb18c44850372391u},
            {3, 2, 0, 360, 0x9be210f3e1d1728du, 0x9502cf4be8ba8e8du, 0xf21607f6eff98411u},
            {2, 3, 0, 160, 0xfb0251f50ae82138u, 0xb098db171020788eu, 0xb94abf87b294a2d8u},
            {4, 3, 0, 320, 0x11311365414436bau, 0x9c4f2e3ee2a87490u, 0xd2f5cc6a52465da6u},
            {3, 4, 0, 180, 0x87745632e1bd833cu, 0x2fd6534d3f80eb26u, 0xb555d930f0616f9au},
            {8, 3, 0, 640, 0xa80d45e45a7fd590u, 0xc0a56938e92ef59du, 0x9b60a4a385b0c50fu},
            {3, 8, 0, 90, 0x015d0e5728973832u, 0xed4641b92eaf482au, 0x9b0b784166ae0cbeu},
            {2, 1, 1, 480, 0xf1f5304ae9a88d3fu, 0x83332c075997a2feu, 0xc0119c7561b4eab3u},
            {1, 2, 1, 120, 0x98809b941992ce0fu, 0xa10e926a38868c86u, 0xfa3eb4a36ef45c6au},
            {3, 1, 1, 720, 0x848cb902ec71bf06u, 0x564371688858a00fu, 0x9c5ac9029f998c8bu},
            {1, 3, 1, 80, 0xd5f51486bad2221eu, 0xe57feab99378d95eu, 0xceb8da1128da2e89u},
            {4, 1, 1, 960, 0x03e6a4315ac2a36eu, 0xc320427751742a50u, 0x7ab2d2a95b279ad0u},
            {1, 4, 1, 60, 0xe7196f7a122e2e70u, 0x6f243426383a66f2u, 0x55e752ca88a0b428u},
            {6, 1, 1, 1440, 0x172b6e7b58232bb5u, 0x7488a3ad0ea13c17u, 0x5c6322ecebe4b98eu},
            {1, 6, 1, 40, 0x1565e8d1cc24974au, 0xcb3675b8d00845a6u, 0xd58937895e7d901eu},
            {8, 1, 1, 1920, 0x54d5e24ae384dadbu, 0x81b1a161b81e7b53u, 0x6505ce761571a90bu},
            {1, 8, 1, 30, 0x5b59b3b7d6b5d9e8u, 0xaad2b86090731d5eu, 0xea23fdba90b1522du},
            {3, 2, 1, 360, 0x79e5319b100ec63bu, 0xa56b73b0483b9d25u, 0xb35b4c995b5710bau},
            {2, 3, 1, 160, 0xa225a5c7c22dfe1du, 0x781069459661f860u, 0x889fdc26c1175a7au},
            {4, 3, 1, 320, 0x469b6e6a07657d4cu, 0x75fbc454e3c74a59u, 0xa9692b23790bee88u},
            {3, 4, 1, 180, 0x67a343c25adbaabfu, 0xf745f34ff9243ae0u, 0x27700ce21648b1fau},
            {8, 3, 1, 640, 0x2e0168885289136cu, 0x2409809825c6a45bu, 0x856c9dc064498443u},
            {3, 8, 1, 90, 0x352f4d05f9cdb9a3u, 0xa809ac7416089f3eu, 0x8afb8d341e1cb355u},
            {2, 1, 2, 480, 0x010dce596068f8abu, 0xc72720a348546c7au, 0xc8eb1739fefa0184u},
            {1, 2, 2, 120, 0x01f6c296120b892fu, 0xd39ea7e77ad3fca6u, 0x13ff98865dc7a61eu},
            {3, 1, 2, 720, 0x3de44c74c5ebba55u, 0x263655c791718ce2u, 0x50b09ffd5d50ba62u},
            {1, 3, 2, 80, 0xb3ee7daf7984eebfu, 0x46bc48090ccb4deeu, 0xfdf09d8b4256269au},
            {4, 1, 2, 960, 0x7e11e4f40e46a02bu, 0x88dafe17d7e4cb03u, 0x1502d057697f3a7du},
            {1, 4, 2, 60, 0x0935980f03031a60u, 0x65c5f03825aafa6bu, 0x8e4c06be77124747u},
            {6, 1, 2, 1440, 0xf00ddb2e446acd54u, 0xd81572758a21cda8u, 0x7ae26308a2e369f0u},
            {1, 6, 2, 40, 0x5266f05eeca215c5u, 0x9d32ded893f9ebe7u, 0x49c053d9f64cfff3u},
            {8, 1, 2, 1920, 0xac46e8a220db396du, 0x5ad5efe46f349392u, 0xbe1b28fa14c5c1d8u},
            {1, 8, 2, 30, 0xd73b9fc1bbbe3904u, 0xf3d1ce2217b79ed4u, 0xb836d02ab864ea46u},
            {3, 2, 2, 360, 0x6a8442c88edc394fu, 0xca09ee999b3f3386u, 0xf2402ae392fa4c38u},
            {2, 3, 2, 160, 0x739ebaa92d4306b5u, 0x78a00ddccba75332u, 0xb9ec36b0056cb70bu},
            {4, 3, 2, 320, 0x6c57ac849f1373c4u, 0xc6aa2b85f938b13du, 0x34c2019e4e7e1a08u},
            {3, 4, 2, 180, 0x5b9fd2a8d989681cu, 0x593bb44a59c138d5u, 0x0ee7b1b3d67feff7u},
            {8, 3, 2, 640, 0x4fef5f8efd427d05u, 0x224d8f44bcc3a585u, 0x85c14704125f6c92u},
            {3, 8, 2, 90, 0x2d198e64856210e9u, 0x1acd3d4ec888404eu, 0x65803ccc34ab6cffu},
            {2, 1, 3, 480, 0x60bade0d8a6baad0u, 0x756c6e4e4df41acfu, 0x45284b5a3b218c33u},
            {1, 2, 3, 120, 0xab8f7bdc68263b8du, 0x639a73f00c683209u, 0xa189196aee73cfb9u},
            {3, 1, 3, 720, 0x165bf6e448c3d45fu, 0xacd58b1d9116f80cu, 0xa46a6cebf8e3a31au},
            {1, 3, 3, 80, 0x7cc20842963ea5e4u, 0xd08cf14fb0fa05fau, 0x262bde0f766d71d2u},
            {4, 1, 3, 960, 0xaa75313c5425077du, 0xf47501ecb89188bau, 0x8316171abccdf448u},
            {1, 4, 3, 60, 0xdac8faef2e6fc99bu, 0xcb7a702f73c51ecfu, 0xab5267ca55296228u},
            {6, 1, 3, 1440, 0x9dfc1084ddb0cee4u, 0x50e625ad025e0585u, 0xfdff4506515816e8u},
            {1, 6, 3, 40, 0xabe6a6bcaa664baau, 0x2eec0ab071589d57u, 0xf2840d690615c7f8u},
            {8, 1, 3, 1920, 0x6d843dea9e8a9a4du, 0x217a10282979ae00u, 0x49a630db092bbd3cu},
            {1, 8, 3, 30, 0xbc8979e4f36e117cu, 0x510b5ef5e5106febu, 0x3f860f2e2f872054u},
            {3, 2, 3, 360, 0x1e51632a80776a12u, 0xc98137888adf6f0du, 0xdca332b4696dc819u},
            {2, 3, 3, 160, 0x4a9572415415978au, 0x8c3e0b832abca660u, 0x8ce7da21b7a30f29u},
            {4, 3, 3, 320, 0x5d887519813f16aau, 0x786e86afc2b18ca4u, 0x41e17a21ee397a52u},
            {3, 4, 3, 180, 0x8ffc5d3d0ed58ca5u, 0xf722261f7849f823u, 0xd7bbf3230b330806u},
            {8, 3, 3, 640, 0xcc0f0b5f9b53ad9bu, 0x5cf0ac4da0ebd5c1u, 0x2cad80bacb4b0c66u},
            {3, 8, 3, 90, 0xd10681dce0bd0a16u, 0x0041fb85ebe5e968u, 0x4ba9f34b898b6283u},
        };

    } // namespace rational_fingerprints

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_RATIONAL_FINGERPRINTS_H

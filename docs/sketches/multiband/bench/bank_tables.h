// Copyright 2026 Timothy Place

/// @file bank_tables.h
/// @brief The counted banks' tables, written by tables_main.cpp (tables.sh); not edited by hand.
///
/// Throwaway (docs/sketches/multiband).

#ifndef SKETCH_BENCH_BANK_TABLES_H
#define SKETCH_BENCH_BANK_TABLES_H

#include "sketch/filter_bank.h"

namespace shapes {

    /// Ten octave bands, 31.5 Hz to 16 kHz, by their edges, at 48 kHz.
    inline constexpr sketch::filter_bank_table<float, 10, 1> octaves_10x1{
        {{
            {0x1.0f47eep-9f, 0x1.68c08ep-1f, 0x1.68c08ep-1f, 0x1.ff4094p-1f, 0x1.0ee282p-9f},
            {0x1.0ea3c8p-8f, 0x1.68c16ep-1f, 0x1.68c16ep-1f, 0x1.fe817ep-1f, 0x1.0dd998p-8f},
            {0x1.0e012p-7f, 0x1.68c4f2p-1f, 0x1.68c4f2p-1f, 0x1.fd0296p-1f, 0x1.0c6d7cp-7f},
            {0x1.0d6334p-6f, 0x1.68d2f8p-1f, 0x1.68d2f8p-1f, 0x1.fa0002p-1f, 0x1.0a3b0cp-6f},
            {0x1.0cd6eap-5f, 0x1.690acap-1f, 0x1.690acap-1f, 0x1.f3e4b4p-1f, 0x1.067b8cp-5f},
            {0x1.0c8fc8p-4f, 0x1.69e984p-1f, 0x1.69e984p-1f, 0x1.e751c6p-1f, 0x1.ff3b4ep-5f},
            {0x1.0d5d7p-3f, 0x1.6d693ep-1f, 0x1.6d693ep-1f, 0x1.ccc6bcp-1f, 0x1.e4d502p-4f},
            {0x1.12acb6p-2f, 0x1.7beb2ap-1f, 0x1.7beb2ap-1f, 0x1.92d5dcp-1f, 0x1.b038acp-3f},
            {0x1.2e18f4p-1f, 0x1.c0c7p-1f, 0x1.c0c7p-1f, 0x1.127bfep-1f, 0x1.43e906p-2f},
            {0x1.75a3fcp+1f, 0x1.76481ep+1f, 0x1.76481ep+1f, 0x1.c5afbap-5f, 0x1.4b15d4p-3f},
        }},
        {0x1.62e0a8p+8f, 0x1.6244c4p+8f, 115128, 9976, 0x1.78592p-113f}};

    /// 31 third-octave bands, 20 Hz to 20 kHz, by their edges, at 48 kHz.
    inline constexpr sketch::filter_bank_table<float, 31, 1> thirds_31x1{
        {{
            {0x1.565542p-10f, 0x1.d89cc2p-3f, 0x1.d89cc2p-3f, 0x1.ffd84cp-1f, 0x1.563ab6p-10f},
            {0x1.aef8d2p-10f, 0x1.d89cd8p-3f, 0x1.d89cd8p-3f, 0x1.ffcdfp-1f, 0x1.aeceaep-10f},
            {0x1.0f47e8p-9f, 0x1.d89cfep-3f, 0x1.d89cfep-3f, 0x1.ffc0dcp-1f, 0x1.0f2674p-9f},
            {0x1.5585dp-9f, 0x1.d89d4p-3f, 0x1.d89d4p-3f, 0x1.ffb058p-1f, 0x1.5550aep-9f},
            {0x1.adf3c4p-9f, 0x1.d89d7cp-3f, 0x1.d89d7cp-3f, 0x1.ff9b74p-1f, 0x1.ad9f54p-9f},
            {0x1.0ea3b2p-8f, 0x1.d89de8p-3f, 0x1.d89de8p-3f, 0x1.ff80fcp-1f, 0x1.0e608ep-8f},
            {0x1.54b74ep-8f, 0x1.d89ed8p-3f, 0x1.d89ed8p-3f, 0x1.ff5f66p-1f, 0x1.544c6ep-8f},
            {0x1.acf03ep-8f, 0x1.d8a022p-3f, 0x1.d8a022p-3f, 0x1.ff34b8p-1f, 0x1.ac45fp-8f},
            {0x1.0e00c8p-7f, 0x1.d8a24p-3f, 0x1.d8a24p-3f, 0x1.fefe5ep-1f, 0x1.0d78ecp-7f},
            {0x1.53eb18p-7f, 0x1.d8a564p-3f, 0x1.d8a564p-3f, 0x1.feb8eep-1f, 0x1.5311f4p-7f},
            {0x1.abf0e4p-7f, 0x1.d8aa98p-3f, 0x1.d8aa98p-3f, 0x1.fe5fe8p-1f, 0x1.aa951cp-7f},
            {0x1.0d61d2p-6f, 0x1.d8b2b6p-3f, 0x1.d8b2b6p-3f, 0x1.fded5p-1f, 0x1.0c4a9cp-6f},
            {0x1.53267ap-6f, 0x1.d8bfaep-3f, 0x1.d8bfaep-3f, 0x1.fd591p-1f, 0x1.5164cp-6f},
            {0x1.ab006ap-6f, 0x1.d8d41cp-3f, 0x1.d8d41cp-3f, 0x1.fc9826p-1f, 0x1.a8294cp-6f},
            {0x1.0cd17p-5f, 0x1.d8f4b2p-3f, 0x1.d8f4b2p-3f, 0x1.fb9b54p-1f, 0x1.0a82f2p-5f},
            {0x1.527eb4p-5f, 0x1.d9281ap-3f, 0x1.d9281ap-3f, 0x1.fa4d5ep-1f, 0x1.4eba5ep-5f},
            {0x1.aa4916p-5f, 0x1.d979dp-3f, 0x1.d979dp-3f, 0x1.f8904ap-1f, 0x1.a41814p-5f},
            {0x1.0c79ecp-4f, 0x1.d9fb82p-3f, 0x1.d9fb82p-3f, 0x1.f63944p-1f, 0x1.075992p-4f},
            {0x1.524848p-4f, 0x1.dac954p-3f, 0x1.dac954p-3f, 0x1.f30a92p-1f, 0x1.49b86ep-4f},
            {0x1.aa7432p-4f, 0x1.dc10b4p-3f, 0x1.dc10b4p-3f, 0x1.eeaa84p-1f, 0x1.9c0422p-4f},
            {0x1.0d050ap-3f, 0x1.de19fcp-3f, 0x1.de19fcp-3f, 0x1.e89644p-1f, 0x1.00b7c2p-3f},
            {0x1.53d8c2p-3f, 0x1.e15afep-3f, 0x1.e15afep-3f, 0x1.e00ec2p-1f, 0x1.3ea502p-3f},
            {0x1.ae3442p-3f, 0x1.e693cap-3f, 0x1.e693cap-3f, 0x1.d3fe42p-1f, 0x1.893a4ep-3f},
            {0x1.113248p-2f, 0x1.ef058p-3f, 0x1.ef058p-3f, 0x1.c2d64ap-1f, 0x1.e11f12p-3f},
            {0x1.5cdbb2p-2f, 0x1.fcd7eap-3f, 0x1.fcd7eap-3f, 0x1.aa6a2p-1f, 0x1.228b1ap-2f},
            {0x1.c1796p-2f, 0x1.09f5ap-2f, 0x1.09f5ap-2f, 0x1.87d5ccp-1f, 0x1.57fbep-2f},
            {0x1.25feecp-1f, 0x1.1dddacp-2f, 0x1.1dddacp-2f, 0x1.579ebcp-1f, 0x1.8a9edap-2f},
            {0x1.8b326ap-1f, 0x1.4234a6p-2f, 0x1.4234a6p-2f, 0x1.1676f4p-1f, 0x1.ade062p-2f},
            {0x1.180e06p+0f, 0x1.8bc4a6p-2f, 0x1.8bc4a6p-2f, 0x1.86e78ap-2f, 0x1.aba2a8p-2f},
            {0x1.c0fa44p+0f, 0x1.2266a4p-1f, 0x1.2266a4p-1f, 0x1.93e51p-3f, 0x1.622ddap-2f},
            {0x1.2b818cp+2f, 0x1.85613cp+0f, 0x1.85613cp+0f, 0x1.10e646p-5f, 0x1.3f470ep-3f},
        }},
        {0x1.a0517ap+10f, 0x1.a008c2p+10f, 551977, 47437, 0x1.cf3abp-113f}};

    /// The same at three sections a band, at 48 kHz.
    inline constexpr sketch::filter_bank_table<float, 31, 3> thirds_31x3{
        {{
            {0x1.565542p-10f, 0x1.d89cc2p-3f, 0x1.d89cc2p-3f, 0x1.ffd84cp-1f, 0x1.563ab6p-10f},
            {0x1.35c77ep-10f, 0x1.d64338p-4f, 0x1.05238ep-2f, 0x1.ffee08p-1f, 0x1.35bc9ep-10f},
            {0x1.7a4eccp-10f, 0x1.d64338p-4f, 0x1.abab76p-3f, 0x1.ffea04p-1f, 0x1.7a3e8ep-10f},
            {0x1.aef8d2p-10f, 0x1.d89cd8p-3f, 0x1.d89cd8p-3f, 0x1.ffcdfp-1f, 0x1.aeceaep-10f},
            {0x1.85fd38p-10f, 0x1.d64352p-4f, 0x1.05239ap-2f, 0x1.ffe956p-1f, 0x1.85ebf4p-10f},
            {0x1.dc42f4p-10f, 0x1.d64352p-4f, 0x1.abab8ap-3f, 0x1.ffe43ep-1f, 0x1.dc2922p-10f},
            {0x1.0f47e8p-9f, 0x1.d89cfep-3f, 0x1.d89cfep-3f, 0x1.ffc0dcp-1f, 0x1.0f2674p-9f},
            {0x1.eaf7a8p-10f, 0x1.d64376p-4f, 0x1.0523bp-2f, 0x1.ffe35ep-1f, 0x1.eadc34p-10f},
            {0x1.2bc9fep-9f, 0x1.d64376p-4f, 0x1.ababaap-3f, 0x1.ffdce6p-1f, 0x1.2bb57p-9f},
            {0x1.5585dp-9f, 0x1.d89d4p-3f, 0x1.d89d4p-3f, 0x1.ffb058p-1f, 0x1.5550aep-9f},
            {0x1.350bbep-9f, 0x1.d643b8p-4f, 0x1.0523dap-2f, 0x1.ffdbcep-1f, 0x1.34f5e4p-9f},
            {0x1.796996p-9f, 0x1.d643b8p-4f, 0x1.ababep-3f, 0x1.ffd398p-1f, 0x1.7948dap-9f},
            {0x1.adf3c4p-9f, 0x1.d89d7cp-3f, 0x1.d89d7cp-3f, 0x1.ff9b74p-1f, 0x1.ad9f54p-9f},
            {0x1.8510fp-9f, 0x1.d643f2p-4f, 0x1.0523fep-2f, 0x1.ffd23p-1f, 0x1.84ee2p-9f},
            {0x1.db2286p-9f, 0x1.d643f2p-4f, 0x1.abac1p-3f, 0x1.ffc7c2p-1f, 0x1.daee54p-9f},
            {0x1.0ea3b2p-8f, 0x1.d89de8p-3f, 0x1.d89de8p-3f, 0x1.ff80fcp-1f, 0x1.0e608ep-8f},
            {0x1.e9ce5ap-9f, 0x1.d6445ap-4f, 0x1.05244p-2f, 0x1.ffc5f6p-1f, 0x1.e996d4p-9f},
            {0x1.2b1496p-8f, 0x1.d6445ap-4f, 0x1.abac66p-3f, 0x1.ffb8a2p-1f, 0x1.2aeae6p-8f},
            {0x1.54b74ep-8f, 0x1.d89ed8p-3f, 0x1.d89ed8p-3f, 0x1.ff5f66p-1f, 0x1.544c6ep-8f},
            {0x1.3450c6p-8f, 0x1.d6454ap-4f, 0x1.0524dp-2f, 0x1.ffb656p-1f, 0x1.34246ap-8f},
            {0x1.78858p-8f, 0x1.d6454ap-4f, 0x1.abad2cp-3f, 0x1.ffa548p-1f, 0x1.7842cap-8f},
            {0x1.acf03ep-8f, 0x1.d8a022p-3f, 0x1.d8a022p-3f, 0x1.ff34b8p-1f, 0x1.ac45fp-8f},
            {0x1.8425dep-8f, 0x1.d6468cp-4f, 0x1.05259cp-2f, 0x1.ffa256p-1f, 0x1.83dedcp-8f},
            {0x1.da0402p-8f, 0x1.d6468cp-4f, 0x1.abae36p-3f, 0x1.ff8c66p-1f, 0x1.d998fcp-8f},
            {0x1.0e00c8p-7f, 0x1.d8a24p-3f, 0x1.d8a24p-3f, 0x1.fefe5ep-1f, 0x1.0d78ecp-7f},
            {0x1.e8a71p-8f, 0x1.d648a4p-4f, 0x1.0526e4p-2f, 0x1.ff889cp-1f, 0x1.e8351ep-8f},
            {0x1.2a60d4p-7f, 0x1.d648a4p-4f, 0x1.abaffp-3f, 0x1.ff6c42p-1f, 0x1.2a0abap-7f},
            {0x1.53eb18p-7f, 0x1.d8a564p-3f, 0x1.d8a564p-3f, 0x1.feb8eep-1f, 0x1.5311f4p-7f},
            {0x1.33978ep-7f, 0x1.d64bcp-4f, 0x1.0528ccp-2f, 0x1.ff675ep-1f, 0x1.333bdcp-7f},
            {0x1.77a458p-7f, 0x1.d64bcp-4f, 0x1.abb282p-3f, 0x1.ff4286p-1f, 0x1.771954p-7f},
            {0x1.abf0e4p-7f, 0x1.d8aa98p-3f, 0x1.d8aa98p-3f, 0x1.fe5fe8p-1f, 0x1.aa951cp-7f},
            {0x1.833df2p-7f, 0x1.d650dcp-4f, 0x1.052bf6p-2f, 0x1.ff3c24p-1f, 0x1.82a9dp-7f},
            {0x1.d8eadep-7f, 0x1.d650dcp-4f, 0x1.abb6bcp-3f, 0x1.ff0bfp-1f, 0x1.d8097p-7f},
            {0x1.0d61d2p-6f, 0x1.d8b2b6p-3f, 0x1.d8b2b6p-3f, 0x1.fded5p-1f, 0x1.0c4a9cp-6f},
            {0x1.e785b2p-7f, 0x1.d658dep-4f, 0x1.0530e4p-2f, 0x1.ff038cp-1f, 0x1.e6955p-7f},
            {0x1.29b23p-6f, 0x1.d658dep-4f, 0x1.abbd5cp-3f, 0x1.fec404p-1f, 0x1.28fa76p-6f},
            {0x1.53267ap-6f, 0x1.d8bfaep-3f, 0x1.d8bfaep-3f, 0x1.fd591p-1f, 0x1.5164cp-6f},
            {0x1.32e3ecp-6f, 0x1.d665a2p-4f, 0x1.0538c6p-2f, 0x1.feb8e2p-1f, 0x1.321fdap-6f},
            {0x1.76cd28p-6f, 0x1.d665a2p-4f, 0x1.abc7eap-3f, 0x1.fe645cp-1f, 0x1.759fd2p-6f},
            {0x1.ab006ap-6f, 0x1.d8d41cp-3f, 0x1.d8d41cp-3f, 0x1.fc9826p-1f, 0x1.a8294cp-6f},
            {0x1.8260f4p-6f, 0x1.d679c2p-4f, 0x1.05453p-2f, 0x1.fe5574p-1f, 0x1.811f1p-6f},
            {0x1.d7e53ep-6f, 0x1.d679c2p-4f, 0x1.abd88ep-3f, 0x1.fde3ep-1f, 0x1.d5f36cp-6f},
            {0x1.0cd17p-5f, 0x1.d8f4b2p-3f, 0x1.d8f4b2p-3f, 0x1.fb9b54p-1f, 0x1.0a82f2p-5f},
            {0x1.e67998p-6f, 0x1.d699dcp-4f, 0x1.0559p-2f, 0x1.fdcfb4p-1f, 0x1.e4653ap-6f},
            {0x1.2916c8p-5f, 0x1.d699dcp-4f, 0x1.abf316p-3f, 0x1.fd3566p-1f, 0x1.277822p-5f},
            {0x1.527eb4p-5f, 0x1.d9281ap-3f, 0x1.d9281ap-3f, 0x1.fa4d5ep-1f, 0x1.4eba5ep-5f},
            {0x1.32455ap-5f, 0x1.d6cc82p-4f, 0x1.05783ep-2f, 0x1.fd19c6p-1f, 0x1.30895cp-5f},
            {0x1.761cp-5f, 0x1.d6cc82p-4f, 0x1.ac1cf4p-3f, 0x1.fc45a4p-1f, 0x1.7362aap-5f},
            {0x1.aa4916p-5f, 0x1.d979dp-3f, 0x1.d979dp-3f, 0x1.f8904ap-1f, 0x1.a41814p-5f},
            {0x1.81ad8ep-5f, 0x1.d71cfep-4f, 0x1.05a9ecp-2f, 0x1.fc1f4cp-1f, 0x1.7ec1c6p-5f},
            {0x1.d72b26p-5f, 0x1.d71cfep-4f, 0x1.ac5f7cp-3f, 0x1.faf81cp-1f, 0x1.d289f8p-5f},
            {0x1.0c79ecp-4f, 0x1.d9fb82p-3f, 0x1.d9fb82p-3f, 0x1.f63944p-1f, 0x1.075992p-4f},
            {0x1.e5c03cp-5f, 0x1.d79ccp-4f, 0x1.05f8c8p-2f, 0x1.fac22ap-1f, 0x1.e0c73p-5f},
            {0x1.28c68cp-4f, 0x1.d79ccp-4f, 0x1.acc912p-3f, 0x1.f92258p-1f, 0x1.24cbbep-4f},
            {0x1.524848p-4f, 0x1.dac954p-3f, 0x1.dac954p-3f, 0x1.f30a92p-1f, 0x1.49b86ep-4f},
            {0x1.31f91cp-4f, 0x1.d8677ap-4f, 0x1.0675f6p-2f, 0x1.f8d568p-1f, 0x1.2db0cp-4f},
            {0x1.7600d8p-4f, 0x1.d8677ap-4f, 0x1.ad709p-3f, 0x1.f684acp-1f, 0x1.6f13bep-4f},
            {0x1.aa7432p-4f, 0x1.dc10b4p-3f, 0x1.dc10b4p-3f, 0x1.eeaa84p-1f, 0x1.9c0422p-4f},
            {0x1.819e8p-4f, 0x1.d9a9fp-4f, 0x1.073d24p-2f, 0x1.f6156cp-1f, 0x1.7a268ap-4f},
            {0x1.d79cep-4f, 0x1.d9a9fp-4f, 0x1.ae7ae2p-3f, 0x1.f2bf4ep-1f, 0x1.cb67ccp-4f},
            {0x1.0d050ap-3f, 0x1.de19fcp-3f, 0x1.de19fcp-3f, 0x1.e89644p-1f, 0x1.00b7c2p-3f},
            {0x1.e64f78p-4f, 0x1.dbab5p-4f, 0x1.087a88p-2f, 0x1.f21c4ep-1f, 0x1.d91e2ep-4f},
            {0x1.29a2a8p-3f, 0x1.dbab5p-4f, 0x1.b0229cp-3f, 0x1.ed41dap-1f, 0x1.1ebd66p-3f},
            {0x1.53d8c2p-3f, 0x1.e15afep-3f, 0x1.e15afep-3f, 0x1.e00ec2p-1f, 0x1.3ea502p-3f},
            {0x1.32f61ep-3f, 0x1.dedf8ap-4f, 0x1.0a7642p-2f, 0x1.ec503p-1f, 0x1.272894p-3f},
            {0x1.78414cp-3f, 0x1.dedf8ap-4f, 0x1.b2c6ecp-3f, 0x1.e533ap-1f, 0x1.648fcap-3f},
            {0x1.ae3442p-3f, 0x1.e693cap-3f, 0x1.e693cap-3f, 0x1.d3fe42p-1f, 0x1.893a4ep-3f},
            {0x1.84258ep-3f, 0x1.e40386p-4f, 0x1.0da66ap-2f, 0x1.e3c9acp-1f, 0x1.6ec25p-3f},
            {0x1.dcd194p-3f, 0x1.e40386p-4f, 0x1.b7023ep-3f, 0x1.d9523ap-1f, 0x1.b8cc3p-3f},
            {0x1.113248p-2f, 0x1.ef058p-3f, 0x1.ef058p-3f, 0x1.c2d64ap-1f, 0x1.e11f12p-3f},
            {0x1.ec18eap-3f, 0x1.ec5296p-4f, 0x1.12d1dep-2f, 0x1.d73p-1f, 0x1.c4df0ep-3f},
            {0x1.2f56eap-2f, 0x1.ec5296p-4f, 0x1.bdd4bp-3f, 0x1.c7c6c2p-1f, 0x1.0e077ep-2f},
            {0x1.5cdbb2p-2f, 0x1.fcd7eap-3f, 0x1.fcd7eap-3f, 0x1.aa6a2p-1f, 0x1.228b1ap-2f},
            {0x1.39466ap-2f, 0x1.f9e9acp-4f, 0x1.1b51ecp-2f, 0x1.c48b42p-1f, 0x1.14e55ep-2f},
            {0x1.847ba6p-2f, 0x1.f9e9acp-4f, 0x1.c8f126p-3f, 0x1.adf7d6p-1f, 0x1.463da6p-2f},
            {0x1.c1796p-2f, 0x1.09f5ap-2f, 0x1.09f5ap-2f, 0x1.87d5ccp-1f, 0x1.57fbep-2f},
            {0x1.91aap-2f, 0x1.084952p-3f, 0x1.299ddcp-2f, 0x1.a9148ap-1f, 0x1.4d79bap-2f},
            {0x1.f6f99cp-2f, 0x1.084952p-3f, 0x1.db56dcp-3f, 0x1.887144p-1f, 0x1.81866p-2f},
            {0x1.25feecp-1f, 0x1.1dddacp-2f, 0x1.1dddacp-2f, 0x1.579ebcp-1f, 0x1.8a9edap-2f},
            {0x1.048592p-1f, 0x1.1bca3ep-3f, 0x1.4298acp-2f, 0x1.812186p-1f, 0x1.87eefep-2f},
            {0x1.4bc556p-1f, 0x1.1bca3ep-3f, 0x1.faa294p-3f, 0x1.5324e8p-1f, 0x1.b78626p-2f},
            {0x1.8b326ap-1f, 0x1.4234a6p-2f, 0x1.4234a6p-2f, 0x1.1676f4p-1f, 0x1.ade062p-2f},
            {0x1.58dc68p-1f, 0x1.3f3cfep-3f, 0x1.713c2p-2f, 0x1.487c26p-1f, 0x1.ba81a4p-2f},
            {0x1.c4e144p-1f, 0x1.3f3cfep-3f, 0x1.192aa2p-2f, 0x1.0aa0eap-1f, 0x1.d7aebcp-2f},
            {0x1.180e06p+0f, 0x1.8bc4a6p-2f, 0x1.8bc4a6p-2f, 0x1.86e78ap-2f, 0x1.aba2a8p-2f},
            {0x1.d9cdcap-1f, 0x1.864a78p-3f, 0x1.d3dbf8p-2f, 0x1.f7c266p-2f, 0x1.d22d92p-2f},
            {0x1.4b117p+0f, 0x1.864a78p-3f, 0x1.4ec90ep-2f, 0x1.5ed0dap-2f, 0x1.c5affp-2f},
            {0x1.c0fa44p+0f, 0x1.2266a4p-1f, 0x1.2266a4p-1f, 0x1.93e51p-3f, 0x1.622ddap-2f},
            {0x1.5f3eeep+0f, 0x1.19dd78p-2f, 0x1.7333fcp-1f, 0x1.3a1748p-2f, 0x1.aef322p-2f},
            {0x1.1ef388p+1f, 0x1.19dd78p-2f, 0x1.c66004p-2f, 0x1.344e0ap-3f, 0x1.59947ap-2f},
            {0x1.2b818cp+2f, 0x1.85613cp+0f, 0x1.85613cp+0f, 0x1.10e646p-5f, 0x1.3f470ep-3f},
            {0x1.399678p+1f, 0x1.3ffd82p-1f, 0x1.73e508p+1f, 0x1.e00246p-4f, 0x1.25fe74p-2f},
            {0x1.1e0e82p+3f, 0x1.3ffd82p-1f, 0x1.97afe4p-1f, 0x1.7ad5p-7f, 0x1.a74f6ep-4f},
        }},
        {0x1.3a892ep+12f, 0x1.3a2e8ep+12f, 2771764, 238235, 0x1.4b99f8p-106f}};

    /// 24 bands of Q 20, 50 Hz to 12 kHz, by their centres, at 48 kHz.
    inline constexpr sketch::filter_bank_table<float, 24, 1> q20_24x1{
        {{
            {0x1.acef06p-9f, 0x1.99999ap-5f, 0x1.99999ap-5f, 0x1.ffe92ap-1f, 0x1.acdbe4p-9f},
            {0x1.102cd6p-8f, 0x1.99999ap-5f, 0x1.99999ap-5f, 0x1.ffe286p-1f, 0x1.101d2ap-8f},
            {0x1.59697cp-8f, 0x1.99999ap-5f, 0x1.99999ap-5f, 0x1.ffd9d2p-1f, 0x1.594fbap-8f},
            {0x1.b65b3ap-8f, 0x1.99999ap-5f, 0x1.99999ap-5f, 0x1.ffce5p-1f, 0x1.b630bp-8f},
            {0x1.1627fap-7f, 0x1.99999ap-5f, 0x1.99999ap-5f, 0x1.ffbef4p-1f, 0x1.1604a4p-7f},
            {0x1.61019ep-7f, 0x1.99999ap-5f, 0x1.99999ap-5f, 0x1.ffaa3ep-1f, 0x1.60c67ep-7f},
            {0x1.c00092p-7f, 0x1.99999ap-5f, 0x1.99999ap-5f, 0x1.ff8e02p-1f, 0x1.bf9cd4p-7f},
            {0x1.1c48fcp-6f, 0x1.99999ap-5f, 0x1.99999ap-5f, 0x1.ff6702p-1f, 0x1.1bf40ap-6f},
            {0x1.68cd26p-6f, 0x1.99999ap-5f, 0x1.99999ap-5f, 0x1.ff307p-1f, 0x1.683ae2p-6f},
            {0x1.c9ede4p-6f, 0x1.99999ap-5f, 0x1.99999ap-5f, 0x1.fee30ep-1f, 0x1.c8ef0ap-6f},
            {0x1.229e9cp-5f, 0x1.99999ap-5f, 0x1.99999ap-5f, 0x1.fe73cp-1f, 0x1.21bdbp-5f},
            {0x1.70e9a4p-5f, 0x1.99999ap-5f, 0x1.99999ap-5f, 0x1.fdd174p-1f, 0x1.6f573p-5f},
            {0x1.d45f32p-5f, 0x1.99999ap-5f, 0x1.99999ap-5f, 0x1.fce1bcp-1f, 0x1.d184f4p-5f},
            {0x1.2965bap-4f, 0x1.99999ap-5f, 0x1.99999ap-5f, 0x1.fb7b7cp-1f, 0x1.26c5f6p-4f},
            {0x1.79d31ep-4f, 0x1.99999ap-5f, 0x1.99999ap-5f, 0x1.f95e82p-1f, 0x1.74ee78p-4f},
            {0x1.e0518ep-4f, 0x1.99999ap-5f, 0x1.99999ap-5f, 0x1.f6268cp-1f, 0x1.d7142p-4f},
            {0x1.31a23cp-3f, 0x1.99999ap-5f, 0x1.99999ap-5f, 0x1.f1376p-1f, 0x1.28cf0ap-3f},
            {0x1.85a1cep-3f, 0x1.99999ap-5f, 0x1.99999ap-5f, 0x1.e99ee2p-1f, 0x1.7499f2p-3f},
            {0x1.f21ef6p-3f, 0x1.99999ap-5f, 0x1.99999ap-5f, 0x1.ddea6cp-1f, 0x1.d0f5eap-3f},
            {0x1.3fe472p-2f, 0x1.99999ap-5f, 0x1.99999ap-5f, 0x1.cbee5ap-1f, 0x1.1f5c38p-2f},
            {0x1.9e116ap-2f, 0x1.99999ap-5f, 0x1.99999ap-5f, 0x1.b08828p-1f, 0x1.5dcccep-2f},
            {0x1.0f8e64p-1f, 0x1.99999ap-5f, 0x1.99999ap-5f, 0x1.877d52p-1f, 0x1.9f476ap-2f},
            {0x1.6ca6eap-1f, 0x1.99999ap-5f, 0x1.99999ap-5f, 0x1.4bda3p-1f, 0x1.d8b29cp-2f},
            {0x1p+0f, 0x1.99999ap-5f, 0x1.99999ap-5f, 0x1.f3832p-2f, 0x1.f3832p-2f},
        }},
        {0x1.7f39dcp+11f, 0x1.7cb974p+11f, 1013161, 86835, 0x1.529e02p-114f}};

    /// The meter's coefficient for F, 125 ms at 48 kHz.
    inline constexpr float meter_fast = 0x1.5d7f08p-13f;

} // namespace shapes

#endif // SKETCH_BENCH_BANK_TABLES_H

// Copyright 2026 Timothy Place
//
// Throwaway: written by make_scenarios.py.

#if TB_SCENARIO == 0 // go_iir_down3_super_economy_f32
using stage_t = sketch::down3<float, 2, catenae::super_economy, 1>;
constexpr std::size_t k_frames = 96;
#elif TB_SCENARIO == 1 // go_fir_down3_super_economy_f32
using stage_t = catenae::down3<float, 2, catenae::super_economy>;
constexpr std::size_t k_frames = 96;
#elif TB_SCENARIO == 2 // go_iirguard_down3_super_economy_f32
using stage_t = catenae::chain<sketch::down3<float, 2, catenae::super_economy, 1>, catenae::guard_band<float, 2, catenae::half_band_kind::nonlinear, catenae::super_economy>>;
constexpr std::size_t k_frames = 96;
#elif TB_SCENARIO == 3 // cas_down6_32_super_economy_f32
using stage_t = catenae::chain<sketch::down3<float, 2, catenae::super_economy, 2>, catenae::iir_down2<float, 2, catenae::super_economy, 1>>;
constexpr std::size_t k_frames = 192;
#elif TB_SCENARIO == 4 // cas_down6_23_super_economy_f32
using stage_t = catenae::chain<catenae::iir_down2<float, 2, catenae::super_economy, 2>, sketch::down3<float, 2, catenae::super_economy, 1>>;
constexpr std::size_t k_frames = 192;
#elif TB_SCENARIO == 5 // cas_down12_322_super_economy_f32
using stage_t = catenae::chain<sketch::down3<float, 2, catenae::super_economy, 4>, catenae::iir_down2<float, 2, catenae::super_economy, 2>, catenae::iir_down2<float, 2, catenae::super_economy, 1>>;
constexpr std::size_t k_frames = 384;
#elif TB_SCENARIO == 6 // cas_down12_232_super_economy_f32
using stage_t = catenae::chain<catenae::iir_down2<float, 2, catenae::super_economy, 8>, sketch::down3<float, 2, catenae::super_economy, 2>, catenae::iir_down2<float, 2, catenae::super_economy, 1>>;
constexpr std::size_t k_frames = 384;
#elif TB_SCENARIO == 7 // cas_down12_223_super_economy_f32
using stage_t = catenae::chain<catenae::iir_down2<float, 2, catenae::super_economy, 8>, catenae::iir_down2<float, 2, catenae::super_economy, 2>, sketch::down3<float, 2, catenae::super_economy, 1>>;
constexpr std::size_t k_frames = 384;
#elif TB_SCENARIO == 8 // cas_down24_3222_super_economy_f32
using stage_t = catenae::chain<sketch::down3<float, 2, catenae::super_economy, 8>, catenae::iir_down2<float, 2, catenae::super_economy, 4>, catenae::iir_down2<float, 2, catenae::super_economy, 2>, catenae::iir_down2<float, 2, catenae::super_economy, 1>>;
constexpr std::size_t k_frames = 768;
#elif TB_SCENARIO == 9 // cas_down24_2322_super_economy_f32
using stage_t = catenae::chain<catenae::iir_down2<float, 2, catenae::super_economy, 8>, sketch::down3<float, 2, catenae::super_economy, 4>, catenae::iir_down2<float, 2, catenae::super_economy, 2>, catenae::iir_down2<float, 2, catenae::super_economy, 1>>;
constexpr std::size_t k_frames = 768;
#elif TB_SCENARIO == 10 // cas_down24_2232_super_economy_f32
using stage_t = catenae::chain<catenae::iir_down2<float, 2, catenae::super_economy, 8>, catenae::iir_down2<float, 2, catenae::super_economy, 8>, sketch::down3<float, 2, catenae::super_economy, 2>, catenae::iir_down2<float, 2, catenae::super_economy, 1>>;
constexpr std::size_t k_frames = 768;
#elif TB_SCENARIO == 11 // cas_down24_2223_super_economy_f32
using stage_t = catenae::chain<catenae::iir_down2<float, 2, catenae::super_economy, 8>, catenae::iir_down2<float, 2, catenae::super_economy, 8>, catenae::iir_down2<float, 2, catenae::super_economy, 2>, sketch::down3<float, 2, catenae::super_economy, 1>>;
constexpr std::size_t k_frames = 768;
#elif TB_SCENARIO == 12 // go_iir_up3_super_economy_f32
using stage_t = sketch::up3<float, 2, catenae::super_economy, 1>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 13 // go_fir_up3_super_economy_f32
using stage_t = catenae::up3<float, 2, catenae::super_economy>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 14 // go_iirguard_up3_super_economy_f32
using stage_t = catenae::chain<catenae::guard_band<float, 2, catenae::half_band_kind::nonlinear, catenae::super_economy>, sketch::up3<float, 2, catenae::super_economy, 1>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 15 // cas_up6_32_super_economy_f32
using stage_t = catenae::chain<catenae::iir_up2<float, 2, catenae::super_economy, 1>, sketch::up3<float, 2, catenae::super_economy, 2>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 16 // cas_up6_23_super_economy_f32
using stage_t = catenae::chain<sketch::up3<float, 2, catenae::super_economy, 1>, catenae::iir_up2<float, 2, catenae::super_economy, 2>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 17 // cas_up12_322_super_economy_f32
using stage_t = catenae::chain<catenae::iir_up2<float, 2, catenae::super_economy, 1>, catenae::iir_up2<float, 2, catenae::super_economy, 2>, sketch::up3<float, 2, catenae::super_economy, 4>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 18 // cas_up12_232_super_economy_f32
using stage_t = catenae::chain<catenae::iir_up2<float, 2, catenae::super_economy, 1>, sketch::up3<float, 2, catenae::super_economy, 2>, catenae::iir_up2<float, 2, catenae::super_economy, 8>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 19 // cas_up12_223_super_economy_f32
using stage_t = catenae::chain<sketch::up3<float, 2, catenae::super_economy, 1>, catenae::iir_up2<float, 2, catenae::super_economy, 2>, catenae::iir_up2<float, 2, catenae::super_economy, 8>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 20 // cas_up24_3222_super_economy_f32
using stage_t = catenae::chain<catenae::iir_up2<float, 2, catenae::super_economy, 1>, catenae::iir_up2<float, 2, catenae::super_economy, 2>, catenae::iir_up2<float, 2, catenae::super_economy, 4>, sketch::up3<float, 2, catenae::super_economy, 8>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 21 // cas_up24_2322_super_economy_f32
using stage_t = catenae::chain<catenae::iir_up2<float, 2, catenae::super_economy, 1>, catenae::iir_up2<float, 2, catenae::super_economy, 2>, sketch::up3<float, 2, catenae::super_economy, 4>, catenae::iir_up2<float, 2, catenae::super_economy, 8>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 22 // cas_up24_2232_super_economy_f32
using stage_t = catenae::chain<catenae::iir_up2<float, 2, catenae::super_economy, 1>, sketch::up3<float, 2, catenae::super_economy, 2>, catenae::iir_up2<float, 2, catenae::super_economy, 8>, catenae::iir_up2<float, 2, catenae::super_economy, 8>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 23 // cas_up24_2223_super_economy_f32
using stage_t = catenae::chain<sketch::up3<float, 2, catenae::super_economy, 1>, catenae::iir_up2<float, 2, catenae::super_economy, 2>, catenae::iir_up2<float, 2, catenae::super_economy, 8>, catenae::iir_up2<float, 2, catenae::super_economy, 8>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 24 // go_iir_down3_super_economy_q15
using stage_t = sketch::down3<catenae::q15, 2, catenae::super_economy, 1>;
constexpr std::size_t k_frames = 96;
#elif TB_SCENARIO == 25 // go_fir_down3_super_economy_q15
using stage_t = catenae::down3<catenae::q15, 2, catenae::super_economy>;
constexpr std::size_t k_frames = 96;
#elif TB_SCENARIO == 26 // go_iirguard_down3_super_economy_q15
using stage_t = catenae::chain<sketch::down3<catenae::q15, 2, catenae::super_economy, 1>, catenae::guard_band<catenae::q15, 2, catenae::half_band_kind::nonlinear, catenae::super_economy>>;
constexpr std::size_t k_frames = 96;
#elif TB_SCENARIO == 27 // cas_down6_32_super_economy_q15
using stage_t = catenae::chain<sketch::down3<catenae::q15, 2, catenae::super_economy, 2>, catenae::iir_down2<catenae::q15, 2, catenae::super_economy, 1>>;
constexpr std::size_t k_frames = 192;
#elif TB_SCENARIO == 28 // cas_down6_23_super_economy_q15
using stage_t = catenae::chain<catenae::iir_down2<catenae::q15, 2, catenae::super_economy, 2>, sketch::down3<catenae::q15, 2, catenae::super_economy, 1>>;
constexpr std::size_t k_frames = 192;
#elif TB_SCENARIO == 29 // cas_down12_322_super_economy_q15
using stage_t = catenae::chain<sketch::down3<catenae::q15, 2, catenae::super_economy, 4>, catenae::iir_down2<catenae::q15, 2, catenae::super_economy, 2>, catenae::iir_down2<catenae::q15, 2, catenae::super_economy, 1>>;
constexpr std::size_t k_frames = 384;
#elif TB_SCENARIO == 30 // cas_down12_232_super_economy_q15
using stage_t = catenae::chain<catenae::iir_down2<catenae::q15, 2, catenae::super_economy, 8>, sketch::down3<catenae::q15, 2, catenae::super_economy, 2>, catenae::iir_down2<catenae::q15, 2, catenae::super_economy, 1>>;
constexpr std::size_t k_frames = 384;
#elif TB_SCENARIO == 31 // cas_down12_223_super_economy_q15
using stage_t = catenae::chain<catenae::iir_down2<catenae::q15, 2, catenae::super_economy, 8>, catenae::iir_down2<catenae::q15, 2, catenae::super_economy, 2>, sketch::down3<catenae::q15, 2, catenae::super_economy, 1>>;
constexpr std::size_t k_frames = 384;
#elif TB_SCENARIO == 32 // cas_down24_3222_super_economy_q15
using stage_t = catenae::chain<sketch::down3<catenae::q15, 2, catenae::super_economy, 8>, catenae::iir_down2<catenae::q15, 2, catenae::super_economy, 4>, catenae::iir_down2<catenae::q15, 2, catenae::super_economy, 2>, catenae::iir_down2<catenae::q15, 2, catenae::super_economy, 1>>;
constexpr std::size_t k_frames = 768;
#elif TB_SCENARIO == 33 // cas_down24_2322_super_economy_q15
using stage_t = catenae::chain<catenae::iir_down2<catenae::q15, 2, catenae::super_economy, 8>, sketch::down3<catenae::q15, 2, catenae::super_economy, 4>, catenae::iir_down2<catenae::q15, 2, catenae::super_economy, 2>, catenae::iir_down2<catenae::q15, 2, catenae::super_economy, 1>>;
constexpr std::size_t k_frames = 768;
#elif TB_SCENARIO == 34 // cas_down24_2232_super_economy_q15
using stage_t = catenae::chain<catenae::iir_down2<catenae::q15, 2, catenae::super_economy, 8>, catenae::iir_down2<catenae::q15, 2, catenae::super_economy, 8>, sketch::down3<catenae::q15, 2, catenae::super_economy, 2>, catenae::iir_down2<catenae::q15, 2, catenae::super_economy, 1>>;
constexpr std::size_t k_frames = 768;
#elif TB_SCENARIO == 35 // cas_down24_2223_super_economy_q15
using stage_t = catenae::chain<catenae::iir_down2<catenae::q15, 2, catenae::super_economy, 8>, catenae::iir_down2<catenae::q15, 2, catenae::super_economy, 8>, catenae::iir_down2<catenae::q15, 2, catenae::super_economy, 2>, sketch::down3<catenae::q15, 2, catenae::super_economy, 1>>;
constexpr std::size_t k_frames = 768;
#elif TB_SCENARIO == 36 // go_iir_up3_super_economy_q15
using stage_t = sketch::up3<catenae::q15, 2, catenae::super_economy, 1>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 37 // go_fir_up3_super_economy_q15
using stage_t = catenae::up3<catenae::q15, 2, catenae::super_economy>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 38 // go_iirguard_up3_super_economy_q15
using stage_t = catenae::chain<catenae::guard_band<catenae::q15, 2, catenae::half_band_kind::nonlinear, catenae::super_economy>, sketch::up3<catenae::q15, 2, catenae::super_economy, 1>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 39 // cas_up6_32_super_economy_q15
using stage_t = catenae::chain<catenae::iir_up2<catenae::q15, 2, catenae::super_economy, 1>, sketch::up3<catenae::q15, 2, catenae::super_economy, 2>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 40 // cas_up6_23_super_economy_q15
using stage_t = catenae::chain<sketch::up3<catenae::q15, 2, catenae::super_economy, 1>, catenae::iir_up2<catenae::q15, 2, catenae::super_economy, 2>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 41 // cas_up12_322_super_economy_q15
using stage_t = catenae::chain<catenae::iir_up2<catenae::q15, 2, catenae::super_economy, 1>, catenae::iir_up2<catenae::q15, 2, catenae::super_economy, 2>, sketch::up3<catenae::q15, 2, catenae::super_economy, 4>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 42 // cas_up12_232_super_economy_q15
using stage_t = catenae::chain<catenae::iir_up2<catenae::q15, 2, catenae::super_economy, 1>, sketch::up3<catenae::q15, 2, catenae::super_economy, 2>, catenae::iir_up2<catenae::q15, 2, catenae::super_economy, 8>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 43 // cas_up12_223_super_economy_q15
using stage_t = catenae::chain<sketch::up3<catenae::q15, 2, catenae::super_economy, 1>, catenae::iir_up2<catenae::q15, 2, catenae::super_economy, 2>, catenae::iir_up2<catenae::q15, 2, catenae::super_economy, 8>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 44 // cas_up24_3222_super_economy_q15
using stage_t = catenae::chain<catenae::iir_up2<catenae::q15, 2, catenae::super_economy, 1>, catenae::iir_up2<catenae::q15, 2, catenae::super_economy, 2>, catenae::iir_up2<catenae::q15, 2, catenae::super_economy, 4>, sketch::up3<catenae::q15, 2, catenae::super_economy, 8>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 45 // cas_up24_2322_super_economy_q15
using stage_t = catenae::chain<catenae::iir_up2<catenae::q15, 2, catenae::super_economy, 1>, catenae::iir_up2<catenae::q15, 2, catenae::super_economy, 2>, sketch::up3<catenae::q15, 2, catenae::super_economy, 4>, catenae::iir_up2<catenae::q15, 2, catenae::super_economy, 8>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 46 // cas_up24_2232_super_economy_q15
using stage_t = catenae::chain<catenae::iir_up2<catenae::q15, 2, catenae::super_economy, 1>, sketch::up3<catenae::q15, 2, catenae::super_economy, 2>, catenae::iir_up2<catenae::q15, 2, catenae::super_economy, 8>, catenae::iir_up2<catenae::q15, 2, catenae::super_economy, 8>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 47 // cas_up24_2223_super_economy_q15
using stage_t = catenae::chain<sketch::up3<catenae::q15, 2, catenae::super_economy, 1>, catenae::iir_up2<catenae::q15, 2, catenae::super_economy, 2>, catenae::iir_up2<catenae::q15, 2, catenae::super_economy, 8>, catenae::iir_up2<catenae::q15, 2, catenae::super_economy, 8>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 48 // go_iir_down3_economy_f32
using stage_t = sketch::down3<float, 2, catenae::economy, 1>;
constexpr std::size_t k_frames = 96;
#elif TB_SCENARIO == 49 // go_fir_down3_economy_f32
using stage_t = catenae::down3<float, 2, catenae::economy>;
constexpr std::size_t k_frames = 96;
#elif TB_SCENARIO == 50 // go_iirguard_down3_economy_f32
using stage_t = catenae::chain<sketch::down3<float, 2, catenae::economy, 1>, catenae::guard_band<float, 2, catenae::half_band_kind::nonlinear, catenae::economy>>;
constexpr std::size_t k_frames = 96;
#elif TB_SCENARIO == 51 // cas_down6_32_economy_f32
using stage_t = catenae::chain<sketch::down3<float, 2, catenae::economy, 2>, catenae::iir_down2<float, 2, catenae::economy, 1>>;
constexpr std::size_t k_frames = 192;
#elif TB_SCENARIO == 52 // cas_down6_23_economy_f32
using stage_t = catenae::chain<catenae::iir_down2<float, 2, catenae::economy, 2>, sketch::down3<float, 2, catenae::economy, 1>>;
constexpr std::size_t k_frames = 192;
#elif TB_SCENARIO == 53 // cas_down12_322_economy_f32
using stage_t = catenae::chain<sketch::down3<float, 2, catenae::economy, 4>, catenae::iir_down2<float, 2, catenae::economy, 2>, catenae::iir_down2<float, 2, catenae::economy, 1>>;
constexpr std::size_t k_frames = 384;
#elif TB_SCENARIO == 54 // cas_down12_232_economy_f32
using stage_t = catenae::chain<catenae::iir_down2<float, 2, catenae::economy, 8>, sketch::down3<float, 2, catenae::economy, 2>, catenae::iir_down2<float, 2, catenae::economy, 1>>;
constexpr std::size_t k_frames = 384;
#elif TB_SCENARIO == 55 // cas_down12_223_economy_f32
using stage_t = catenae::chain<catenae::iir_down2<float, 2, catenae::economy, 8>, catenae::iir_down2<float, 2, catenae::economy, 2>, sketch::down3<float, 2, catenae::economy, 1>>;
constexpr std::size_t k_frames = 384;
#elif TB_SCENARIO == 56 // cas_down24_3222_economy_f32
using stage_t = catenae::chain<sketch::down3<float, 2, catenae::economy, 8>, catenae::iir_down2<float, 2, catenae::economy, 4>, catenae::iir_down2<float, 2, catenae::economy, 2>, catenae::iir_down2<float, 2, catenae::economy, 1>>;
constexpr std::size_t k_frames = 768;
#elif TB_SCENARIO == 57 // cas_down24_2322_economy_f32
using stage_t = catenae::chain<catenae::iir_down2<float, 2, catenae::economy, 8>, sketch::down3<float, 2, catenae::economy, 4>, catenae::iir_down2<float, 2, catenae::economy, 2>, catenae::iir_down2<float, 2, catenae::economy, 1>>;
constexpr std::size_t k_frames = 768;
#elif TB_SCENARIO == 58 // cas_down24_2232_economy_f32
using stage_t = catenae::chain<catenae::iir_down2<float, 2, catenae::economy, 8>, catenae::iir_down2<float, 2, catenae::economy, 8>, sketch::down3<float, 2, catenae::economy, 2>, catenae::iir_down2<float, 2, catenae::economy, 1>>;
constexpr std::size_t k_frames = 768;
#elif TB_SCENARIO == 59 // cas_down24_2223_economy_f32
using stage_t = catenae::chain<catenae::iir_down2<float, 2, catenae::economy, 8>, catenae::iir_down2<float, 2, catenae::economy, 8>, catenae::iir_down2<float, 2, catenae::economy, 2>, sketch::down3<float, 2, catenae::economy, 1>>;
constexpr std::size_t k_frames = 768;
#elif TB_SCENARIO == 60 // go_iir_up3_economy_f32
using stage_t = sketch::up3<float, 2, catenae::economy, 1>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 61 // go_fir_up3_economy_f32
using stage_t = catenae::up3<float, 2, catenae::economy>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 62 // go_iirguard_up3_economy_f32
using stage_t = catenae::chain<catenae::guard_band<float, 2, catenae::half_band_kind::nonlinear, catenae::economy>, sketch::up3<float, 2, catenae::economy, 1>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 63 // cas_up6_32_economy_f32
using stage_t = catenae::chain<catenae::iir_up2<float, 2, catenae::economy, 1>, sketch::up3<float, 2, catenae::economy, 2>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 64 // cas_up6_23_economy_f32
using stage_t = catenae::chain<sketch::up3<float, 2, catenae::economy, 1>, catenae::iir_up2<float, 2, catenae::economy, 2>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 65 // cas_up12_322_economy_f32
using stage_t = catenae::chain<catenae::iir_up2<float, 2, catenae::economy, 1>, catenae::iir_up2<float, 2, catenae::economy, 2>, sketch::up3<float, 2, catenae::economy, 4>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 66 // cas_up12_232_economy_f32
using stage_t = catenae::chain<catenae::iir_up2<float, 2, catenae::economy, 1>, sketch::up3<float, 2, catenae::economy, 2>, catenae::iir_up2<float, 2, catenae::economy, 8>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 67 // cas_up12_223_economy_f32
using stage_t = catenae::chain<sketch::up3<float, 2, catenae::economy, 1>, catenae::iir_up2<float, 2, catenae::economy, 2>, catenae::iir_up2<float, 2, catenae::economy, 8>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 68 // cas_up24_3222_economy_f32
using stage_t = catenae::chain<catenae::iir_up2<float, 2, catenae::economy, 1>, catenae::iir_up2<float, 2, catenae::economy, 2>, catenae::iir_up2<float, 2, catenae::economy, 4>, sketch::up3<float, 2, catenae::economy, 8>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 69 // cas_up24_2322_economy_f32
using stage_t = catenae::chain<catenae::iir_up2<float, 2, catenae::economy, 1>, catenae::iir_up2<float, 2, catenae::economy, 2>, sketch::up3<float, 2, catenae::economy, 4>, catenae::iir_up2<float, 2, catenae::economy, 8>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 70 // cas_up24_2232_economy_f32
using stage_t = catenae::chain<catenae::iir_up2<float, 2, catenae::economy, 1>, sketch::up3<float, 2, catenae::economy, 2>, catenae::iir_up2<float, 2, catenae::economy, 8>, catenae::iir_up2<float, 2, catenae::economy, 8>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 71 // cas_up24_2223_economy_f32
using stage_t = catenae::chain<sketch::up3<float, 2, catenae::economy, 1>, catenae::iir_up2<float, 2, catenae::economy, 2>, catenae::iir_up2<float, 2, catenae::economy, 8>, catenae::iir_up2<float, 2, catenae::economy, 8>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 72 // go_iir_down3_economy_q15
using stage_t = sketch::down3<catenae::q15, 2, catenae::economy, 1>;
constexpr std::size_t k_frames = 96;
#elif TB_SCENARIO == 73 // go_fir_down3_economy_q15
using stage_t = catenae::down3<catenae::q15, 2, catenae::economy>;
constexpr std::size_t k_frames = 96;
#elif TB_SCENARIO == 74 // go_iirguard_down3_economy_q15
using stage_t = catenae::chain<sketch::down3<catenae::q15, 2, catenae::economy, 1>, catenae::guard_band<catenae::q15, 2, catenae::half_band_kind::nonlinear, catenae::economy>>;
constexpr std::size_t k_frames = 96;
#elif TB_SCENARIO == 75 // cas_down6_32_economy_q15
using stage_t = catenae::chain<sketch::down3<catenae::q15, 2, catenae::economy, 2>, catenae::iir_down2<catenae::q15, 2, catenae::economy, 1>>;
constexpr std::size_t k_frames = 192;
#elif TB_SCENARIO == 76 // cas_down6_23_economy_q15
using stage_t = catenae::chain<catenae::iir_down2<catenae::q15, 2, catenae::economy, 2>, sketch::down3<catenae::q15, 2, catenae::economy, 1>>;
constexpr std::size_t k_frames = 192;
#elif TB_SCENARIO == 77 // cas_down12_322_economy_q15
using stage_t = catenae::chain<sketch::down3<catenae::q15, 2, catenae::economy, 4>, catenae::iir_down2<catenae::q15, 2, catenae::economy, 2>, catenae::iir_down2<catenae::q15, 2, catenae::economy, 1>>;
constexpr std::size_t k_frames = 384;
#elif TB_SCENARIO == 78 // cas_down12_232_economy_q15
using stage_t = catenae::chain<catenae::iir_down2<catenae::q15, 2, catenae::economy, 8>, sketch::down3<catenae::q15, 2, catenae::economy, 2>, catenae::iir_down2<catenae::q15, 2, catenae::economy, 1>>;
constexpr std::size_t k_frames = 384;
#elif TB_SCENARIO == 79 // cas_down12_223_economy_q15
using stage_t = catenae::chain<catenae::iir_down2<catenae::q15, 2, catenae::economy, 8>, catenae::iir_down2<catenae::q15, 2, catenae::economy, 2>, sketch::down3<catenae::q15, 2, catenae::economy, 1>>;
constexpr std::size_t k_frames = 384;
#elif TB_SCENARIO == 80 // cas_down24_3222_economy_q15
using stage_t = catenae::chain<sketch::down3<catenae::q15, 2, catenae::economy, 8>, catenae::iir_down2<catenae::q15, 2, catenae::economy, 4>, catenae::iir_down2<catenae::q15, 2, catenae::economy, 2>, catenae::iir_down2<catenae::q15, 2, catenae::economy, 1>>;
constexpr std::size_t k_frames = 768;
#elif TB_SCENARIO == 81 // cas_down24_2322_economy_q15
using stage_t = catenae::chain<catenae::iir_down2<catenae::q15, 2, catenae::economy, 8>, sketch::down3<catenae::q15, 2, catenae::economy, 4>, catenae::iir_down2<catenae::q15, 2, catenae::economy, 2>, catenae::iir_down2<catenae::q15, 2, catenae::economy, 1>>;
constexpr std::size_t k_frames = 768;
#elif TB_SCENARIO == 82 // cas_down24_2232_economy_q15
using stage_t = catenae::chain<catenae::iir_down2<catenae::q15, 2, catenae::economy, 8>, catenae::iir_down2<catenae::q15, 2, catenae::economy, 8>, sketch::down3<catenae::q15, 2, catenae::economy, 2>, catenae::iir_down2<catenae::q15, 2, catenae::economy, 1>>;
constexpr std::size_t k_frames = 768;
#elif TB_SCENARIO == 83 // cas_down24_2223_economy_q15
using stage_t = catenae::chain<catenae::iir_down2<catenae::q15, 2, catenae::economy, 8>, catenae::iir_down2<catenae::q15, 2, catenae::economy, 8>, catenae::iir_down2<catenae::q15, 2, catenae::economy, 2>, sketch::down3<catenae::q15, 2, catenae::economy, 1>>;
constexpr std::size_t k_frames = 768;
#elif TB_SCENARIO == 84 // go_iir_up3_economy_q15
using stage_t = sketch::up3<catenae::q15, 2, catenae::economy, 1>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 85 // go_fir_up3_economy_q15
using stage_t = catenae::up3<catenae::q15, 2, catenae::economy>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 86 // go_iirguard_up3_economy_q15
using stage_t = catenae::chain<catenae::guard_band<catenae::q15, 2, catenae::half_band_kind::nonlinear, catenae::economy>, sketch::up3<catenae::q15, 2, catenae::economy, 1>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 87 // cas_up6_32_economy_q15
using stage_t = catenae::chain<catenae::iir_up2<catenae::q15, 2, catenae::economy, 1>, sketch::up3<catenae::q15, 2, catenae::economy, 2>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 88 // cas_up6_23_economy_q15
using stage_t = catenae::chain<sketch::up3<catenae::q15, 2, catenae::economy, 1>, catenae::iir_up2<catenae::q15, 2, catenae::economy, 2>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 89 // cas_up12_322_economy_q15
using stage_t = catenae::chain<catenae::iir_up2<catenae::q15, 2, catenae::economy, 1>, catenae::iir_up2<catenae::q15, 2, catenae::economy, 2>, sketch::up3<catenae::q15, 2, catenae::economy, 4>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 90 // cas_up12_232_economy_q15
using stage_t = catenae::chain<catenae::iir_up2<catenae::q15, 2, catenae::economy, 1>, sketch::up3<catenae::q15, 2, catenae::economy, 2>, catenae::iir_up2<catenae::q15, 2, catenae::economy, 8>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 91 // cas_up12_223_economy_q15
using stage_t = catenae::chain<sketch::up3<catenae::q15, 2, catenae::economy, 1>, catenae::iir_up2<catenae::q15, 2, catenae::economy, 2>, catenae::iir_up2<catenae::q15, 2, catenae::economy, 8>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 92 // cas_up24_3222_economy_q15
using stage_t = catenae::chain<catenae::iir_up2<catenae::q15, 2, catenae::economy, 1>, catenae::iir_up2<catenae::q15, 2, catenae::economy, 2>, catenae::iir_up2<catenae::q15, 2, catenae::economy, 4>, sketch::up3<catenae::q15, 2, catenae::economy, 8>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 93 // cas_up24_2322_economy_q15
using stage_t = catenae::chain<catenae::iir_up2<catenae::q15, 2, catenae::economy, 1>, catenae::iir_up2<catenae::q15, 2, catenae::economy, 2>, sketch::up3<catenae::q15, 2, catenae::economy, 4>, catenae::iir_up2<catenae::q15, 2, catenae::economy, 8>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 94 // cas_up24_2232_economy_q15
using stage_t = catenae::chain<catenae::iir_up2<catenae::q15, 2, catenae::economy, 1>, sketch::up3<catenae::q15, 2, catenae::economy, 2>, catenae::iir_up2<catenae::q15, 2, catenae::economy, 8>, catenae::iir_up2<catenae::q15, 2, catenae::economy, 8>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 95 // cas_up24_2223_economy_q15
using stage_t = catenae::chain<sketch::up3<catenae::q15, 2, catenae::economy, 1>, catenae::iir_up2<catenae::q15, 2, catenae::economy, 2>, catenae::iir_up2<catenae::q15, 2, catenae::economy, 8>, catenae::iir_up2<catenae::q15, 2, catenae::economy, 8>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 96 // go_iir_down3_balanced_f32
using stage_t = sketch::down3<float, 2, catenae::balanced, 1>;
constexpr std::size_t k_frames = 96;
#elif TB_SCENARIO == 97 // go_fir_down3_balanced_f32
using stage_t = catenae::down3<float, 2, catenae::balanced>;
constexpr std::size_t k_frames = 96;
#elif TB_SCENARIO == 98 // go_iirguard_down3_balanced_f32
using stage_t = catenae::chain<sketch::down3<float, 2, catenae::balanced, 1>, catenae::guard_band<float, 2, catenae::half_band_kind::nonlinear, catenae::balanced>>;
constexpr std::size_t k_frames = 96;
#elif TB_SCENARIO == 99 // cas_down6_32_balanced_f32
using stage_t = catenae::chain<sketch::down3<float, 2, catenae::balanced, 2>, catenae::iir_down2<float, 2, catenae::balanced, 1>>;
constexpr std::size_t k_frames = 192;
#elif TB_SCENARIO == 100 // cas_down6_23_balanced_f32
using stage_t = catenae::chain<catenae::iir_down2<float, 2, catenae::balanced, 2>, sketch::down3<float, 2, catenae::balanced, 1>>;
constexpr std::size_t k_frames = 192;
#elif TB_SCENARIO == 101 // cas_down12_322_balanced_f32
using stage_t = catenae::chain<sketch::down3<float, 2, catenae::balanced, 4>, catenae::iir_down2<float, 2, catenae::balanced, 2>, catenae::iir_down2<float, 2, catenae::balanced, 1>>;
constexpr std::size_t k_frames = 384;
#elif TB_SCENARIO == 102 // cas_down12_232_balanced_f32
using stage_t = catenae::chain<catenae::iir_down2<float, 2, catenae::balanced, 8>, sketch::down3<float, 2, catenae::balanced, 2>, catenae::iir_down2<float, 2, catenae::balanced, 1>>;
constexpr std::size_t k_frames = 384;
#elif TB_SCENARIO == 103 // cas_down12_223_balanced_f32
using stage_t = catenae::chain<catenae::iir_down2<float, 2, catenae::balanced, 8>, catenae::iir_down2<float, 2, catenae::balanced, 2>, sketch::down3<float, 2, catenae::balanced, 1>>;
constexpr std::size_t k_frames = 384;
#elif TB_SCENARIO == 104 // cas_down24_3222_balanced_f32
using stage_t = catenae::chain<sketch::down3<float, 2, catenae::balanced, 8>, catenae::iir_down2<float, 2, catenae::balanced, 4>, catenae::iir_down2<float, 2, catenae::balanced, 2>, catenae::iir_down2<float, 2, catenae::balanced, 1>>;
constexpr std::size_t k_frames = 768;
#elif TB_SCENARIO == 105 // cas_down24_2322_balanced_f32
using stage_t = catenae::chain<catenae::iir_down2<float, 2, catenae::balanced, 8>, sketch::down3<float, 2, catenae::balanced, 4>, catenae::iir_down2<float, 2, catenae::balanced, 2>, catenae::iir_down2<float, 2, catenae::balanced, 1>>;
constexpr std::size_t k_frames = 768;
#elif TB_SCENARIO == 106 // cas_down24_2232_balanced_f32
using stage_t = catenae::chain<catenae::iir_down2<float, 2, catenae::balanced, 8>, catenae::iir_down2<float, 2, catenae::balanced, 8>, sketch::down3<float, 2, catenae::balanced, 2>, catenae::iir_down2<float, 2, catenae::balanced, 1>>;
constexpr std::size_t k_frames = 768;
#elif TB_SCENARIO == 107 // cas_down24_2223_balanced_f32
using stage_t = catenae::chain<catenae::iir_down2<float, 2, catenae::balanced, 8>, catenae::iir_down2<float, 2, catenae::balanced, 8>, catenae::iir_down2<float, 2, catenae::balanced, 2>, sketch::down3<float, 2, catenae::balanced, 1>>;
constexpr std::size_t k_frames = 768;
#elif TB_SCENARIO == 108 // go_iir_up3_balanced_f32
using stage_t = sketch::up3<float, 2, catenae::balanced, 1>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 109 // go_fir_up3_balanced_f32
using stage_t = catenae::up3<float, 2, catenae::balanced>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 110 // go_iirguard_up3_balanced_f32
using stage_t = catenae::chain<catenae::guard_band<float, 2, catenae::half_band_kind::nonlinear, catenae::balanced>, sketch::up3<float, 2, catenae::balanced, 1>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 111 // cas_up6_32_balanced_f32
using stage_t = catenae::chain<catenae::iir_up2<float, 2, catenae::balanced, 1>, sketch::up3<float, 2, catenae::balanced, 2>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 112 // cas_up6_23_balanced_f32
using stage_t = catenae::chain<sketch::up3<float, 2, catenae::balanced, 1>, catenae::iir_up2<float, 2, catenae::balanced, 2>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 113 // cas_up12_322_balanced_f32
using stage_t = catenae::chain<catenae::iir_up2<float, 2, catenae::balanced, 1>, catenae::iir_up2<float, 2, catenae::balanced, 2>, sketch::up3<float, 2, catenae::balanced, 4>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 114 // cas_up12_232_balanced_f32
using stage_t = catenae::chain<catenae::iir_up2<float, 2, catenae::balanced, 1>, sketch::up3<float, 2, catenae::balanced, 2>, catenae::iir_up2<float, 2, catenae::balanced, 8>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 115 // cas_up12_223_balanced_f32
using stage_t = catenae::chain<sketch::up3<float, 2, catenae::balanced, 1>, catenae::iir_up2<float, 2, catenae::balanced, 2>, catenae::iir_up2<float, 2, catenae::balanced, 8>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 116 // cas_up24_3222_balanced_f32
using stage_t = catenae::chain<catenae::iir_up2<float, 2, catenae::balanced, 1>, catenae::iir_up2<float, 2, catenae::balanced, 2>, catenae::iir_up2<float, 2, catenae::balanced, 4>, sketch::up3<float, 2, catenae::balanced, 8>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 117 // cas_up24_2322_balanced_f32
using stage_t = catenae::chain<catenae::iir_up2<float, 2, catenae::balanced, 1>, catenae::iir_up2<float, 2, catenae::balanced, 2>, sketch::up3<float, 2, catenae::balanced, 4>, catenae::iir_up2<float, 2, catenae::balanced, 8>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 118 // cas_up24_2232_balanced_f32
using stage_t = catenae::chain<catenae::iir_up2<float, 2, catenae::balanced, 1>, sketch::up3<float, 2, catenae::balanced, 2>, catenae::iir_up2<float, 2, catenae::balanced, 8>, catenae::iir_up2<float, 2, catenae::balanced, 8>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 119 // cas_up24_2223_balanced_f32
using stage_t = catenae::chain<sketch::up3<float, 2, catenae::balanced, 1>, catenae::iir_up2<float, 2, catenae::balanced, 2>, catenae::iir_up2<float, 2, catenae::balanced, 8>, catenae::iir_up2<float, 2, catenae::balanced, 8>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 120 // go_iir_down3_balanced_q15
using stage_t = sketch::down3<catenae::q15, 2, catenae::balanced, 1>;
constexpr std::size_t k_frames = 96;
#elif TB_SCENARIO == 121 // go_fir_down3_balanced_q15
using stage_t = catenae::down3<catenae::q15, 2, catenae::balanced>;
constexpr std::size_t k_frames = 96;
#elif TB_SCENARIO == 122 // go_iirguard_down3_balanced_q15
using stage_t = catenae::chain<sketch::down3<catenae::q15, 2, catenae::balanced, 1>, catenae::guard_band<catenae::q15, 2, catenae::half_band_kind::nonlinear, catenae::balanced>>;
constexpr std::size_t k_frames = 96;
#elif TB_SCENARIO == 123 // cas_down6_32_balanced_q15
using stage_t = catenae::chain<sketch::down3<catenae::q15, 2, catenae::balanced, 2>, catenae::iir_down2<catenae::q15, 2, catenae::balanced, 1>>;
constexpr std::size_t k_frames = 192;
#elif TB_SCENARIO == 124 // cas_down6_23_balanced_q15
using stage_t = catenae::chain<catenae::iir_down2<catenae::q15, 2, catenae::balanced, 2>, sketch::down3<catenae::q15, 2, catenae::balanced, 1>>;
constexpr std::size_t k_frames = 192;
#elif TB_SCENARIO == 125 // cas_down12_322_balanced_q15
using stage_t = catenae::chain<sketch::down3<catenae::q15, 2, catenae::balanced, 4>, catenae::iir_down2<catenae::q15, 2, catenae::balanced, 2>, catenae::iir_down2<catenae::q15, 2, catenae::balanced, 1>>;
constexpr std::size_t k_frames = 384;
#elif TB_SCENARIO == 126 // cas_down12_232_balanced_q15
using stage_t = catenae::chain<catenae::iir_down2<catenae::q15, 2, catenae::balanced, 8>, sketch::down3<catenae::q15, 2, catenae::balanced, 2>, catenae::iir_down2<catenae::q15, 2, catenae::balanced, 1>>;
constexpr std::size_t k_frames = 384;
#elif TB_SCENARIO == 127 // cas_down12_223_balanced_q15
using stage_t = catenae::chain<catenae::iir_down2<catenae::q15, 2, catenae::balanced, 8>, catenae::iir_down2<catenae::q15, 2, catenae::balanced, 2>, sketch::down3<catenae::q15, 2, catenae::balanced, 1>>;
constexpr std::size_t k_frames = 384;
#elif TB_SCENARIO == 128 // cas_down24_3222_balanced_q15
using stage_t = catenae::chain<sketch::down3<catenae::q15, 2, catenae::balanced, 8>, catenae::iir_down2<catenae::q15, 2, catenae::balanced, 4>, catenae::iir_down2<catenae::q15, 2, catenae::balanced, 2>, catenae::iir_down2<catenae::q15, 2, catenae::balanced, 1>>;
constexpr std::size_t k_frames = 768;
#elif TB_SCENARIO == 129 // cas_down24_2322_balanced_q15
using stage_t = catenae::chain<catenae::iir_down2<catenae::q15, 2, catenae::balanced, 8>, sketch::down3<catenae::q15, 2, catenae::balanced, 4>, catenae::iir_down2<catenae::q15, 2, catenae::balanced, 2>, catenae::iir_down2<catenae::q15, 2, catenae::balanced, 1>>;
constexpr std::size_t k_frames = 768;
#elif TB_SCENARIO == 130 // cas_down24_2232_balanced_q15
using stage_t = catenae::chain<catenae::iir_down2<catenae::q15, 2, catenae::balanced, 8>, catenae::iir_down2<catenae::q15, 2, catenae::balanced, 8>, sketch::down3<catenae::q15, 2, catenae::balanced, 2>, catenae::iir_down2<catenae::q15, 2, catenae::balanced, 1>>;
constexpr std::size_t k_frames = 768;
#elif TB_SCENARIO == 131 // cas_down24_2223_balanced_q15
using stage_t = catenae::chain<catenae::iir_down2<catenae::q15, 2, catenae::balanced, 8>, catenae::iir_down2<catenae::q15, 2, catenae::balanced, 8>, catenae::iir_down2<catenae::q15, 2, catenae::balanced, 2>, sketch::down3<catenae::q15, 2, catenae::balanced, 1>>;
constexpr std::size_t k_frames = 768;
#elif TB_SCENARIO == 132 // go_iir_up3_balanced_q15
using stage_t = sketch::up3<catenae::q15, 2, catenae::balanced, 1>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 133 // go_fir_up3_balanced_q15
using stage_t = catenae::up3<catenae::q15, 2, catenae::balanced>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 134 // go_iirguard_up3_balanced_q15
using stage_t = catenae::chain<catenae::guard_band<catenae::q15, 2, catenae::half_band_kind::nonlinear, catenae::balanced>, sketch::up3<catenae::q15, 2, catenae::balanced, 1>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 135 // cas_up6_32_balanced_q15
using stage_t = catenae::chain<catenae::iir_up2<catenae::q15, 2, catenae::balanced, 1>, sketch::up3<catenae::q15, 2, catenae::balanced, 2>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 136 // cas_up6_23_balanced_q15
using stage_t = catenae::chain<sketch::up3<catenae::q15, 2, catenae::balanced, 1>, catenae::iir_up2<catenae::q15, 2, catenae::balanced, 2>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 137 // cas_up12_322_balanced_q15
using stage_t = catenae::chain<catenae::iir_up2<catenae::q15, 2, catenae::balanced, 1>, catenae::iir_up2<catenae::q15, 2, catenae::balanced, 2>, sketch::up3<catenae::q15, 2, catenae::balanced, 4>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 138 // cas_up12_232_balanced_q15
using stage_t = catenae::chain<catenae::iir_up2<catenae::q15, 2, catenae::balanced, 1>, sketch::up3<catenae::q15, 2, catenae::balanced, 2>, catenae::iir_up2<catenae::q15, 2, catenae::balanced, 8>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 139 // cas_up12_223_balanced_q15
using stage_t = catenae::chain<sketch::up3<catenae::q15, 2, catenae::balanced, 1>, catenae::iir_up2<catenae::q15, 2, catenae::balanced, 2>, catenae::iir_up2<catenae::q15, 2, catenae::balanced, 8>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 140 // cas_up24_3222_balanced_q15
using stage_t = catenae::chain<catenae::iir_up2<catenae::q15, 2, catenae::balanced, 1>, catenae::iir_up2<catenae::q15, 2, catenae::balanced, 2>, catenae::iir_up2<catenae::q15, 2, catenae::balanced, 4>, sketch::up3<catenae::q15, 2, catenae::balanced, 8>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 141 // cas_up24_2322_balanced_q15
using stage_t = catenae::chain<catenae::iir_up2<catenae::q15, 2, catenae::balanced, 1>, catenae::iir_up2<catenae::q15, 2, catenae::balanced, 2>, sketch::up3<catenae::q15, 2, catenae::balanced, 4>, catenae::iir_up2<catenae::q15, 2, catenae::balanced, 8>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 142 // cas_up24_2232_balanced_q15
using stage_t = catenae::chain<catenae::iir_up2<catenae::q15, 2, catenae::balanced, 1>, sketch::up3<catenae::q15, 2, catenae::balanced, 2>, catenae::iir_up2<catenae::q15, 2, catenae::balanced, 8>, catenae::iir_up2<catenae::q15, 2, catenae::balanced, 8>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 143 // cas_up24_2223_balanced_q15
using stage_t = catenae::chain<sketch::up3<catenae::q15, 2, catenae::balanced, 1>, catenae::iir_up2<catenae::q15, 2, catenae::balanced, 2>, catenae::iir_up2<catenae::q15, 2, catenae::balanced, 8>, catenae::iir_up2<catenae::q15, 2, catenae::balanced, 8>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 144 // go_iir_down3_transparent_f32
using stage_t = sketch::down3<float, 2, catenae::transparent, 1>;
constexpr std::size_t k_frames = 96;
#elif TB_SCENARIO == 145 // go_fir_down3_transparent_f32
using stage_t = catenae::down3<float, 2, catenae::transparent>;
constexpr std::size_t k_frames = 96;
#elif TB_SCENARIO == 146 // go_iirguard_down3_transparent_f32
using stage_t = catenae::chain<sketch::down3<float, 2, catenae::transparent, 1>, catenae::guard_band<float, 2, catenae::half_band_kind::nonlinear, catenae::transparent>>;
constexpr std::size_t k_frames = 96;
#elif TB_SCENARIO == 147 // cas_down6_32_transparent_f32
using stage_t = catenae::chain<sketch::down3<float, 2, catenae::transparent, 2>, catenae::iir_down2<float, 2, catenae::transparent, 1>>;
constexpr std::size_t k_frames = 192;
#elif TB_SCENARIO == 148 // cas_down6_23_transparent_f32
using stage_t = catenae::chain<catenae::iir_down2<float, 2, catenae::transparent, 4>, sketch::down3<float, 2, catenae::transparent, 1>>;
constexpr std::size_t k_frames = 192;
#elif TB_SCENARIO == 149 // cas_down12_322_transparent_f32
using stage_t = catenae::chain<sketch::down3<float, 2, catenae::transparent, 4>, catenae::iir_down2<float, 2, catenae::transparent, 2>, catenae::iir_down2<float, 2, catenae::transparent, 1>>;
constexpr std::size_t k_frames = 384;
#elif TB_SCENARIO == 150 // cas_down12_232_transparent_f32
using stage_t = catenae::chain<catenae::iir_down2<float, 2, catenae::transparent, 4>, sketch::down3<float, 2, catenae::transparent, 2>, catenae::iir_down2<float, 2, catenae::transparent, 1>>;
constexpr std::size_t k_frames = 384;
#elif TB_SCENARIO == 151 // cas_down12_223_transparent_f32
using stage_t = catenae::chain<catenae::iir_down2<float, 2, catenae::transparent, 4>, catenae::iir_down2<float, 2, catenae::transparent, 4>, sketch::down3<float, 2, catenae::transparent, 1>>;
constexpr std::size_t k_frames = 384;
#elif TB_SCENARIO == 152 // cas_down24_3222_transparent_f32
using stage_t = catenae::chain<sketch::down3<float, 2, catenae::transparent, 8>, catenae::iir_down2<float, 2, catenae::transparent, 4>, catenae::iir_down2<float, 2, catenae::transparent, 2>, catenae::iir_down2<float, 2, catenae::transparent, 1>>;
constexpr std::size_t k_frames = 768;
#elif TB_SCENARIO == 153 // cas_down24_2322_transparent_f32
using stage_t = catenae::chain<catenae::iir_down2<float, 2, catenae::transparent, 8>, sketch::down3<float, 2, catenae::transparent, 4>, catenae::iir_down2<float, 2, catenae::transparent, 2>, catenae::iir_down2<float, 2, catenae::transparent, 1>>;
constexpr std::size_t k_frames = 768;
#elif TB_SCENARIO == 154 // cas_down24_2232_transparent_f32
using stage_t = catenae::chain<catenae::iir_down2<float, 2, catenae::transparent, 8>, catenae::iir_down2<float, 2, catenae::transparent, 4>, sketch::down3<float, 2, catenae::transparent, 2>, catenae::iir_down2<float, 2, catenae::transparent, 1>>;
constexpr std::size_t k_frames = 768;
#elif TB_SCENARIO == 155 // cas_down24_2223_transparent_f32
using stage_t = catenae::chain<catenae::iir_down2<float, 2, catenae::transparent, 8>, catenae::iir_down2<float, 2, catenae::transparent, 4>, catenae::iir_down2<float, 2, catenae::transparent, 4>, sketch::down3<float, 2, catenae::transparent, 1>>;
constexpr std::size_t k_frames = 768;
#elif TB_SCENARIO == 156 // go_iir_up3_transparent_f32
using stage_t = sketch::up3<float, 2, catenae::transparent, 1>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 157 // go_fir_up3_transparent_f32
using stage_t = catenae::up3<float, 2, catenae::transparent>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 158 // go_iirguard_up3_transparent_f32
using stage_t = catenae::chain<catenae::guard_band<float, 2, catenae::half_band_kind::nonlinear, catenae::transparent>, sketch::up3<float, 2, catenae::transparent, 1>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 159 // cas_up6_32_transparent_f32
using stage_t = catenae::chain<catenae::iir_up2<float, 2, catenae::transparent, 1>, sketch::up3<float, 2, catenae::transparent, 2>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 160 // cas_up6_23_transparent_f32
using stage_t = catenae::chain<sketch::up3<float, 2, catenae::transparent, 1>, catenae::iir_up2<float, 2, catenae::transparent, 4>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 161 // cas_up12_322_transparent_f32
using stage_t = catenae::chain<catenae::iir_up2<float, 2, catenae::transparent, 1>, catenae::iir_up2<float, 2, catenae::transparent, 2>, sketch::up3<float, 2, catenae::transparent, 4>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 162 // cas_up12_232_transparent_f32
using stage_t = catenae::chain<catenae::iir_up2<float, 2, catenae::transparent, 1>, sketch::up3<float, 2, catenae::transparent, 2>, catenae::iir_up2<float, 2, catenae::transparent, 4>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 163 // cas_up12_223_transparent_f32
using stage_t = catenae::chain<sketch::up3<float, 2, catenae::transparent, 1>, catenae::iir_up2<float, 2, catenae::transparent, 4>, catenae::iir_up2<float, 2, catenae::transparent, 4>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 164 // cas_up24_3222_transparent_f32
using stage_t = catenae::chain<catenae::iir_up2<float, 2, catenae::transparent, 1>, catenae::iir_up2<float, 2, catenae::transparent, 2>, catenae::iir_up2<float, 2, catenae::transparent, 4>, sketch::up3<float, 2, catenae::transparent, 8>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 165 // cas_up24_2322_transparent_f32
using stage_t = catenae::chain<catenae::iir_up2<float, 2, catenae::transparent, 1>, catenae::iir_up2<float, 2, catenae::transparent, 2>, sketch::up3<float, 2, catenae::transparent, 4>, catenae::iir_up2<float, 2, catenae::transparent, 8>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 166 // cas_up24_2232_transparent_f32
using stage_t = catenae::chain<catenae::iir_up2<float, 2, catenae::transparent, 1>, sketch::up3<float, 2, catenae::transparent, 2>, catenae::iir_up2<float, 2, catenae::transparent, 4>, catenae::iir_up2<float, 2, catenae::transparent, 8>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 167 // cas_up24_2223_transparent_f32
using stage_t = catenae::chain<sketch::up3<float, 2, catenae::transparent, 1>, catenae::iir_up2<float, 2, catenae::transparent, 4>, catenae::iir_up2<float, 2, catenae::transparent, 4>, catenae::iir_up2<float, 2, catenae::transparent, 8>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 168 // go_iir_down3_transparent_q15
using stage_t = sketch::down3<catenae::q15, 2, catenae::transparent, 1>;
constexpr std::size_t k_frames = 96;
#elif TB_SCENARIO == 169 // go_fir_down3_transparent_q15
using stage_t = catenae::down3<catenae::q15, 2, catenae::transparent>;
constexpr std::size_t k_frames = 96;
#elif TB_SCENARIO == 170 // go_iirguard_down3_transparent_q15
using stage_t = catenae::chain<sketch::down3<catenae::q15, 2, catenae::transparent, 1>, catenae::guard_band<catenae::q15, 2, catenae::half_band_kind::nonlinear, catenae::transparent>>;
constexpr std::size_t k_frames = 96;
#elif TB_SCENARIO == 171 // cas_down6_32_transparent_q15
using stage_t = catenae::chain<sketch::down3<catenae::q15, 2, catenae::transparent, 2>, catenae::iir_down2<catenae::q15, 2, catenae::transparent, 1>>;
constexpr std::size_t k_frames = 192;
#elif TB_SCENARIO == 172 // cas_down6_23_transparent_q15
using stage_t = catenae::chain<catenae::iir_down2<catenae::q15, 2, catenae::transparent, 4>, sketch::down3<catenae::q15, 2, catenae::transparent, 1>>;
constexpr std::size_t k_frames = 192;
#elif TB_SCENARIO == 173 // cas_down12_322_transparent_q15
using stage_t = catenae::chain<sketch::down3<catenae::q15, 2, catenae::transparent, 4>, catenae::iir_down2<catenae::q15, 2, catenae::transparent, 2>, catenae::iir_down2<catenae::q15, 2, catenae::transparent, 1>>;
constexpr std::size_t k_frames = 384;
#elif TB_SCENARIO == 174 // cas_down12_232_transparent_q15
using stage_t = catenae::chain<catenae::iir_down2<catenae::q15, 2, catenae::transparent, 4>, sketch::down3<catenae::q15, 2, catenae::transparent, 2>, catenae::iir_down2<catenae::q15, 2, catenae::transparent, 1>>;
constexpr std::size_t k_frames = 384;
#elif TB_SCENARIO == 175 // cas_down12_223_transparent_q15
using stage_t = catenae::chain<catenae::iir_down2<catenae::q15, 2, catenae::transparent, 4>, catenae::iir_down2<catenae::q15, 2, catenae::transparent, 4>, sketch::down3<catenae::q15, 2, catenae::transparent, 1>>;
constexpr std::size_t k_frames = 384;
#elif TB_SCENARIO == 176 // cas_down24_3222_transparent_q15
using stage_t = catenae::chain<sketch::down3<catenae::q15, 2, catenae::transparent, 8>, catenae::iir_down2<catenae::q15, 2, catenae::transparent, 4>, catenae::iir_down2<catenae::q15, 2, catenae::transparent, 2>, catenae::iir_down2<catenae::q15, 2, catenae::transparent, 1>>;
constexpr std::size_t k_frames = 768;
#elif TB_SCENARIO == 177 // cas_down24_2322_transparent_q15
using stage_t = catenae::chain<catenae::iir_down2<catenae::q15, 2, catenae::transparent, 8>, sketch::down3<catenae::q15, 2, catenae::transparent, 4>, catenae::iir_down2<catenae::q15, 2, catenae::transparent, 2>, catenae::iir_down2<catenae::q15, 2, catenae::transparent, 1>>;
constexpr std::size_t k_frames = 768;
#elif TB_SCENARIO == 178 // cas_down24_2232_transparent_q15
using stage_t = catenae::chain<catenae::iir_down2<catenae::q15, 2, catenae::transparent, 8>, catenae::iir_down2<catenae::q15, 2, catenae::transparent, 4>, sketch::down3<catenae::q15, 2, catenae::transparent, 2>, catenae::iir_down2<catenae::q15, 2, catenae::transparent, 1>>;
constexpr std::size_t k_frames = 768;
#elif TB_SCENARIO == 179 // cas_down24_2223_transparent_q15
using stage_t = catenae::chain<catenae::iir_down2<catenae::q15, 2, catenae::transparent, 8>, catenae::iir_down2<catenae::q15, 2, catenae::transparent, 4>, catenae::iir_down2<catenae::q15, 2, catenae::transparent, 4>, sketch::down3<catenae::q15, 2, catenae::transparent, 1>>;
constexpr std::size_t k_frames = 768;
#elif TB_SCENARIO == 180 // go_iir_up3_transparent_q15
using stage_t = sketch::up3<catenae::q15, 2, catenae::transparent, 1>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 181 // go_fir_up3_transparent_q15
using stage_t = catenae::up3<catenae::q15, 2, catenae::transparent>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 182 // go_iirguard_up3_transparent_q15
using stage_t = catenae::chain<catenae::guard_band<catenae::q15, 2, catenae::half_band_kind::nonlinear, catenae::transparent>, sketch::up3<catenae::q15, 2, catenae::transparent, 1>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 183 // cas_up6_32_transparent_q15
using stage_t = catenae::chain<catenae::iir_up2<catenae::q15, 2, catenae::transparent, 1>, sketch::up3<catenae::q15, 2, catenae::transparent, 2>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 184 // cas_up6_23_transparent_q15
using stage_t = catenae::chain<sketch::up3<catenae::q15, 2, catenae::transparent, 1>, catenae::iir_up2<catenae::q15, 2, catenae::transparent, 4>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 185 // cas_up12_322_transparent_q15
using stage_t = catenae::chain<catenae::iir_up2<catenae::q15, 2, catenae::transparent, 1>, catenae::iir_up2<catenae::q15, 2, catenae::transparent, 2>, sketch::up3<catenae::q15, 2, catenae::transparent, 4>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 186 // cas_up12_232_transparent_q15
using stage_t = catenae::chain<catenae::iir_up2<catenae::q15, 2, catenae::transparent, 1>, sketch::up3<catenae::q15, 2, catenae::transparent, 2>, catenae::iir_up2<catenae::q15, 2, catenae::transparent, 4>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 187 // cas_up12_223_transparent_q15
using stage_t = catenae::chain<sketch::up3<catenae::q15, 2, catenae::transparent, 1>, catenae::iir_up2<catenae::q15, 2, catenae::transparent, 4>, catenae::iir_up2<catenae::q15, 2, catenae::transparent, 4>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 188 // cas_up24_3222_transparent_q15
using stage_t = catenae::chain<catenae::iir_up2<catenae::q15, 2, catenae::transparent, 1>, catenae::iir_up2<catenae::q15, 2, catenae::transparent, 2>, catenae::iir_up2<catenae::q15, 2, catenae::transparent, 4>, sketch::up3<catenae::q15, 2, catenae::transparent, 8>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 189 // cas_up24_2322_transparent_q15
using stage_t = catenae::chain<catenae::iir_up2<catenae::q15, 2, catenae::transparent, 1>, catenae::iir_up2<catenae::q15, 2, catenae::transparent, 2>, sketch::up3<catenae::q15, 2, catenae::transparent, 4>, catenae::iir_up2<catenae::q15, 2, catenae::transparent, 8>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 190 // cas_up24_2232_transparent_q15
using stage_t = catenae::chain<catenae::iir_up2<catenae::q15, 2, catenae::transparent, 1>, sketch::up3<catenae::q15, 2, catenae::transparent, 2>, catenae::iir_up2<catenae::q15, 2, catenae::transparent, 4>, catenae::iir_up2<catenae::q15, 2, catenae::transparent, 8>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 191 // cas_up24_2223_transparent_q15
using stage_t = catenae::chain<sketch::up3<catenae::q15, 2, catenae::transparent, 1>, catenae::iir_up2<catenae::q15, 2, catenae::transparent, 4>, catenae::iir_up2<catenae::q15, 2, catenae::transparent, 4>, catenae::iir_up2<catenae::q15, 2, catenae::transparent, 8>>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 192 // lib_nonlinear_down3_super_economy_f32
using stage_t = catenae::iir_down3<float, 2, catenae::super_economy, 1, catenae::iir_phase::nonlinear>;
constexpr std::size_t k_frames = 96;
#elif TB_SCENARIO == 193 // lib_near_linear_down3_super_economy_f32
using stage_t = catenae::iir_down3<float, 2, catenae::super_economy, 1, catenae::iir_phase::near_linear>;
constexpr std::size_t k_frames = 96;
#elif TB_SCENARIO == 194 // lib_nonlinear_up3_super_economy_f32
using stage_t = catenae::iir_up3<float, 2, catenae::super_economy, 1, catenae::iir_phase::nonlinear>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 195 // lib_near_linear_up3_super_economy_f32
using stage_t = catenae::iir_up3<float, 2, catenae::super_economy, 1, catenae::iir_phase::near_linear>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 196 // lib_nonlinear_down3_super_economy_q15
using stage_t = catenae::iir_down3<catenae::q15, 2, catenae::super_economy, 1, catenae::iir_phase::nonlinear>;
constexpr std::size_t k_frames = 96;
#elif TB_SCENARIO == 197 // lib_near_linear_down3_super_economy_q15
using stage_t = catenae::iir_down3<catenae::q15, 2, catenae::super_economy, 1, catenae::iir_phase::near_linear>;
constexpr std::size_t k_frames = 96;
#elif TB_SCENARIO == 198 // lib_nonlinear_up3_super_economy_q15
using stage_t = catenae::iir_up3<catenae::q15, 2, catenae::super_economy, 1, catenae::iir_phase::nonlinear>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 199 // lib_near_linear_up3_super_economy_q15
using stage_t = catenae::iir_up3<catenae::q15, 2, catenae::super_economy, 1, catenae::iir_phase::near_linear>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 200 // lib_nonlinear_down3_economy_f32
using stage_t = catenae::iir_down3<float, 2, catenae::economy, 1, catenae::iir_phase::nonlinear>;
constexpr std::size_t k_frames = 96;
#elif TB_SCENARIO == 201 // lib_near_linear_down3_economy_f32
using stage_t = catenae::iir_down3<float, 2, catenae::economy, 1, catenae::iir_phase::near_linear>;
constexpr std::size_t k_frames = 96;
#elif TB_SCENARIO == 202 // lib_nonlinear_up3_economy_f32
using stage_t = catenae::iir_up3<float, 2, catenae::economy, 1, catenae::iir_phase::nonlinear>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 203 // lib_near_linear_up3_economy_f32
using stage_t = catenae::iir_up3<float, 2, catenae::economy, 1, catenae::iir_phase::near_linear>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 204 // lib_nonlinear_down3_economy_q15
using stage_t = catenae::iir_down3<catenae::q15, 2, catenae::economy, 1, catenae::iir_phase::nonlinear>;
constexpr std::size_t k_frames = 96;
#elif TB_SCENARIO == 205 // lib_near_linear_down3_economy_q15
using stage_t = catenae::iir_down3<catenae::q15, 2, catenae::economy, 1, catenae::iir_phase::near_linear>;
constexpr std::size_t k_frames = 96;
#elif TB_SCENARIO == 206 // lib_nonlinear_up3_economy_q15
using stage_t = catenae::iir_up3<catenae::q15, 2, catenae::economy, 1, catenae::iir_phase::nonlinear>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 207 // lib_near_linear_up3_economy_q15
using stage_t = catenae::iir_up3<catenae::q15, 2, catenae::economy, 1, catenae::iir_phase::near_linear>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 208 // lib_nonlinear_down3_balanced_f32
using stage_t = catenae::iir_down3<float, 2, catenae::balanced, 1, catenae::iir_phase::nonlinear>;
constexpr std::size_t k_frames = 96;
#elif TB_SCENARIO == 209 // lib_near_linear_down3_balanced_f32
using stage_t = catenae::iir_down3<float, 2, catenae::balanced, 1, catenae::iir_phase::near_linear>;
constexpr std::size_t k_frames = 96;
#elif TB_SCENARIO == 210 // lib_nonlinear_up3_balanced_f32
using stage_t = catenae::iir_up3<float, 2, catenae::balanced, 1, catenae::iir_phase::nonlinear>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 211 // lib_near_linear_up3_balanced_f32
using stage_t = catenae::iir_up3<float, 2, catenae::balanced, 1, catenae::iir_phase::near_linear>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 212 // lib_nonlinear_down3_balanced_q15
using stage_t = catenae::iir_down3<catenae::q15, 2, catenae::balanced, 1, catenae::iir_phase::nonlinear>;
constexpr std::size_t k_frames = 96;
#elif TB_SCENARIO == 213 // lib_near_linear_down3_balanced_q15
using stage_t = catenae::iir_down3<catenae::q15, 2, catenae::balanced, 1, catenae::iir_phase::near_linear>;
constexpr std::size_t k_frames = 96;
#elif TB_SCENARIO == 214 // lib_nonlinear_up3_balanced_q15
using stage_t = catenae::iir_up3<catenae::q15, 2, catenae::balanced, 1, catenae::iir_phase::nonlinear>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 215 // lib_near_linear_up3_balanced_q15
using stage_t = catenae::iir_up3<catenae::q15, 2, catenae::balanced, 1, catenae::iir_phase::near_linear>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 216 // lib_nonlinear_down3_transparent_f32
using stage_t = catenae::iir_down3<float, 2, catenae::transparent, 1, catenae::iir_phase::nonlinear>;
constexpr std::size_t k_frames = 96;
#elif TB_SCENARIO == 217 // lib_near_linear_down3_transparent_f32
using stage_t = catenae::iir_down3<float, 2, catenae::transparent, 1, catenae::iir_phase::near_linear>;
constexpr std::size_t k_frames = 96;
#elif TB_SCENARIO == 218 // lib_nonlinear_up3_transparent_f32
using stage_t = catenae::iir_up3<float, 2, catenae::transparent, 1, catenae::iir_phase::nonlinear>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 219 // lib_near_linear_up3_transparent_f32
using stage_t = catenae::iir_up3<float, 2, catenae::transparent, 1, catenae::iir_phase::near_linear>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 220 // lib_nonlinear_down3_transparent_q15
using stage_t = catenae::iir_down3<catenae::q15, 2, catenae::transparent, 1, catenae::iir_phase::nonlinear>;
constexpr std::size_t k_frames = 96;
#elif TB_SCENARIO == 221 // lib_near_linear_down3_transparent_q15
using stage_t = catenae::iir_down3<catenae::q15, 2, catenae::transparent, 1, catenae::iir_phase::near_linear>;
constexpr std::size_t k_frames = 96;
#elif TB_SCENARIO == 222 // lib_nonlinear_up3_transparent_q15
using stage_t = catenae::iir_up3<catenae::q15, 2, catenae::transparent, 1, catenae::iir_phase::nonlinear>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 223 // lib_near_linear_up3_transparent_q15
using stage_t = catenae::iir_up3<catenae::q15, 2, catenae::transparent, 1, catenae::iir_phase::near_linear>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 224 // lib_near_linear_down2_super_economy_f32
using stage_t = catenae::iir_down2<float, 2, catenae::super_economy, 1, catenae::iir_phase::near_linear>;
constexpr std::size_t k_frames = 64;
#elif TB_SCENARIO == 225 // lib_fir_down2_super_economy_f32
using stage_t = catenae::down2<float, 2, catenae::super_economy>;
constexpr std::size_t k_frames = 64;
#elif TB_SCENARIO == 226 // lib_near_linear_up2_super_economy_f32
using stage_t = catenae::iir_up2<float, 2, catenae::super_economy, 1, catenae::iir_phase::near_linear>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 227 // lib_fir_up2_super_economy_f32
using stage_t = catenae::up2<float, 2, catenae::super_economy>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 228 // lib_near_linear_down2_super_economy_q15
using stage_t = catenae::iir_down2<catenae::q15, 2, catenae::super_economy, 1, catenae::iir_phase::near_linear>;
constexpr std::size_t k_frames = 64;
#elif TB_SCENARIO == 229 // lib_fir_down2_super_economy_q15
using stage_t = catenae::down2<catenae::q15, 2, catenae::super_economy>;
constexpr std::size_t k_frames = 64;
#elif TB_SCENARIO == 230 // lib_near_linear_up2_super_economy_q15
using stage_t = catenae::iir_up2<catenae::q15, 2, catenae::super_economy, 1, catenae::iir_phase::near_linear>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 231 // lib_fir_up2_super_economy_q15
using stage_t = catenae::up2<catenae::q15, 2, catenae::super_economy>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 232 // lib_near_linear_down2_economy_f32
using stage_t = catenae::iir_down2<float, 2, catenae::economy, 1, catenae::iir_phase::near_linear>;
constexpr std::size_t k_frames = 64;
#elif TB_SCENARIO == 233 // lib_fir_down2_economy_f32
using stage_t = catenae::down2<float, 2, catenae::economy>;
constexpr std::size_t k_frames = 64;
#elif TB_SCENARIO == 234 // lib_near_linear_up2_economy_f32
using stage_t = catenae::iir_up2<float, 2, catenae::economy, 1, catenae::iir_phase::near_linear>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 235 // lib_fir_up2_economy_f32
using stage_t = catenae::up2<float, 2, catenae::economy>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 236 // lib_near_linear_down2_economy_q15
using stage_t = catenae::iir_down2<catenae::q15, 2, catenae::economy, 1, catenae::iir_phase::near_linear>;
constexpr std::size_t k_frames = 64;
#elif TB_SCENARIO == 237 // lib_fir_down2_economy_q15
using stage_t = catenae::down2<catenae::q15, 2, catenae::economy>;
constexpr std::size_t k_frames = 64;
#elif TB_SCENARIO == 238 // lib_near_linear_up2_economy_q15
using stage_t = catenae::iir_up2<catenae::q15, 2, catenae::economy, 1, catenae::iir_phase::near_linear>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 239 // lib_fir_up2_economy_q15
using stage_t = catenae::up2<catenae::q15, 2, catenae::economy>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 240 // lib_near_linear_down2_balanced_f32
using stage_t = catenae::iir_down2<float, 2, catenae::balanced, 1, catenae::iir_phase::near_linear>;
constexpr std::size_t k_frames = 64;
#elif TB_SCENARIO == 241 // lib_fir_down2_balanced_f32
using stage_t = catenae::down2<float, 2, catenae::balanced>;
constexpr std::size_t k_frames = 64;
#elif TB_SCENARIO == 242 // lib_near_linear_up2_balanced_f32
using stage_t = catenae::iir_up2<float, 2, catenae::balanced, 1, catenae::iir_phase::near_linear>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 243 // lib_fir_up2_balanced_f32
using stage_t = catenae::up2<float, 2, catenae::balanced>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 244 // lib_near_linear_down2_balanced_q15
using stage_t = catenae::iir_down2<catenae::q15, 2, catenae::balanced, 1, catenae::iir_phase::near_linear>;
constexpr std::size_t k_frames = 64;
#elif TB_SCENARIO == 245 // lib_fir_down2_balanced_q15
using stage_t = catenae::down2<catenae::q15, 2, catenae::balanced>;
constexpr std::size_t k_frames = 64;
#elif TB_SCENARIO == 246 // lib_near_linear_up2_balanced_q15
using stage_t = catenae::iir_up2<catenae::q15, 2, catenae::balanced, 1, catenae::iir_phase::near_linear>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 247 // lib_fir_up2_balanced_q15
using stage_t = catenae::up2<catenae::q15, 2, catenae::balanced>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 248 // lib_near_linear_down2_transparent_f32
using stage_t = catenae::iir_down2<float, 2, catenae::transparent, 1, catenae::iir_phase::near_linear>;
constexpr std::size_t k_frames = 64;
#elif TB_SCENARIO == 249 // lib_fir_down2_transparent_f32
using stage_t = catenae::down2<float, 2, catenae::transparent>;
constexpr std::size_t k_frames = 64;
#elif TB_SCENARIO == 250 // lib_near_linear_up2_transparent_f32
using stage_t = catenae::iir_up2<float, 2, catenae::transparent, 1, catenae::iir_phase::near_linear>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 251 // lib_fir_up2_transparent_f32
using stage_t = catenae::up2<float, 2, catenae::transparent>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 252 // lib_near_linear_down2_transparent_q15
using stage_t = catenae::iir_down2<catenae::q15, 2, catenae::transparent, 1, catenae::iir_phase::near_linear>;
constexpr std::size_t k_frames = 64;
#elif TB_SCENARIO == 253 // lib_fir_down2_transparent_q15
using stage_t = catenae::down2<catenae::q15, 2, catenae::transparent>;
constexpr std::size_t k_frames = 64;
#elif TB_SCENARIO == 254 // lib_near_linear_up2_transparent_q15
using stage_t = catenae::iir_up2<catenae::q15, 2, catenae::transparent, 1, catenae::iir_phase::near_linear>;
constexpr std::size_t k_frames = 32;
#elif TB_SCENARIO == 255 // lib_fir_up2_transparent_q15
using stage_t = catenae::up2<catenae::q15, 2, catenae::transparent>;
constexpr std::size_t k_frames = 32;
#else
#error "TB_SCENARIO"
#endif

/* Copyright 2026 Timothy Place
 *
 * The lead's check of the played row's two counts, for the audit of the MIDI implementation
 * (docs/audits/2026-12-22-midi-implementation.md). Throwaway evidence: not library code.
 *
 * Seventy Note Ons are pushed into the voice's queue of 64, so six are dropped. A call takes
 * them. Then one packet is pushed at a reading three buffers old and a call takes it, late.
 * `mutants.py` builds and runs this over the library and over each mutant of the two counts that
 * the battery passes. Over the corrected tree the battery passes none, and it is built by hand,
 * from the repository's root, over a tree with `catenae_c` built:
 *
 *   gcc -std=c11 -O1 -Wall -Wextra -Icapi -Ibuild-midi/capi -Ibuild-midi/generated/include
 *       docs/sketches/midi/audit-implementation/capi_counts.c -o build-midi/capi_counts
 *       -Lbuild-midi/capi -lcatenae_c -Wl,-rpath,$PWD/build-midi/capi */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "catenae_c.h"

static unsigned s_calls;

static void heard(void* user, const uint32_t words[4], size_t frame) {
    (void)user;
    (void)words;
    (void)frame;
    ++s_calls;
}

int main(void) {
    catenae_c_layout l;
    catenae_c_midi_voice_layout(&l);
    void* c = aligned_alloc(64, (l.configuration_size + 63) / 64 * 64);
    void* s = aligned_alloc(64, (l.state_size + 63) / 64 * 64);
    void* w = aligned_alloc(64, (l.workspace_size + 63) / 64 * 64);
    for (size_t i = 0; i < l.state_size; ++i) {
        ((unsigned char*)s)[i] = 0;
    }
    static float in[128];
    static float out[128];
    static float frequency[64];
    static float cutoff[64];
    size_t       written = 0;
    uint32_t     dropped = 99;
    uint32_t     late    = 99;
    int          ok      = catenae_c_midi_voice_configuration_copy(c, l.configuration_size) == CATENAE_C_OK;
    ok = ok && catenae_c_midi_voice_init(c, l.configuration_size, s, l.state_size, 1, 1, 64) == CATENAE_C_OK;
    const uint32_t note[4] = {0x20903C64u, 0, 0, 0};
    for (int i = 0; i < 70; ++i) {
        ok = ok && catenae_c_midi_voice_push(c, l.configuration_size, s, l.state_size, note, 0) == CATENAE_C_OK;
    }
    for (uint32_t call = 0; call < 2; ++call) {
        ok = ok
             && catenae_c_midi_voice_process(c, l.configuration_size, s, l.state_size, w, l.workspace_size, in, 128,
                                             out, 128, &written, call * 64u, heard, NULL, frequency, 64, cutoff, 64)
                    == CATENAE_C_OK;
    }
    ok = ok && catenae_c_midi_voice_dropped(s, l.state_size, &dropped) == CATENAE_C_OK;
    ok = ok && catenae_c_midi_voice_late(s, l.state_size, &late) == CATENAE_C_OK;
    printf("70 pushed into 64: heard %u, dropped %u, late %u\n", s_calls, (unsigned)dropped, (unsigned)late);
    for (uint32_t call = 2; call < 5; ++call) {
        ok = ok
             && catenae_c_midi_voice_process(c, l.configuration_size, s, l.state_size, w, l.workspace_size, in, 128,
                                             out, 128, &written, call * 64u, heard, NULL, frequency, 64, cutoff, 64)
                    == CATENAE_C_OK;
    }
    ok = ok && catenae_c_midi_voice_push(c, l.configuration_size, s, l.state_size, note, 64) == CATENAE_C_OK;
    ok = ok
         && catenae_c_midi_voice_process(c, l.configuration_size, s, l.state_size, w, l.workspace_size, in, 128, out,
                                         128, &written, 5 * 64u, heard, NULL, frequency, 64, cutoff, 64)
                == CATENAE_C_OK;
    ok = ok && catenae_c_midi_voice_dropped(s, l.state_size, &dropped) == CATENAE_C_OK;
    ok = ok && catenae_c_midi_voice_late(s, l.state_size, &late) == CATENAE_C_OK;
    printf("one more at a reading three buffers old: heard %u, dropped %u, late %u%s\n", s_calls, (unsigned)dropped,
           (unsigned)late, ok ? "" : " (a call was refused)");
    free(c);
    free(s);
    free(w);
    return 0;
}

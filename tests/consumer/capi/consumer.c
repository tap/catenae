/* Copyright 2026 Timothy Place
 *
 * A C11 caller of the outside library's C ABI: its header compiles as C, catenae's storage macro
 * sizes static storage under its prefix, and its entries run, the trim shipped and made from a number
 * and the trim behind a line cleared by an event between calls. outside.ItsCAbiRunsFromC passes when
 * it prints its line. */
#include <stdio.h>

#include "outside_c.h"

static CATENAE_C_STORAGE(outside_c_, halved, configuration, s_configuration);
static CATENAE_C_STORAGE(outside_c_, halved, state, s_state);
static CATENAE_C_STORAGE(outside_c_, halved, workspace, s_workspace);
static CATENAE_C_STORAGE(outside_c_, delayed, configuration, s_delayed_configuration);
static CATENAE_C_STORAGE(outside_c_, delayed, state, s_delayed_state);
static CATENAE_C_STORAGE(outside_c_, delayed, workspace, s_delayed_workspace);

/* The delayed entry's call of 8 frames of ones: its first frame is what the line held. */
static int delayed_first(const catenae_c_layout* layout, float expect) {
    float  in[2 * 8];
    float  out[2 * 8];
    size_t written = 0;
    int    i       = 0;
    for (i = 0; i < 2 * 8; ++i) {
        in[i] = 1.0f;
    }
    return outside_c_delayed_process(s_delayed_configuration, layout->configuration_size, s_delayed_state,
                                     sizeof s_delayed_state, s_delayed_workspace, sizeof s_delayed_workspace, in, 2 * 8,
                                     out, 2 * 8, &written)
               == CATENAE_C_OK
           && written == 2 * 8 && out[0] == expect && out[1] == expect && out[2] == 0.5f && out[2 * 8 - 1] == 0.5f;
}

int main(void) {
    catenae_c_layout layout;
    catenae_c_layout delayed;
    float            in[2 * 8];
    float            out[2 * 8];
    size_t           written = 0;
    int              ok      = 1;
    int              i       = 0;

    outside_c_halved_layout(&layout);
    ok = ok && layout.configuration_size <= sizeof s_configuration && layout.state_size <= sizeof s_state
         && layout.workspace_size <= sizeof s_workspace;
    ok = ok && outside_c_halved_configuration_copy(s_configuration, layout.configuration_size) == CATENAE_C_OK;
    ok = ok
         && outside_c_halved_init(s_configuration, layout.configuration_size, s_state, sizeof s_state) == CATENAE_C_OK;
    for (i = 0; i < 2 * 8; ++i) {
        in[i] = 1.0f;
    }
    ok = ok
         && outside_c_halved_process(s_configuration, layout.configuration_size, s_state, sizeof s_state, s_workspace,
                                     sizeof s_workspace, in, 2 * 8, out, 2 * 8, &written)
                == CATENAE_C_OK;
    ok = ok && written == 2 * 8 && out[0] == 0.5f && out[2 * 8 - 1] == 0.5f;
    ok = ok && outside_c_halved_make(s_configuration, layout.configuration_size, 16) == CATENAE_C_OK;
    ok = ok
         && outside_c_halved_process(s_configuration, layout.configuration_size, s_state, sizeof s_state, s_workspace,
                                     sizeof s_workspace, in, 2 * 8, out, 2 * 8, &written)
                == CATENAE_C_OK;
    ok = ok && out[0] == 0.25f;
    ok = ok && outside_c_halved_make(s_configuration, layout.configuration_size, 65) == CATENAE_C_OUT_OF_RANGE;
    outside_c_delayed_layout(&delayed);
    ok =
        ok && outside_c_delayed_configuration_copy(s_delayed_configuration, delayed.configuration_size) == CATENAE_C_OK;
    ok = ok
         && outside_c_delayed_init(s_delayed_configuration, delayed.configuration_size, s_delayed_state,
                                   sizeof s_delayed_state)
                == CATENAE_C_OK;
    ok = ok && delayed_first(&delayed, 0.0f) && delayed_first(&delayed, 0.5f);
    ok = ok
         && outside_c_delayed_clear(s_delayed_configuration, delayed.configuration_size, s_delayed_state,
                                    sizeof s_delayed_state)
                == CATENAE_C_OK;
    ok = ok && delayed_first(&delayed, 0.0f);
    ok = ok
         && outside_c_delayed_clear(s_delayed_configuration, delayed.configuration_size, s_delayed_state,
                                    delayed.state_size - 1)
                == CATENAE_C_WRONG_SIZE;
    ok = ok && outside_c_entries() == 2;
    printf("%s\nOUTSIDE_C ok=%d\n", outside_c_build(), ok);
    return ok ? 0 : 1;
}

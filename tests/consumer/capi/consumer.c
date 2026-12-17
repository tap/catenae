/* Copyright 2026 Timothy Place
 *
 * A C11 caller of the outside library's C ABI: its header compiles as C, catenae's storage macro
 * sizes static storage under its prefix, and its entry runs, shipped and made from a number.
 * outside.ItsCAbiRunsFromC passes when it prints its line. */
#include <stdio.h>

#include "outside_c.h"

static CATENAE_C_STORAGE(outside_c_, halved, configuration, s_configuration);
static CATENAE_C_STORAGE(outside_c_, halved, state, s_state);
static CATENAE_C_STORAGE(outside_c_, halved, workspace, s_workspace);

int main(void) {
    catenae_c_layout layout;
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
    ok = ok && outside_c_entries() == 1;
    printf("%s\nOUTSIDE_C ok=%d\n", outside_c_build(), ok);
    return ok ? 0 : 1;
}

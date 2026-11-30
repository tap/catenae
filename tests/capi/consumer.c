/* Copyright 2026 Timothy Place and the catenae contributors
 *
 * A C11 consumer of the C ABI (PLAN.md section 7.5): the header compiles as C, its storage macros
 * size static storage, and one entry runs. capi.AC11ConsumerRunsAnEntry passes when it prints its
 * line. */
#include <stdio.h>
#include <string.h>

#include "catenae_c.h"

static CATENAE_C_CONFIGURATION_STORAGE(strip, s_configuration);
static CATENAE_C_STATE_STORAGE(strip, s_state);
static CATENAE_C_WORKSPACE_STORAGE(strip, s_workspace);

int main(void) {
    catenae_c_layout layout;
    float            in[2 * 64];
    float            out[2 * 64];
    size_t           written = 0;
    int              ok      = 1;
    int              i       = 0;

    catenae_c_strip_layout(&layout);
    ok = ok && layout.configuration_size <= sizeof s_configuration && layout.state_size <= sizeof s_state
         && layout.workspace_size <= sizeof s_workspace;
    ok = ok && catenae_c_strip_configuration_copy(s_configuration, layout.configuration_size) == CATENAE_C_OK;
    ok =
        ok && catenae_c_strip_init(s_configuration, layout.configuration_size, s_state, sizeof s_state) == CATENAE_C_OK;
    for (i = 0; i < 2 * 64; ++i) {
        in[i] = 1.0f;
    }
    memset(out, 0, sizeof out);
    ok = ok
         && catenae_c_strip_process(s_configuration, layout.configuration_size, s_state, sizeof s_state, s_workspace,
                                    sizeof s_workspace, in, 2 * 64, out, 2 * 64, &written)
                == CATENAE_C_OK;
    ok = ok && written == 2 * 64;
    ok = ok && catenae_c_functions() > catenae_c_entries();
    printf("%s, %u entries, %u functions\n", catenae_c_build(), (unsigned)catenae_c_entries(),
           (unsigned)catenae_c_functions());
    printf("CATENAE_C_CONSUMER ok=%d\n", ok);
    return ok ? 0 : 1;
}

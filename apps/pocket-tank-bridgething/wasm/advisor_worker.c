/* advisor_worker.c — 14.3M infer off the glass thread. Weights stay mapped
 * from the bytes JS malloc'd; tokenizer is copied in advisor_core_init. */
#include "advisor_core.h"
#include <emscripten.h>
#include <stdlib.h>

static float g_goal[4];
static void *host_alloc(size_t n) { return calloc(1, n); }

EMSCRIPTEN_KEEPALIVE int aw_init(const uint8_t *model, int ml, const uint8_t *tok, int tl) {
    if (!model || !tok || ml <= 0 || tl <= 0) return 0;
    return advisor_core_init(model, (size_t)ml, tok, (size_t)tl, host_alloc, 0x1234567u) ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE void aw_infer(const char *state) {
    goal_t g = advisor_core_infer(state ? state : "", NULL);
    g_goal[0] = (float)g.id;
    g_goal[1] = g.urgency;
    g_goal[2] = g.confidence;
    g_goal[3] = (float)g.runner_up;
}

EMSCRIPTEN_KEEPALIVE float *aw_goal(void) { return g_goal; }
EMSCRIPTEN_KEEPALIVE int aw_damaged(void) { return advisor_core_damaged() ? 1 : 0; }
EMSCRIPTEN_KEEPALIVE int aw_schema(void) { return advisor_core_schema(); }

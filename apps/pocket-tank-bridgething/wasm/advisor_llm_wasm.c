/* advisor_llm_wasm.c — same LLM advisor as the PC sim. Inference runs in a
 * worker so a 14.3M decision never stalls the 800x480 frame. The tank still
 * never second-guesses the model: a finished goal is delivered on the next poll. */
#include "advisor.h"
#include "advisor_core.h"
#include <emscripten.h>
#include <string.h>

static bool   g_ready = false;
static bool   g_failed = false;
static bool   g_busy = false;
static bool   g_damaged = false;
static char   g_req_state[400];
static int    g_req_fish = -1;
static goal_t g_resp_goal;
static int    g_resp_fish = -1;
static bool   g_pending[N_FISH_SLOTS];
static int    g_next = 0;
static uint8_t g_gen, g_req_gen, g_resp_gen;
bool advisor_llm_narrate = false;

EM_JS(void, advisor_js_request, (int fish, int gen, const char *state), {
    if (globalThis.__ptAdvisorRequest) globalThis.__ptAdvisorRequest(fish, gen, UTF8ToString(state));
});

bool advisor_llm_init(const char *model_path, const char *tok_path) {
    (void)model_path;
    (void)tok_path;
    return true;
}

bool advisor_llm_damaged(void) { return g_damaged; }

void advisor_llm_debug(const tank_t *t, int fish_idx) {
    (void)t;
    (void)fish_idx;
}

EMSCRIPTEN_KEEPALIVE void pt_advisor_ready(int ok, int schema) {
    if (ok) advisor_core_bind_schema(schema);
    g_ready = ok != 0;
    g_failed = ok == 0;
    if (!g_ready) g_busy = false;
}

EMSCRIPTEN_KEEPALIVE void pt_advisor_done(int fish, int gen, int id, float urgency, float confidence, int runner_up, int damaged) {
    g_resp_goal.id = (goal_id_t)id;
    g_resp_goal.urgency = urgency;
    g_resp_goal.confidence = confidence;
    g_resp_goal.runner_up = (goal_id_t)runner_up;
    g_resp_fish = fish;
    g_resp_gen = (uint8_t)gen;
    g_busy = false;
    g_req_fish = -1;
    if (damaged) g_damaged = true;
}

static int pick_next(const tank_t *t) {
    for (int k = 0; k < N_FISH_SLOTS; k++) {
        int i = (g_next + k) % N_FISH_SLOTS;
        if (g_pending[i] && !tank_swims(t, i)) g_pending[i] = false;
        if (!g_pending[i]) continue;
        const fish_t *f = &t->fish[i];
        bool urgent = f->hunger > 8.0f && f->goal.id != GOAL_SEEK_FOOD;
        if (urgent) return i;
    }
    for (int k = 0; k < N_FISH_SLOTS; k++) {
        int i = (g_next + k) % N_FISH_SLOTS;
        if (g_pending[i]) return i;
    }
    return -1;
}

goal_t advisor_llm(const tank_t *t, int fish_idx, bool request) {
    if (g_failed || !g_ready) return advisor_rules(t, fish_idx, request);

    const fish_t *f = &t->fish[fish_idx];
    goal_t out = f->goal;
    if (t->roster_shift != g_gen) {
        g_gen = t->roster_shift;
        memset(g_pending, 0, sizeof g_pending);
        if (g_resp_gen != g_gen) g_resp_fish = -1;
    }
    if (g_resp_fish == fish_idx && g_resp_gen != g_gen) g_resp_fish = -1;
    if (g_resp_fish == fish_idx) {
        if (g_resp_goal.id < GOAL_COUNT) out = g_resp_goal;
        g_resp_fish = -1;
    }
    if (request) g_pending[fish_idx] = true;
    if (!g_busy && g_pending[fish_idx] && pick_next(t) == fish_idx) {
        g_pending[fish_idx] = false;
        g_next = (fish_idx + 1) % N_FISH_SLOTS;
        advisor_core_encode(t, fish_idx, g_req_state, sizeof g_req_state);
        g_req_fish = fish_idx;
        g_req_gen = g_gen;
        g_busy = true;
        advisor_js_request(g_req_fish, g_req_gen, g_req_state);
    }
    return out;
}

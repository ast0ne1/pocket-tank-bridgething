/* advisor_stubs.c — encode lives in advisor_core.c; the worker never calls it. */
#include "tank.h"
#include <math.h>

const char *const GOAL_NAMES[GOAL_COUNT] = {
    "seek_food", "flee_shadow", "visit_bubbles", "follow_friend",
    "explore", "rest", "dart_play", "inspect_reef",
};
const char *const STAGE_NAMES[4] = { "fry", "juv", "adult", "elder" };

float tank_dist(float ax, float ay, float bx, float by) {
    float dx = ax - bx, dy = ay - by;
    return sqrtf(dx * dx + dy * dy);
}
float tank_glass_x0(float y) { (void)y; return 0; }
float tank_glass_x1(float y) { (void)y; return TANK_W; }
float tank_glass_top(float x) { (void)x; return 0; }
int tank_nearest_food(const tank_t *t, const fish_t *f, float *dist_out) {
    (void)t; (void)f;
    if (dist_out) *dist_out = 0;
    return -1;
}
int tank_nearest_friend(const tank_t *t, int fish_idx, float *dist_out) {
    (void)t; (void)fish_idx;
    if (dist_out) *dist_out = 0;
    return -1;
}
void tank_reef_spot(const tank_t *t, float *x, float *y) {
    (void)t;
    if (x) *x = 0;
    if (y) *y = 0;
}

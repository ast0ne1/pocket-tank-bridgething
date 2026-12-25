/* focus.h: the buttons a page offers, for the Car Thing's dial. Frame coordinates. */
#ifndef PT_FOCUS_H
#define PT_FOCUS_H
#include "tank.h"

enum { FOCUS_MAX = 64 };
enum {
    FOCUS_BACK = 1,      /* the Back button presses this one */
    FOCUS_FIRST = 2,     /* where the dial starts on this page */
    FOCUS_DIAL = 8,      /* a click hands the dial to it, the next click lets go */
    FOCUS_HIDDEN = 4,    /* Back only: the dial skips it (a tap beside a card) */
};
typedef struct { int id, x, y, w, h, tx, ty, flags; } focus_t;
typedef struct { focus_t f[FOCUS_MAX]; int n; } focus_list_t;

/* pages whose own hit tests change state or reach far past their buttons */
void render_focus_settings(focus_list_t *l);
void render_focus_keeper(const tank_t *t, focus_list_t *l);
void render_focus_shop(const tank_t *t, focus_list_t *l);
void render_focus_collection(const tank_t *t, focus_list_t *l);
bool render_focus_give(const tank_t *t, focus_list_t *l);   /* false: that card is not up */
#endif

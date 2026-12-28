/* controls.inc: the Car Thing's buttons and dial, included by tankwasm.c. Page buttons are pressed through the
 * touch port, so every wait and confirmation the pages have for a finger holds for the dial too. */
#define FOCUS_SHOWN_US 8000000
#define PRESS_MIN_US   80000
#define PRESS_MAX_US   8000000

enum { KEY_FEED = 1, KEY_LIGHT, KEY_KEEPER, KEY_SHOP, KEY_CLICK, KEY_BACK, KEY_SETTINGS, KEY_VISITORS, KEY_TANKS };

static focus_list_t s_fc;
static int s_fc_at, s_fc_spin;
static int64_t s_fc_until, s_fc_scanned;
static int s_pr_on, s_pr_held, s_pr_x, s_pr_y;
static int64_t s_pr_t0;

static int hit_library(float x, float y) { return render_library_tap(x, y, 2); }
static int hit_library_note(float x, float y) { return render_library_note_tap(x, y) == LNOTE_TAP_OK; }
static int hit_shelf(float x, float y) {
    int r = render_shelf_tap(x, y);
    if (r == SHELF_TAP_PREV && s_sh_page == 0) return 0;
    return r == SHELF_TAP_NEXT && s_sh_page >= shelf_pages() - 1 ? 0 : r;
}
static int hit_shelf_card(float x, float y) { int r = render_shelf_card_tap(x, y); return r == SHC_TAP_OUTSIDE ? 0 : r; }
static int hit_remove(float x, float y) { int r = render_shelf_remove_hit(x, y); return r == SHM_TAP_OUTSIDE ? 0 : r; }
static int hit_gift(float x, float y) { int r = render_gift_hit(x, y); return r == GIFT_HIT_CARD ? 0 : r; }
static int hit_setup(float x, float y) {
    int r = setup_hit(x, y);
    return r == SETUP_HIT_STAGE || r == SETUP_HIT_UP || r == SETUP_HIT_DOWN ? 0 : r;
}

static void fc_scan(int (*hit)(float, float), int back, int first) {
    for (int y = 2; y < TANK_H; y += 4)
        for (int x = 2; x < TANK_W; x += 4) {
            int id = hit(x, y), k = 0;
            if (!id) continue;
            while (k < s_fc.n && s_fc.f[k].id != id) k++;
            if (k == s_fc.n) {
                if (k == FOCUS_MAX) continue;
                s_fc.f[s_fc.n++] = (focus_t){ id, x, y, x, y, x, y, (id == back ? FOCUS_BACK : 0) | (id == first ? FOCUS_FIRST : 0) };
            }
            focus_t *f = &s_fc.f[k];   /* w, h hold the far corner until the sweep is done */
            if (x < f->x) f->x = x;
            if (x > f->w) f->w = x;
            if (y > f->h) f->h = y;
        }
    for (int k = 0; k < s_fc.n; k++) {
        focus_t *f = &s_fc.f[k];
        int cx = (f->x + f->w) / 2, cy = (f->y + f->h) / 2;
        if (hit(cx, cy) == f->id) { f->tx = cx; f->ty = cy; }
        f->w += 4 - f->x; f->h += 4 - f->y;
    }
}
static void fc_outside(void) { s_fc.f[s_fc.n++] = (focus_t){ 999, 0, 0, 0, 0, 4, 4, FOCUS_BACK | FOCUS_HIDDEN }; }

static int name_page(void) {
    int p = setup_page();
    return setup_active() && !setup_evo_black()
        && (p == SETUP_PG_NAME_A || p == SETUP_PG_NAME_B || p == SETUP_PG_NAME_NEW || p == SETUP_PG_RENAME || p == SETUP_PG_LAB_NAME);
}
static int fc_slot(const focus_t *f) { return name_page() && f->id >= SETUP_HIT_SLOT0 && f->id < SETUP_HIT_SLOT0 + FISH_NAME_MAX; }

/* what owns the glass, in the touch port's own order */
static void fc_list(void) {
    s_fc.n = 0;
    if (touch_port_confirm_up()) fc_scan(render_reset_hit, RESET_BTN_BACK, RESET_BTN_BACK);
    else if (setup_active()) {
        fc_scan(hit_setup, setup_is_place() ? SETUP_HIT_NEXT : SETUP_HIT_BACK, SETUP_HIT_NEXT);
        for (int k = 0; k < s_fc.n; k++)
            if (fc_slot(&s_fc.f[k])) { s_fc.f[k].y = PAGE_Y + SETUP_SLOT_Y - 8; s_fc.f[k].h = SETUP_SLOT_H + 16; s_fc.f[k].ty = PAGE_Y + SETUP_SLOT_Y + SETUP_SLOT_H / 2; }
    } else if (render_gift_up(&tank)) fc_scan(hit_gift, 0, GIFT_HIT_NO);
    else if (touch_port_shelf()) {
        if (s_swap_i >= 0) return;
        if (s_sh_tlnote) fc_outside();
        else if (s_sh_moving) fc_scan(hit_shelf, SHELF_TAP_LIBRARY, 0);
        else if (s_sh_lib && s_sh_note) fc_scan(hit_library_note, 1, 1);
        else if (s_sh_lib) fc_scan(hit_library, LIB_TAP_BACK, LIB_TAP_ROW0);
        else if (s_sh_ren) fc_scan(render_shelf_rename_hit, SHK_BACK, SHK_CHAR0);
        else if (s_sh_rm) fc_scan(hit_remove, SHM_TAP_BACK, SHM_TAP_BACK);
        else if (s_sh_card != -1) { fc_scan(hit_shelf_card, 0, 0); fc_outside(); }
        else fc_scan(hit_shelf, SHELF_TAP_CLOSE, SHELF_TAP_SLOT0);
    } else if (touch_port_settings()) render_focus_settings(&s_fc);
    else if (touch_port_updates()) fc_scan(updates_page_tap, updates_page_tap(PAGE_X + UPD_CLOSE_X + 8, PAGE_Y + UPD_CLOSE_Y + 8), 0);
    else if (touch_port_milestones()) render_focus_keeper(&tank, &s_fc);
    else if (touch_port_shop()) render_focus_shop(&tank, &s_fc);
    else if (touch_port_collection()) render_focus_collection(&tank, &s_fc);
    else render_focus_give(&tank, &s_fc);
}

static int fc_visible(void) { return clock_us < s_fc_until; }
static int fc_first(void) {
    int any = -1;
    for (int k = 0; k < s_fc.n; k++) {
        if (s_fc.f[k].flags & FOCUS_HIDDEN) continue;
        if (s_fc.f[k].flags & FOCUS_FIRST) return k;
        if (any < 0) any = k;
    }
    return any;
}
/* list again: the same button stays chosen if the page still has it where it was */
static void fc_refresh(void) {
    focus_t was = { 0 };
    if (s_fc_at >= 0 && s_fc_at < s_fc.n) was = s_fc.f[s_fc_at];
    fc_list();
    s_fc_scanned = clock_us;
    s_fc_at = -1;
    for (int k = 0; k < s_fc.n && was.id; k++)
        if (s_fc.f[k].id == was.id && abs(s_fc.f[k].x - was.x) < 12 && abs(s_fc.f[k].y - was.y) < 12) s_fc_at = k;
    if (s_fc_at < 0) { s_fc_at = fc_first(); s_fc_spin = 0; }
    if (s_fc_spin && (s_fc_at < 0 || !(fc_slot(&s_fc.f[s_fc_at]) || s_fc.f[s_fc_at].flags & FOCUS_DIAL))) s_fc_spin = 0;
}
static void fc_show(void) { s_fc_until = clock_us + FOCUS_SHOWN_US; }
static void fc_hide(void) { s_fc_until = 0; s_fc_spin = 0; }

static void press_at(int x, int y, int held) {
    if (s_pr_on) return;
    s_pr_on = 1; s_pr_held = held; s_pr_x = x; s_pr_y = y; s_pr_t0 = clock_us;
    host_finger(1, x, y);
}
static void press_step(void) {
    if (!s_pr_on) return;
    int64_t age = clock_us - s_pr_t0;
    if (age < PRESS_MIN_US || (s_pr_held && age < PRESS_MAX_US)) { host_finger(1, s_pr_x, s_pr_y); return; }
    s_pr_on = 0;
    host_finger(0, s_pr_x, s_pr_y);
    s_fc_scanned = 0;
}

/* pages repaint only what changed, so the ring puts back what it covered */
static uint32_t s_ring_at[5 * 2 * (TANK_W + TANK_H)];
static uint16_t s_ring_px[5 * 2 * (TANK_W + TANK_H)];
static int s_ring_n;
static void ring_px(int at, uint16_t c) {
    s_ring_at[s_ring_n] = (uint32_t)at; s_ring_px[s_ring_n++] = fb[at];
    fb[at] = c;
}
static void fc_undraw(void) { while (s_ring_n) { s_ring_n--; fb[s_ring_at[s_ring_n]] = s_ring_px[s_ring_n]; } }

static void fc_draw(void) {
    if (!fc_visible() || s_shelf_want) return;
    if (clock_us - s_fc_scanned > 200000) fc_refresh();
    if (s_fc_at < 0 || s_fc_at >= s_fc.n) return;
    const focus_t *f = &s_fc.f[s_fc_at];
    const uint16_t in = s_fc_spin ? 0xFFFF : 0xFEA8, ink = 0x0861;
    for (int k = 0; k < 5; k++) {
        const uint16_t c = k == 0 || k == 4 ? ink : in;
        int x0 = f->x - 3 + k, y0 = f->y - 3 + k, x1 = f->x + f->w + 2 - k, y1 = f->y + f->h + 2 - k;
        if (x0 < k) x0 = k;
        if (y0 < k) y0 = k;
        if (x1 > TANK_W - 1 - k) x1 = TANK_W - 1 - k;
        if (y1 > TANK_H - 1 - k) y1 = TANK_H - 1 - k;
        for (int x = x0; x <= x1; x++) { ring_px(y0 * TANK_W + x, c); ring_px(y1 * TANK_W + x, c); }
        for (int y = y0 + 1; y < y1; y++) { ring_px(y * TANK_W + x0, c); ring_px(y * TANK_W + x1, c); }
    }
}

static int page_open(void) {
    return touch_port_confirm_up() || setup_active() || render_gift_up(&tank) || touch_port_shelf() || s_shelf_want || touch_port_settings()
        || touch_port_updates() || touch_port_milestones() || touch_port_shop() || touch_port_collection() || touch_port_battery() || adv_up()
        || render_give_modal_step(&tank) != RENDER_GM_OFF;
}
EMSCRIPTEN_KEEPALIVE int pt_page_open(void) { return page_open() ? 1 : 0; }
static int locked(void) { return touch_port_touch_lock() && !touch_port_shelf() && !setup_active(); }

static void step_creature(int dir) {
    static const int CRIT[] = { RENDER_CARD_SNAIL, RENDER_CARD_SHRIMP, RENDER_CARD_URCHIN, RENDER_CARD_SEAHORSE, RENDER_CARD_CRAB, RENDER_CARD_OCTOPUS };
    int all[N_FISH_MAX + 6], n = 0, at = -1, now = touch_port_selected();
    for (int i = 0; i < tank.n_fish && i < N_FISH_MAX; i++) all[n++] = i;
    for (int i = 0; i < 6; i++) if (render_critter_here(&tank, CRIT[i])) all[n++] = CRIT[i];
    if (!n) return;
    for (int i = 0; i < n; i++) if (all[i] == now) at = i;
    at = at < 0 ? (dir > 0 ? 0 : n - 1) : (at + dir + n) % n;
    touch_port_select(all[at], clock_us);
    tank_emit(TEV_WHEEL_TICK, -1);
}

static void click_bare(void) {
    if (notice_current()) { notice_dismiss(); return; }
    if (tank.tool != TOOL_HAND) return;
    int sel = touch_port_selected();
    if (sel < 0) { step_creature(1); return; }
    if (sel < tank.n_fish) {
        touch_port_select(-1, clock_us);
        if (tank_evo_ready(&tank.fish[sel]) && !tank.fish[sel].away) setup_begin_evolve_tank(&tank, sel);
        else { touch_port_show_milestones(true); render_milestones_show_fish(&tank, sel); }
        fc_show();
        return;
    }
    int x, y, w, h;
    if (render_crit_name_box(sel, &x, &y, &w, &h)) press_at(x + w / 2, y + h / 2, 0);
}

static void click(void) {
    if (!page_open()) { click_bare(); return; }
    int seen = fc_visible();
    fc_refresh();
    fc_show();
    if (s_fc_at < 0) {                       /* a card with nothing on it but its close */
        for (int k = 0; k < s_fc.n; k++) if (s_fc.f[k].flags & FOCUS_BACK) press_at(s_fc.f[k].tx, s_fc.f[k].ty, 0);
        return;
    }
    if (!seen) return;                       /* the first click only shows where the dial is */
    const focus_t *f = &s_fc.f[s_fc_at];
    if (f->flags & FOCUS_DIAL) { s_fc_spin = !s_fc_spin; return; }
    if (!fc_slot(f)) { press_at(f->tx, f->ty, 1); return; }
    if (!s_fc_spin) { s_fc_spin = 1; setup_activate(&tank, f->id); return; }
    int next = f->id + 1;                    /* the next letter, or off the wheel after the last */
    s_fc_spin = 0;
    for (int k = 0; k < s_fc.n; k++)
        if (s_fc.f[k].id == next && fc_slot(&s_fc.f[k])) { s_fc_at = k; s_fc_spin = 1; setup_activate(&tank, next); return; }
    s_fc_at = fc_first();
}

static void back(void) {
    if (s_fc_spin) { s_fc_spin = 0; fc_show(); return; }
    if (page_open()) {
        fc_refresh();
        for (int k = 0; k < s_fc.n; k++) if (s_fc.f[k].flags & FOCUS_BACK) { press_at(s_fc.f[k].tx, s_fc.f[k].ty, 0); return; }
        return;
    }
    if (notice_current()) notice_dismiss();
    else if (tank.tool != TOOL_HAND) { render_breed_close(); tank_set_tool(&tank, TOOL_HAND); }
    else touch_port_select(-1, clock_us);
}

static int page_up(int key) {
    return key == KEY_SHOP ? touch_port_shop() : key == KEY_SETTINGS ? touch_port_settings() : key == KEY_VISITORS ? touch_port_collection()
         : key == KEY_TANKS ? touch_port_shelf() || s_shelf_want : touch_port_milestones();
}
static void open_page(int key) {
    if (touch_port_confirm_up() || setup_active() || render_gift_up(&tank) || s_swap_i >= 0) return;
    const int shut = page_up(key);
    if (touch_port_milestones()) progression_ack_milestones(&tank);
    if (touch_port_shelf()) shelf_close();
    s_shelf_want = 0;
    if (tank.tool != TOOL_HAND) { render_breed_close(); tank_set_tool(&tank, TOOL_HAND); }
    touch_port_dismiss();
    if (shut) { fc_hide(); return; }
    if (key == KEY_SHOP) touch_port_show_shop(true);
    else if (key == KEY_SETTINGS) touch_port_show_settings(true);
    else if (key == KEY_VISITORS) touch_port_show_collection(true);
    else if (key == KEY_TANKS) shelf_toggle();
    else touch_port_show_milestones(true);
    fc_show();
    s_fc.n = 0;
    s_fc_scanned = 0;
}

EMSCRIPTEN_KEEPALIVE void pt_key(int key, int down) {
    if (!ready || asleep) return;
    if (!down) { if (key == KEY_CLICK) s_pr_held = 0; return; }
    if (finger_down || s_pr_on || locked()) return;
    tank_handled(&tank);
    if (key == KEY_CLICK) click();
    else if (key == KEY_BACK) back();
    else if (key != KEY_FEED && key != KEY_LIGHT) open_page(key);
    else if (!page_open() && tank.tool == TOOL_HAND) {
        if (key == KEY_LIGHT) tank_toggle_light(&tank);
        else if (key == KEY_FEED) tank_feed(&tank, TANK_W / 2.0f, 3);
    }
}

EMSCRIPTEN_KEEPALIVE void pt_dial(int dir) {
    if (!ready || asleep || finger_down || s_pr_on || !dir || locked()) return;
    dir = dir > 0 ? 1 : -1;
    tank_handled(&tank);
    if (!page_open()) { if (tank.tool == TOOL_HAND) step_creature(dir); return; }
    int seen = fc_visible();
    fc_refresh();
    fc_show();
    if (!seen || s_fc_at < 0) return;
    if (s_fc_spin && s_fc.f[s_fc_at].flags & FOCUS_DIAL) { bright_move(((s_bright + (dir < 0 ? SET_BRT_STEP - 1 : 0)) / SET_BRT_STEP + dir) * SET_BRT_STEP); tank_emit(TEV_WHEEL_TICK, -1); return; }
    if (s_fc_spin) { setup_activate(&tank, dir > 0 ? SETUP_HIT_UP : SETUP_HIT_DOWN); return; }
    for (int k = 0; k < s_fc.n; k++) {
        s_fc_at = (s_fc_at + dir + s_fc.n) % s_fc.n;
        if (!(s_fc.f[s_fc_at].flags & FOCUS_HIDDEN)) break;
    }
    tank_emit(TEV_WHEEL_TICK, -1);
}

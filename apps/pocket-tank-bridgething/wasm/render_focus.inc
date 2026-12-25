/* render_focus.inc: included at the end of render.c, for the page layouts that are private to it. */
#include "focus.h"

static void fc_add(focus_list_t *l, int id, int x, int y, int w, int h, int tx, int ty, int flags) {
    if (l->n < FOCUS_MAX) l->f[l->n++] = (focus_t){ id, PAGE_X + x, PAGE_Y + y, w, h, PAGE_X + tx, PAGE_Y + ty, flags };
}
static void fc_box(focus_list_t *l, int id, int x, int y, int w, int h, int flags) {
    fc_add(l, id, x, y, w, h, x + w / 2, y + h / 2, flags);
}
static void fc_beside(focus_list_t *l) { fc_add(l, 999, 0, 0, 0, 0, 4, 4, FOCUS_BACK | FOCUS_HIDDEN); }

bool render_focus_give(const tank_t *t, focus_list_t *l) {
    if (gm_eval(t) == RENDER_GM_OFF) return false;
    for (int k = RENDER_GM_TAP_GIVE; k < RENDER_GM_TAP_GIVE + 12; k++) {
        int x, y;
        if (!render_give_modal_button(t, k, &x, &y)) continue;
        const bool row = k == RENDER_GM_TAP_LEFT || k == RENDER_GM_TAP_RIGHT;
        const int w = row ? GM_W - 24 : GM_BTN_W, h = row ? GM_ROW_H : GM_BTN_H;
        fc_box(l, 900 + k, x - w / 2 - PAGE_X, y - h / 2 - PAGE_Y, w, h,
               k == RENDER_GM_TAP_BACK || k == RENDER_GM_TAP_OK ? FOCUS_BACK | FOCUS_FIRST : 0);
    }
    return true;
}

void render_focus_keeper(const tank_t *t, focus_list_t *l) {
    if (render_focus_give(t, l)) return;
    fry_req_t req[FRY_REQ_MAX]; bool staged;
    const int nreq = progression_next_fry(t, req, &staged);
    if (g_ms_caption[0]) {
        int idx;
        const bool many = !g_ms_tip && ms_group(t, nreq, &idx) > 1;
        const int ay = ms_modal_y(t) + MSP_ARROW_IN;
        if (many) {
            fc_box(l, 1, MSP_MODAL_X + MSP_ARROW_IN, ay, MSP_ARROW_W, MSP_ARROW_H, 0);
            fc_box(l, 2, MSP_MODAL_X + MSP_MODAL_W - MSP_ARROW_IN - MSP_ARROW_W, ay, MSP_ARROW_W, MSP_ARROW_H, FOCUS_FIRST);
        }
        if (ms_card(t)) {
            if (tank_evo_ready(&t->fish[g_ms_row]) && !t->fish[g_ms_row].away) {
                int x, y, w, h; ms_evolve_box(t, &x, &y, &w, &h);
                fc_box(l, 3, x, y, w, h, 0);
            }
            int id[5]; const int n = ms_card_btns(t, g_ms_row, id), y = ms_card_btn_y(t);
            if (give_look(t, g_ms_row) != GV_LEAVING)
                for (int i = 0; i < n; i++) fc_box(l, 10 + id[i], ms_card_icon_x(n, i), y, MSP_CARD_ICON, MSP_CARD_ICON, 0);
        }
        if (g_ms_kind >= 0 && !g_ms_tip)
            fc_box(l, 4, MSP_MODAL_X + (MSP_MODAL_W - MSP_HOW_W) / 2, MSP_FRY_MODAL_Y + ms_modal_h(t) - 10 - MSP_HOW_H, MSP_HOW_W, MSP_HOW_H, 0);
        fc_beside(l);
        return;
    }
    for (int r = 0; r < MSP_ROWS; r++) {
        const int y = MSP_ROW_Y0 + r * MSP_ROW_H;
        const bool fry = r == t->n_fish && nreq > 0;
        if (r < t->n_fish) fc_add(l, 20 + r, 20, y, MSP_BADGE_X0 - 28, MSP_ROW_H, 100, y + MSP_ROW_H / 2, r ? 0 : FOCUS_FIRST);
        else if (fry) fc_add(l, 40, 20, y, PAGE_W - 40, MSP_ROW_H, MSP_BADGE_X0 + 14, y + MSP_ROW_H / 2, 0);   /* its first step: the arrows go on */
        else if (r == MSP_WAIT_ROW && progression_bowl_has()) fc_box(l, 41, 24, y, PAGE_W - 48, MSP_ROW_H, 0);
    }
    if (tank_badge_n(t) > 0)
        fc_add(l, 42, MSP_TBADGE_X0 - 4, MSP_TANK_Y - 4, MSP_TANK_PER_ROW * MSP_BADGE_DX, 40, MSP_TBADGE_X0 + 14, MSP_TANK_Y + 16, 0);
    for (int b = 0; b < MSF_N; b++) {
        int x, y; render_ms_foot_box(b, &x, &y);
        fc_box(l, 50 + b, x, y, MSP_FOOT_SQ, MSP_FOOT_SQ, b == MSF_CLOSE ? FOCUS_BACK : 0);
    }
}

void render_focus_shop(const tank_t *t, focus_list_t *l) {
    if (g_shp_earn) { fc_beside(l); return; }
    if (g_shp_modal >= 0) {
        const int m = g_shp_modal, y = SHP_MODAL_Y + SHP_MODAL_H - 12 - MSP_HOW_H, mid = SHP_MODAL_X + SHP_MODAL_W / 2;
        const bool item = m < SHP_MODAL_LAB, owned = item && (t->sd_unlocks & SD_ITEMS[m].bit);
        if (m == SHP_MODAL_FRY)
            for (int k = 0; k < FRY_OFFER_N; k++) {
                fry_offer_t o; progression_fry_offer(k, &o);
                if (!o.sold) fc_box(l, 60 + k, SHP_FRY_BOX_X(k), SHP_FRY_BOX_Y, SHP_FRY_BOX_W, SHP_FRY_BOX_H, 0);
            }
        if (item && !g_shp_up && owned && !(SD_ITEMS[m].bit & SD_CRIT_BITS) && tank_decor_placeable(m)) {
            fc_box(l, 64, SHP_TWO_X0, y, MSP_HOW_W, MSP_HOW_H, FOCUS_FIRST);
            fc_box(l, 65, SHP_TWO_X1, y, MSP_HOW_W, MSP_HOW_H, 0);
        } else {
            const int w = item && (g_shp_up || (owned && (SD_ITEMS[m].bit & SD_CRIT_BITS))) ? SHP_BTN_W : MSP_HOW_W;
            fc_box(l, 66, mid - w / 2, y, w, MSP_HOW_H, FOCUS_FIRST);
        }
        fc_beside(l);
        return;
    }
    for (int r = g_shp_page * SHP_PER_PAGE; r < shp_rows(t) && r < (g_shp_page + 1) * SHP_PER_PAGE; r++) {
        const int at = r - g_shp_page * SHP_PER_PAGE, y = SHP_ROW_Y0 + at * SHP_ROW_DY, i = shp_item(t, r);
        const bool item = i >= 0 && i < SHOP_ROW_BREED;
        fc_add(l, 70 + at, 20, y - 8, SHP_BTN_X - 32, SHP_ROW_DY - 4, 80, y + 16, at ? 0 : FOCUS_FIRST);
        if (item && ((t->sd_shelved & SD_ITEMS[i].bit) || shp_upgradable(t, i)))
            fc_box(l, 80 + at, SHP_BTN_X, y, SHP_BTN_W, SHP_BTN_H, 0);   /* PUT BACK or UPGRADE: its own tap beside the row's */
    }
    if (shp_pages(t) > 1) {
        if (g_shp_page > 0) fc_box(l, 90, SHP_ARROW_X0, SHP_ARROW_Y, SHP_ARROW_W, SHP_ARROW_H, 0);
        if (g_shp_page < shp_pages(t) - 1) fc_box(l, 91, SHP_ARROW_X1, SHP_ARROW_Y, SHP_ARROW_W, SHP_ARROW_H, 0);
    }
    for (int b = 0; b < SHF_N; b++) {
        int x, y; shop_foot_box(b, &x, &y);
        fc_box(l, 100 + b, x, y, MSP_FOOT_SQ, MSP_FOOT_SQ, b == SHF_CLOSE ? FOCUS_BACK : 0);
    }
}

void render_focus_collection(const tank_t *t, focus_list_t *l) {
    (void)t;
    if (g_coll_sel >= 0) { fc_beside(l); return; }
    for (int c = 0; c < COLL_PAGE && g_coll_page * COLL_PAGE + c < collection_count(); c++)
        fc_box(l, 110 + c, COLL_X0 + c % COLL_COLS * COLL_CW, COLL_Y0 + c / COLL_COLS * COLL_CH, COLL_CW, COLL_CH, 0);
    for (int r = 0; r < 2; r++) {
        int x, y;
        if (render_collection_arrow(r, &x, &y))
            fc_box(l, 130 + r, x - PAGE_X - RENDER_CRIT_NAV_W / 2, y - PAGE_Y - RENDER_CRIT_NAV_W / 2, RENDER_CRIT_NAV_W, RENDER_CRIT_NAV_W, 0);
    }
    fc_box(l, 132, MSP_CLOSE_X, MSP_CLOSE_Y, MSP_CLOSE_W, MSP_CLOSE_H, FOCUS_BACK);
}

void render_focus_settings(focus_list_t *l) {
    int x, y, w, h;
    if (render_gfx_page()) {
        for (int k = 1; k <= GFXP_BOX_N; k++) {
            const int b = k % GFXP_BOX_N;   /* BACK is box 0, and last on the page */
            render_gfx_page_box(b, &x, &y, &w, &h);
            fc_box(l, 160 + b, x, y, w, h, b == GFXP_BOX_BACK ? FOCUS_BACK : 0);
        }
        return;
    }
    /* LINK has no radio here */
    fc_box(l, 139, SET_SEG_X, SET_SEG_Y(SET_ROW1_Y), SET_SPAN_W, SET_SEG_H, FOCUS_FIRST | FOCUS_DIAL);
    for (int k = 0; k < 2; k++) fc_box(l, 144 + k, SET_SEG_X + k * SET_SEG_DX, SET_SEG_Y(SET_ROW2_Y), SET_SEG_W, SET_SEG_H, 0);
    fc_box(l, 140, SET_SEG_X, SET_SEG_Y(SET_ROW3_Y), SET_ARW_W, SET_SEG_H, 0);
    fc_box(l, 141, SET_SEG_X + SET_SPAN_W - SET_ARW_W, SET_SEG_Y(SET_ROW3_Y), SET_ARW_W, SET_SEG_H, 0);
    for (int k = 0; k < 2; k++) fc_box(l, 142 + k, SET_SEG_X + k * SET_SEG_DX, SET_SEG_Y(SET_ROW4_Y), SET_SEG_W, SET_SEG_H, 0);
    for (int b = 0; b < 4; b++) {
        static const int BOX[4] = { SET_BOX_TILE, SET_BOX_GFX, SET_BOX_UPDATES, SET_BOX_CLOSE };
        render_settings_box(BOX[b], &x, &y, &w, &h);
        fc_box(l, 150 + b, x, y, w, h, b == 3 ? FOCUS_BACK : 0);
    }
}

/* tankwasm.c — Pocket Tank as a Bridgething webapp module.
 *
 * Their sim, renderer, keeper loop and 14.3M model, on the Car Thing's
 * 800 x 480 glass (TANK_CARTHING). The page drives tick / touch / sleep and
 * blits the RGBA frame. Silent. No tank-link.
 *
 * Pocket Tank is by StratoBuilds, PolyForm Noncommercial 1.0.0.
 */
#include "advisor.h"
#include "advanced.h"
#include "audio.h"
#include "collection.h"
#include "focus.h"
#include "host_board.h"
#include "jelly.h"
#include "notice.h"
#include "progression.h"
#include "render.h"
#include "setup.h"
#include "shelf.h"
#include "tank.h"
#include "tank_events.h"
#include "touch_port.h"
#include "update.h"
#include "version.h"

#include <emscripten.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

int setenv(const char *name, const char *value, int overwrite);
bool advisor_llm_damaged(void);

void persist_force_unix(int64_t t);

static tank_t tank;
static uint16_t *fb, *scene, *card, *give, *gift;
static uint8_t *vig;
static uint32_t *dirty;
static uint8_t *rgba;
static int llm_ok;
static int asleep;
static int ready;
static int64_t clock_us = 5000000;
static double slept_from;
static int finger_down, finger_x, finger_y;

#define SH_CARD_GLASS (-10)
static int s_sh_page, s_sh_card = -1;
static int s_sh_lib, s_lib_pg, s_sh_note, s_sh_pick, s_pick = -1;
static int s_sh_ren, s_sh_rm, s_sh_moving, s_mv_pos;
static int s_sh_tlnote, s_shelf_want, s_shelf_from_ms;
static uint16_t *s_shelf_page, *s_sh_thumbs, *s_shelf_thumb;
static int s_shelf_baked;
static shelf_rename_t s_shr;
static const uint16_t *s_shr_thumb;
static int s_rm_refund, s_rm_n[3], s_rm_press, s_rm_down;
static float s_rm_hold;
static int64_t s_rm_t0, s_hold_t0;
static float s_hold_x, s_hold_y;
static int s_hold_down;
static int s_swap_i = -1;
static int64_t s_swap_t0;
static int s_swap_go;

#define BRIGHT_AUTO 200
static int s_bright = 100, s_bright_auto, s_bright_out = -1;
static int64_t s_bright_us = -1000000;

/* the keeper moved the slider: the page picks the new level up after the tick */
static void bright_move(int pct) {
    s_bright = s_bright_out = pct < SET_BRT_MIN ? SET_BRT_MIN : pct > 100 ? 100 : pct;
    s_bright_auto = 0;
    s_bright_us = clock_us;
}
/* off keeps the level the sensor last chose */
static void bright_auto(int on) {
    if (on == s_bright_auto) return;
    if (!on) { bright_move(s_bright); return; }
    s_bright_auto = 1; s_bright_out = BRIGHT_AUTO; s_bright_us = clock_us;
}

static double now_s(void) { return emscripten_get_now() / 1000.0; }

static void *must_alloc(size_t n) {
    void *p = calloc(1, n);
    if (!p) {
        fprintf(stderr, "tankwasm: out of memory\n");
        abort();
    }
    return p;
}

static void caches(void) {
    size_t n = (size_t)TANK_W * TANK_H;
    fb = must_alloc(n * sizeof(uint16_t));
    scene = must_alloc(n * sizeof(uint16_t));
    vig = must_alloc(render_vignette_cache_bytes());
    card = must_alloc((size_t)RENDER_CARD_W * RENDER_CARD_H * sizeof(uint16_t));
    give = must_alloc((size_t)GIFT_CARD_W * GIFT_CARD_H * sizeof(uint16_t));
    gift = must_alloc((size_t)GIFT_CARD_W * GIFT_CARD_H * sizeof(uint16_t));
    dirty = must_alloc((size_t)RENDER_DIRTY_WORDS * sizeof(uint32_t));
    rgba = must_alloc(n * 4);
    render_set_depth_buf(must_alloc(render_depth_buf_bytes()));
    render_set_scene_cache(scene);
    render_set_vignette_cache(vig);
    render_set_card_cache(card);
    render_set_modal_cache(give, gift);
    render_set_dirty_mask(dirty);
}

static void boot_tank(int skip_setup) {
    static int more_ready;
    if (!more_ready) { collection_set_more(must_alloc(collection_more_size())); more_ready = 1; }
    tank_init(&tank, (uint32_t)time(NULL) ^ 0xC0FFEEu);
    shelf_boot(clock_port_now_unix());
    progression_boot(&tank);
    notice_sync(&tank);
    audio_set_volume(0);
    if (llm_ok && advisor_llm_damaged()) notice_model_damaged();
    if (skip_setup && progression_setup_pending()) progression_setup_done(&tank);
    if (!skip_setup && progression_setup_pending()) setup_begin(&tank);
    if (!touch_port_init()) {
        fprintf(stderr, "tankwasm: touch port found no chip\n");
        abort();
    }
    touch_port_set_bias(0);
    touch_port_set_quiet(false);
}

static advisor_fn brain(void) {
    return llm_ok ? advisor_llm : advisor_rules;
}

static void reload_after_swap(void) {
    tank_init(&tank, (uint32_t)time(NULL) ^ 0xC0FFEEu);
    shelf_boot(clock_port_now_unix());
    progression_boot(&tank);
    notice_sync(&tank);
    if (progression_setup_pending()) setup_begin(&tank);
}

static void shelf_free(void) {
    free(s_shelf_page); s_shelf_page = NULL;
    free(s_sh_thumbs); s_sh_thumbs = NULL;
    free(s_shelf_thumb); s_shelf_thumb = NULL;
    render_shelf_free();
    s_shelf_baked = 0;
}

static void shelf_close(void) {
    shelf_free();
    touch_port_show_shelf(false);
    s_sh_card = -1; s_sh_lib = 0; s_sh_ren = 0; s_sh_rm = 0;
    s_sh_moving = 0; s_sh_pick = 0; s_sh_note = 0; s_sh_tlnote = 0;
    if (s_shelf_from_ms && touch_port_touch_lock()) s_shelf_from_ms = 0;
    else if (s_shelf_from_ms) { s_shelf_from_ms = 0; touch_port_show_milestones(true); }
}

static void shelf_toggle(void) {
    if (touch_port_shelf()) { shelf_close(); return; }
    if (setup_active() || touch_port_confirm_up()) return;
    touch_port_dismiss();
    s_shelf_want = 1;
    s_sh_page = shelf_now()->pos / 8;
    s_sh_card = -1; s_sh_lib = 0; s_shelf_from_ms = 0;
    s_sh_ren = 0; s_sh_rm = 0; s_sh_moving = 0; s_sh_pick = 0; s_sh_note = 0; s_sh_tlnote = 0;
}

static int shelf_pages(void) {
    int top = shelf_now()->pos;
    for (int i = 0; i < shelf_count(); i++) if (shelf_get(i)->pos > top) top = shelf_get(i)->pos;
    int p = (top + 2 + 7) / 8;
    return p > SHELF_POS_MAX / 8 ? SHELF_POS_MAX / 8 : p;
}

static int shelf_price(void) { return shelf_count_type(0) > 0 ? SHELF_NEW_PRICE : 0; }

static const shelf_tank_t *sh_card_tank(void) {
    return s_sh_card == SH_CARD_GLASS ? shelf_now() : shelf_get(s_sh_card);
}
static int sh_card_index(void) { return s_sh_card == SH_CARD_GLASS ? -1 : s_sh_card; }

static void shelf_swap_in(int i) {
    const shelf_tank_t *t = shelf_get(i);
    if (!t) return;
    int tw, th; render_shelf_thumb_size(&tw, &th);
    touch_port_confirm_answer(-1);
    if (!progression_save(&tank)) return;
    progression_carry_t c; progression_carry_take(&tank, &c);
    if (!shelf_swap(i, s_shelf_thumb, s_shelf_thumb ? tw : 0, s_shelf_thumb ? th : 0, &c, sizeof c, clock_port_now_unix()))
        return;
    reload_after_swap();
    shelf_close();
}

static void shelf_render(uint16_t *out) {
    int tw, th; render_shelf_thumb_size(&tw, &th);
    float swap_t = s_swap_i >= 0 ? (clock_us - s_swap_t0) / 1e6f : -1;
    if (swap_t >= 0) { s_shelf_baked = 0; render_shelf_card_swapping(swap_t); }
    if (!s_shelf_page) s_shelf_page = must_alloc((size_t)TANK_W * TANK_H * 2);
    if (!s_sh_thumbs) s_sh_thumbs = must_alloc((size_t)tw * th * 2 * 8);
    if (!s_shelf_baked) {
        if (s_sh_lib) {
            render_library_set_page(s_lib_pg + 1, 2);
            if (s_lib_pg == 1) {
                library_row_t r[2] = {
                    { "PIRANHAS", "A HUNGRY SHOAL IN DARK WATER. TAP TO DROP MEAT.", NULL, true, false, 0, false, true },
                    { "MINNOWS", "HUNDREDS OF TINY FISH MOVING AS ONE. TAP, DRAG OR FEED.", NULL, true, false, 0, false, true } };
                render_library(s_shelf_page, TANK_W, r, 2, (int)tank.sd_balance, "MORE KINDS OF TANK ARE COMING");
                if (s_sh_note) render_library_note(s_shelf_page, TANK_W);
            } else {
                library_row_t r[2] = {
                    { "FISH TANK", "FISH THAT THINK FOR THEMSELVES. FEED THEM, TEND THE TANK, WATCH THEM GROW.",
                      s_shelf_thumb, false, true, shelf_price(), false, false },
                    { "JELLY TANK", "GLOWING JELLIES DRIFTING IN THE DARK. NOTHING TO DO BUT WATCH.",
                      NULL, true, false, 0, false, true } };
                render_library(s_shelf_page, TANK_W, r, 2, (int)tank.sd_balance, "MORE KINDS OF TANK ARE COMING");
                if (s_sh_note) render_library_note(s_shelf_page, TANK_W);
            }
        } else {
            shelf_slot_t sl[8]; const uint16_t *card_thumb = NULL;
            for (int j = 0; j < 8; j++) {
                int pos = s_sh_page * 8 + j, at = shelf_at_pos(pos);
                if (at == -1) sl[j] = (shelf_slot_t){ SHELF_NOW, shelf_now()->name, SHELF_TYPE_EXPERIMENTAL(shelf_now()->type), s_shelf_thumb };
                else if (at < 0) sl[j] = (shelf_slot_t){ SHELF_EMPTY, "", false, NULL };
                else {
                    const shelf_tank_t *t = shelf_get(at);
                    uint16_t *buf = s_sh_thumbs + (size_t)j * tw * th;
                    sl[j] = (shelf_slot_t){ t->time_mode == SHELF_TIME_PAUSED ? SHELF_PAUSED : SHELF_DORMANT, t->name,
                                            SHELF_TYPE_EXPERIMENTAL(t->type),
                                            shelf_thumb(at, buf, (size_t)tw * th) ? buf : NULL };
                    if (at == s_sh_card) card_thumb = sl[j].thumb;
                }
            }
            render_shelf_set_touch_lock(touch_port_touch_lock());
            if (s_sh_moving) {
                int at = shelf_at_pos(s_mv_pos);
                const shelf_tank_t *mt = at == -1 ? shelf_now() : shelf_get(at);
                render_shelf_set_move(true, s_mv_pos / 8 == s_sh_page ? s_mv_pos % 8 : -1, mt ? mt->name : "");
            } else render_shelf_set_move(false, -1, NULL);
            render_shelf(s_shelf_page, TANK_W, sl, s_sh_page + 1, shelf_pages());
            if (s_sh_tlnote) render_shelf_lock_note(s_shelf_page, TANK_W);
            const shelf_tank_t *t = sh_card_tank();
            const char *card_kind = !t ? "" : t->type == SHELF_TYPE_JELLY ? "JELLY TANK"
                : t->type == SHELF_TYPE_PIRANHA ? "PIRANHA TANK" : t->type == SHELF_TYPE_MINNOWS ? "MINNOW TANK" : "FISH TANK";
            if (s_sh_card == SH_CARD_GLASS) card_thumb = s_shelf_thumb;
            if (t && s_sh_ren) { s_shr_thumb = card_thumb; render_shelf_rename(s_shelf_page, TANK_W, NULL, &s_shr, 1, 0); }
            else if (t && s_sh_rm) { s_shr_thumb = card_thumb; render_shelf_remove(s_shelf_page, TANK_W, NULL, 0, NULL, 0, 1); }
            else if (t && s_sh_card == SH_CARD_GLASS) {
                shelf_slot_t cs = { SHELF_NOW, t->name, SHELF_TYPE_EXPERIMENTAL(t->type), card_thumb };
                render_shelf_card(s_shelf_page, TANK_W, &cs, card_kind, 0, -1);
            } else if (t) {
                shelf_slot_t cs = { t->time_mode == SHELF_TIME_PAUSED ? SHELF_PAUSED : SHELF_DORMANT, t->name,
                                    SHELF_TYPE_EXPERIMENTAL(t->type), card_thumb };
                int64_t now = clock_port_now_unix(), d = now > t->shelved_unix ? (now - t->shelved_unix) / 86400 : 0;
                render_shelf_card(s_shelf_page, TANK_W, &cs, card_kind, (int)d, -1);
            }
        }
        s_shelf_baked = 1;
    }
    render_shelf_card_swapping(-1);
    memcpy(out, s_shelf_page, (size_t)TANK_W * TANK_H * 2);
    if (swap_t > SWAP_PULSE_S + SWAP_FADE_S) { memset(out, 0, (size_t)TANK_W * TANK_H * 2); s_swap_go = 1; }
    else if (swap_t > SWAP_PULSE_S) render_fade(out, TANK_W, (int)(256 * (1 - (swap_t - SWAP_PULSE_S) / SWAP_FADE_S)));
    if (s_sh_rm && !s_sh_lib && sh_card_tank()) {
        shelf_slot_t cs = { SHELF_DORMANT, sh_card_tank()->name, false, s_shr_thumb };
        render_shelf_remove(out, TANK_W, &cs, s_rm_refund, s_rm_n, s_rm_hold, 2);
    }
    if (s_sh_ren && !s_sh_lib) {
        shelf_slot_t cs = { SHELF_DORMANT, "", false, s_shr_thumb };
        render_shelf_rename(out, TANK_W, &cs, &s_shr, 2, tank.clock);
    }
}

static void shelf_tap(float x, float y) {
    if (s_swap_i >= 0) return;
    s_shelf_baked = 0;
    if (s_sh_tlnote) { s_sh_tlnote = 0; touch_port_shelf_back(); return; }
    if (s_sh_moving) {
        int r = render_shelf_tap(x, y);
        if (r == SHELF_TAP_LIBRARY) { s_sh_moving = 0; touch_port_shelf_back(); }
        else if (r == SHELF_TAP_PREV && s_sh_page > 0) s_sh_page--;
        else if (r == SHELF_TAP_NEXT && s_sh_page < shelf_pages() - 1) s_sh_page++;
        else if (r >= SHELF_TAP_SLOT0) {
            int to = s_sh_page * 8 + r - SHELF_TAP_SLOT0, i = shelf_at_pos(s_mv_pos);
            bool ok = to == s_mv_pos || shelf_move(i, to);
            s_sh_moving = 0; touch_port_shelf_back();
            if (ok && to != s_mv_pos) tank_emit(TEV_CONFIRM, -1);
        }
        return;
    }
    if (s_sh_lib) {
        if (s_sh_note) {
            int r = render_library_note_tap(x, y);
            if (r == LNOTE_TAP_OK || r == LNOTE_TAP_OUTSIDE) s_sh_note = 0;
            return;
        }
        int r = render_library_tap(x, y, 2);
        if (r == LIB_TAP_PREV || r == LIB_TAP_NEXT) { s_lib_pg = r == LIB_TAP_NEXT; tank_emit(TEV_WHEEL_TICK, -1); return; }
        if (r == LIB_TAP_BACK) { s_sh_lib = 0; touch_port_shelf_back(); return; }
        if (s_lib_pg == 1 && (r == LIB_TAP_ROW0 || r == LIB_TAP_ROW0 + 1)) { s_sh_note = 1; return; }
        if (r == LIB_TAP_ROW0 + 1) { s_sh_note = 1; return; }
        if (r != LIB_TAP_ROW0) return;
        int price = shelf_price();
        if (tank.sd_balance < price || shelf_free_places() < 1) return;
        int i = price > 0 ? progression_buy_tank(&tank, price, clock_port_now_unix())
                          : shelf_new(SHELF_TYPE_FISH, clock_port_now_unix());
        if (i < 0) return;
        s_sh_lib = 0; s_sh_page = shelf_get(i)->pos / 8; touch_port_shelf_back();
        return;
    }
    if (s_sh_card >= 0 || s_sh_card == SH_CARD_GLASS) {
        int r = render_shelf_card_tap(x, y), i = s_sh_card;
        if (r == SHC_TAP_OUTSIDE) { s_sh_card = -1; touch_port_shelf_back(); }
        else if (r == SHC_TAP_RENAME) { s_sh_ren = 1; render_shelf_rename_begin(&s_shr, sh_card_tank()->name); }
        else if (i == SH_CARD_GLASS) { }
        else if (r == SHC_TAP_DORMANT || r == SHC_TAP_PAUSED) {
            int mode = r == SHC_TAP_PAUSED ? SHELF_TIME_PAUSED : SHELF_TIME_DORMANT;
            shelf_set_time(i, mode, clock_port_now_unix());
        } else if (r == SHC_TAP_SWAP) { s_swap_i = i; s_swap_t0 = clock_us; s_swap_go = 0; }
        else if (r == SHC_TAP_MORE) {
            s_sh_rm = 1; s_rm_refund = shelf_refund_value(i, s_rm_n); s_rm_hold = 0; s_rm_t0 = 0; s_rm_down = 1; s_rm_press = SHM_TAP_NONE;
        }
        return;
    }
    int r = render_shelf_tap(x, y);
    if (r == SHELF_TAP_CLOSE) shelf_close();
    else if (r == SHELF_TAP_TOUCH_LOCK) {
        int on = !touch_port_touch_lock();
        touch_port_set_touch_lock(on);
        tank_emit(TEV_CONFIRM, -1);
        if (on) s_sh_tlnote = 1;
    } else if (r == SHELF_TAP_SETTINGS) {
        if (!touch_port_touch_lock()) { shelf_close(); touch_port_show_settings(true); touch_port_settings_from_shelf(); }
    } else if (r == SHELF_TAP_LIBRARY) { s_sh_lib = 1; s_lib_pg = 0; }
    else if (r == SHELF_TAP_PREV && s_sh_page > 0) s_sh_page--;
    else if (r == SHELF_TAP_NEXT && s_sh_page < shelf_pages() - 1) s_sh_page++;
    else if (r >= SHELF_TAP_SLOT0) {
        int at = shelf_at_pos(s_sh_page * 8 + r - SHELF_TAP_SLOT0);
        if (at == -2) { s_sh_lib = 1; s_lib_pg = 0; }
        else if (at == -1) s_sh_card = SH_CARD_GLASS;
        else if (at >= 0) s_sh_card = at;
    }
}

static void shelf_rename_poll(void) {
    if (!s_sh_ren || !touch_port_shelf()) return;
    float x, y; int down = touch_port_finger(&x, &y);
    int r = render_shelf_rename_touch(&s_shr, x, y, down);
    if (r == SHR_TICK) tank_emit(TEV_WHEEL_TICK, -1);
    else if (r == SHR_CANCEL) { s_sh_ren = 0; s_shelf_baked = 0; }
    else if (r == SHR_DONE) {
        char nm[24]; render_shelf_rename_name(&s_shr, nm, sizeof nm);
        shelf_rename(sh_card_index(), nm);
        s_sh_ren = 0; s_shelf_baked = 0; tank_emit(TEV_CONFIRM, -1);
    }
}

static void shelf_remove_poll(void) {
    if (!s_sh_rm || !touch_port_shelf()) return;
    float x, y; int down = touch_port_finger(&x, &y);
    int h = render_shelf_remove_hit(x, y);
    if (down && !s_rm_down) { s_rm_press = h; s_rm_t0 = h == SHM_TAP_HOLD ? clock_us : 0; }
    if (down && s_rm_t0) {
        if (h != SHM_TAP_HOLD) { s_rm_t0 = 0; s_rm_hold = 0; }
        else s_rm_hold = (float)(clock_us - s_rm_t0) / (SHM_HOLD_S * 1e6f);
    }
    if (s_rm_hold >= 1.0f) {
        int i = s_sh_card;
        if (i >= 0) progression_remove_tank(&tank, i);
        s_sh_rm = 0; s_sh_card = -1; s_rm_t0 = 0; s_rm_hold = 0; s_shelf_baked = 0;
        touch_port_spend_press();
        if (s_sh_page > shelf_pages() - 1) s_sh_page = shelf_pages() - 1;
    } else if (!down && s_rm_down) {
        if (s_rm_t0) { s_rm_t0 = 0; s_rm_hold = 0; }
        else if ((h == SHM_TAP_BACK && s_rm_press == SHM_TAP_BACK) || (h == SHM_TAP_OUTSIDE && s_rm_press == SHM_TAP_OUTSIDE)) {
            s_sh_rm = 0; s_shelf_baked = 0;
        }
    }
    s_rm_down = down;
}

static void shelf_hold_poll(void) {
    float x, y; int down = touch_port_finger(&x, &y);
    if (!touch_port_shelf() || s_sh_lib || s_sh_card != -1 || s_sh_ren || s_sh_rm || s_sh_moving) {
        s_hold_t0 = 0; s_hold_down = down; return;
    }
    if (down && !s_hold_down) { s_hold_t0 = clock_us; s_hold_x = x; s_hold_y = y; }
    if (down && s_hold_t0 && ((x - s_hold_x) * (x - s_hold_x) + (y - s_hold_y) * (y - s_hold_y) > 24 * 24)) s_hold_t0 = 0;
    if (down && s_hold_t0 && clock_us - s_hold_t0 > 700000) {
        s_hold_t0 = 0;
        int r = render_shelf_tap(s_hold_x, s_hold_y);
        if (r >= SHELF_TAP_SLOT0) {
            int pos = s_sh_page * 8 + r - SHELF_TAP_SLOT0, at = shelf_at_pos(pos);
            if (at != -2) {
                s_sh_moving = 1; s_mv_pos = pos; s_shelf_baked = 0; tank_emit(TEV_WHEEL_TICK, -1);
                touch_port_spend_press();
            }
        }
    }
    s_hold_down = down;
}

static void apply_shop(int r) {
    if (r == SHOP_TAP_LAB) { touch_port_show_shop(false); setup_begin_lab(&tank); }
    else if (r >= SHOP_TAP_BG_USE) progression_bg_use(&tank, r - SHOP_TAP_BG_USE);
    else if (r >= SHOP_TAP_BG_BUY) progression_bg_buy(&tank, r - SHOP_TAP_BG_BUY);
    else if (r >= SHOP_TAP_PLACE) {
        int item = r - SHOP_TAP_PLACE;
        if (progression_unshelve(&tank, item) && tank_decor_placeable(item)) {
            touch_port_show_shop(false); setup_begin_place(&tank, item);
        }
    } else if (r >= SHOP_TAP_SHELVE) progression_shelve(&tank, r - SHOP_TAP_SHELVE);
    else if (r >= SHOP_TAP_FRY) {
        if (progression_buy_fry(&tank, r - SHOP_TAP_FRY)) touch_port_show_shop(false);
    } else if (r >= SHOP_TAP_SELL) progression_sell(&tank, r - SHOP_TAP_SELL);
    else if (r >= SHOP_TAP_MOVE) {
        touch_port_show_shop(false); setup_begin_place(&tank, r - SHOP_TAP_MOVE);
    } else if (r == SHOP_TAP_BUY + SHOP_ITEM_LAB) progression_lab_buy(&tank);
    else if (r == SHOP_TAP_BUY + SHOP_ITEM_BREED) progression_breed_buy(&tank);
    else if (r >= SHOP_TAP_BUY) {
        int item = r - SHOP_TAP_BUY;
        int had = progression_stage(&tank, item);
        if (progression_buy(&tank, item) && tank_decor_placeable(item) && !had) {
            touch_port_show_shop(false); setup_begin_place(&tank, item);
        }
    }
}

static void keeper_after_poll(float dt) {
    int ans = touch_port_confirm_take();
    if (ans == RESET_ANS_ERASE || ans == RESET_ANS_ERASE_WIFI) {
        progression_erase_all(&tank, (uint32_t)clock_us ^ 0xC0FFEEu, ans == RESET_ANS_ERASE_WIFI, NULL);
        tank_init(&tank, (uint32_t)time(NULL) ^ 0xC0FFEEu);
        shelf_boot(clock_port_now_unix());
        progression_boot(&tank);
        notice_sync(&tank);
        setup_begin(&tank);
    } else if (ans > 0) {
        progression_reset(&tank, (uint32_t)clock_us ^ 0xC0FFEEu);
        notice_sync(&tank);
        if (touch_port_shelf()) shelf_close();
        setup_begin(&tank);
    }
    int v = 0, w = touch_port_take_setting(&v);
    if (touch_port_take_shelf_return() && !touch_port_shelf()) {
        shelf_toggle();
        s_shelf_from_ms = s_shelf_want;
    }
    if (w == SET_TAP_BRIGHT || w == SET_TAP_BRIGHT_LIVE) bright_move(v);
    if (w == SET_TAP_AUTO_BRIGHT) bright_auto(v);
    if (w == SET_TAP_TANKS) { shelf_toggle(); s_shelf_from_ms = s_shelf_want; }
    (void)touch_port_take_adv();
    (void)touch_port_take_update();
    adv_tick(dt);
    if (s_swap_i >= 0 && !touch_port_shelf()) { s_swap_i = -1; s_swap_go = 0; }
    if (s_swap_go) { int i = s_swap_i; s_swap_go = 0; s_swap_i = -1; shelf_swap_in(i); s_shelf_baked = 0; }
    float sx, sy; int64_t sp;
    if (touch_port_take_shelf_tap(&sx, &sy, &sp) && !s_sh_ren && !s_sh_rm) shelf_tap(sx, sy);
    shelf_rename_poll(); shelf_remove_poll(); shelf_hold_poll();
    int r = touch_port_take_shop();
    if (r) apply_shop(r);
    tank.hold_light = (setup_active() && !setup_is_about()) || touch_port_confirm_up();
    tank.ui_cover = tank.hold_light || touch_port_milestones() || touch_port_settings() || touch_port_updates()
        || touch_port_shop() || touch_port_collection() || touch_port_battery() || touch_port_shelf() || adv_up();
    if (!touch_port_confirm_up()) {
        int nb = setup_poll_birth(&tank);
        if (nb >= 0) touch_port_dismiss();
    }
}

static void step(float dt) {
    if (asleep) return;
    tank_tick(&tank, dt, brain());
    progression_tick(&tank, dt);
}

static void sleep_begin(void) {
    if (asleep) return;
    progression_save(&tank);
    slept_from = now_s();
    asleep = 1;
}

static void sleep_end(void) {
    if (!asleep) return;
    double s = now_s() - slept_from;
    if (s > PROGRESSION_SLEEP_CAP_S) s = PROGRESSION_SLEEP_CAP_S;
    asleep = 0;
    progression_slept(&tank, (float)s);
    progression_woke(&tank);
}

#include "controls.inc"

static void draw(void) {
    fc_undraw();
    render_frame_begin();
    touch_port_poll(&tank);
    int sel = touch_port_selected();
    int page = 0;
    if (s_shelf_want && !touch_port_shelf()) {
        int tw, th; render_shelf_thumb_size(&tw, &th);
        if (!s_shelf_thumb) s_shelf_thumb = must_alloc((size_t)tw * th * 2);
        render_tank(&tank, fb, TANK_W);
        render_shelf_thumb(fb, s_shelf_thumb);
        touch_port_show_shelf(true);
        s_shelf_want = 0; s_shelf_baked = 0;
    }
    if (!touch_port_shelf() && !s_shelf_want) shelf_free();
    if (touch_port_shelf()) { shelf_render(fb); sel = -1; page = 1; }
    else if (adv_up()) { adv_render(fb, TANK_W); sel = -1; page = 1; }
    else if (setup_lab_black()) { render_lab_page(&tank, fb, TANK_W, tank.clock); sel = -1; page = 1; }
    else if (setup_evo_black()) { render_evo_held(&tank, fb, TANK_W, tank.clock); sel = -1; page = 1; }
    else if (setup_is_about()) { render_keeper_about(&tank, fb, TANK_W, tank.clock); sel = -1; page = 1; }
    else if (touch_port_milestones()) { render_milestones(&tank, fb, TANK_W); sel = -1; page = 1; }
    else if (touch_port_settings()) { render_settings(&tank, fb, TANK_W, s_bright, s_bright_auto); sel = -1; page = 1; }
    else if (touch_port_updates()) { render_updates_page(fb, TANK_W); sel = -1; page = 1; }
    else if (touch_port_shop()) { render_shop(&tank, fb, TANK_W); sel = -1; page = 1; }
    else if (touch_port_collection()) { render_collection(&tank, fb, TANK_W); sel = -1; page = 1; }
    else {
        render_tank(&tank, fb, TANK_W);
        render_sd_toast(&tank, fb, TANK_W);
    }
    if (sel >= 0) render_stats_card(&tank, sel, fb, TANK_W);
    if (!page) { render_tool_chip(&tank, sel, fb, TANK_W); render_breed_card(&tank, fb, TANK_W); }
    touch_port_set_pill(false);
    if (!touch_port_milestones() && !touch_port_settings() && !touch_port_updates() && !touch_port_shop()
        && !touch_port_collection() && !touch_port_shelf() && !adv_up()
        && !setup_is_about() && !setup_evo_black()) {
        const notice_t *nt = notice_current();
        if (nt) render_notice(&tank, fb, TANK_W, nt->kind, nt->fish, nt->bit, 1.0f - nt->age / NOTICE_UP_S);
    }
    if (!touch_port_milestones() && !touch_port_settings() && !touch_port_updates() && !touch_port_shop()
        && !touch_port_collection() && !touch_port_battery() && !touch_port_shelf() && !adv_up() && !setup_active())
        render_give_modal(&tank, fb, TANK_W);
    render_gift(&tank, fb, TANK_W);
    if (touch_port_lock_hint() && !touch_port_shelf() && !setup_evo_black())
        render_touch_lock_hint(fb, TANK_W);
    if (setup_active() && !setup_is_about() && !setup_lab_black() && !setup_evo_black())
        render_setup(&tank, fb, TANK_W, tank.clock);
    if (touch_port_confirm_up())
        render_reset_prompt(fb, TANK_W, touch_port_confirm_frac());
    fc_draw();
}

static void pack_rgba(void) {
    int n = TANK_W * TANK_H;
    for (int i = 0; i < n; i++) {
        uint16_t p = fb[i];
        unsigned r = p >> 11, g = (p >> 5) & 63, b = p & 31;
        rgba[i * 4 + 0] = (uint8_t)(r << 3 | r >> 2);
        rgba[i * 4 + 1] = (uint8_t)(g << 2 | g >> 4);
        rgba[i * 4 + 2] = (uint8_t)(b << 3 | b >> 2);
        rgba[i * 4 + 3] = 255;
    }
}

EMSCRIPTEN_KEEPALIVE int pt_take_brightness(void) { int v = s_bright_out; s_bright_out = -1; return v; }

/* the level the screen has; a late echo of the slider's own change must not pull the knob back */
EMSCRIPTEN_KEEPALIVE void pt_set_brightness(int pct, int on_auto) {
    if (finger_down || clock_us - s_bright_us < 300000) return;
    s_bright = pct < SET_BRT_MIN ? SET_BRT_MIN : pct > 100 ? 100 : pct;
    s_bright_auto = on_auto;
}

EMSCRIPTEN_KEEPALIVE int pt_width(void) { return TANK_W; }
EMSCRIPTEN_KEEPALIVE int pt_height(void) { return TANK_H; }
EMSCRIPTEN_KEEPALIVE int pt_llm_ok(void) { return llm_ok; }
EMSCRIPTEN_KEEPALIVE int pt_fish(void) { return tank.n_fish; }
EMSCRIPTEN_KEEPALIVE int pt_asleep(void) { return asleep; }
EMSCRIPTEN_KEEPALIVE uint8_t *pt_rgba(void) { return rgba; }

/* a double, not an int64_t: an i64 export throws on a plain JS number */
EMSCRIPTEN_KEEPALIVE void pt_set_unix(double unix_s) {
    int64_t to = (int64_t)unix_s;
    if (to <= 0) return;
    int64_t jump = to - clock_port_now_unix();
    int moved = ready && (jump >= 60 || jump <= -60);
    if (moved) progression_clock_rebase(&tank, to);
    persist_force_unix(to);
    if (moved) progression_settings_changed();
}

EMSCRIPTEN_KEEPALIVE int pt_init(void) {
    if (ready) return llm_ok;
    setenv("HOME", "/save", 1);
    setenv("POCKET_TANK_SAVE", "/save/tank.sav", 1);
    setenv("POCKET_TANK_STORAGE", "/save/storage.bin", 1);
    setenv("POCKET_TANK_FRAME", "/save/frame", 1);
    llm_ok = advisor_llm_init("/model/model_q4.bin", "/model/tokenizer.bin");
    fprintf(stderr, "tankwasm: %s, world %dx%d\n",
            llm_ok ? "model loaded" : "rules brain (no model)", TANK_W, TANK_H);
    caches();
    boot_tank(0);
    draw();
    pack_rgba();
    ready = 1;
    return llm_ok;
}

EMSCRIPTEN_KEEPALIVE void pt_touch(int down, int x, int y) {
    finger_down = down != 0;
    s_pr_on = 0;
    fc_hide();
    finger_x = x;
    finger_y = y;
    host_finger(finger_down, finger_x, finger_y);
}

EMSCRIPTEN_KEEPALIVE void pt_sleep(int on) {
    if (on) sleep_begin();
    else sleep_end();
}

EMSCRIPTEN_KEEPALIVE int pt_save(void) {
    if (!ready || asleep) return 0;
    return progression_save(&tank) ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE void pt_tick(float dt) {
    if (!ready) return;
    if (dt < 0.001f) dt = 0.001f;
    if (dt > 0.1f) dt = 0.1f;
    clock_us += (int64_t)(dt * 1e6);
    host_clock_set_us(clock_us);
    if (finger_down) host_finger(1, finger_x, finger_y);
    else press_step();
    if (!asleep) {
        touch_port_poll(&tank);
        keeper_after_poll(dt);
    }
    step(dt);
    if (!asleep) {
        draw();
        notice_tick(&tank, dt, tank.ui_cover || setup_holds_notices(&tank)
            || render_give_modal_step(&tank) != RENDER_GM_OFF || render_gift_up(&tank));
        pack_rgba();
        if (advisor_llm_damaged()) notice_model_damaged();
    }
}

/*
 * System menu (see sysmenu.h).
 *
 *   UP / DOWN       choose            A        select
 *   LEFT / RIGHT    change a value    B/SELECT close
 */
#include "sysmenu.h"
#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "gfx.h"
#include "input.h"
#include "audio.h"
#include "held_hw.h"
#include "p8_api.h"
#include "savestate.h"
#include "settings.h"
#include "p8_cart.h"

enum {
    IT_CONTINUE, IT_CARTITEM, IT_SAVE, IT_LOAD, IT_VOLUME, IT_BRIGHT,
    IT_SCREEN, IT_RESTART, IT_EXIT, IT_LAUNCHER, IT_POWEROFF
};

typedef struct { int kind; int arg; } item_t;

#define MAX_ITEMS 16
#define ROW_H     7

static uint8_t *backup;          // SYSMENU_BUFFER_SIZE bytes
static int  slot = 0;            // save state slot (0..SAVESTATE_SLOTS-1)
static bool slot_used[SAVESTATE_SLOTS];
static bool restart_req = false;

static const uint8_t identity_pal[16] = { 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15 };

void sysmenu_set_buffer(void *mem) {
    backup = (uint8_t *)mem;
}

bool sysmenu_take_restart(void) {
    bool r = restart_req;
    restart_req = false;
    return r;
}

static int build_items(int context, item_t *it) {
    int n = 0;
    it[n++] = (item_t){ IT_CONTINUE, 0 };
    if (context == SYSMENU_CART || context == SYSMENU_FLIP) {
        for (int i = 0; i < 5; i++)
            if (p8_menuitem_label(i)) it[n++] = (item_t){ IT_CARTITEM, i };
    }
    if (context == SYSMENU_CART) {
        it[n++] = (item_t){ IT_SAVE, 0 };
        it[n++] = (item_t){ IT_LOAD, 0 };
    }
    it[n++] = (item_t){ IT_VOLUME, 0 };
    it[n++] = (item_t){ IT_BRIGHT, 0 };
    it[n++] = (item_t){ IT_SCREEN, 0 };
    if (context != SYSMENU_PICKER) {
        it[n++] = (item_t){ IT_RESTART, 0 };
        it[n++] = (item_t){ IT_EXIT, 0 };
    }
    if (settings_started_by_launcher()) it[n++] = (item_t){ IT_LAUNCHER, 0 };
    it[n++] = (item_t){ IT_POWEROFF, 0 };
    return n;
}

static bool is_adjustable(const item_t *t) {
    return t->kind == IT_SAVE || t->kind == IT_LOAD || t->kind == IT_VOLUME ||
           t->kind == IT_BRIGHT || t->kind == IT_SCREEN ||
           (t->kind == IT_CARTITEM && p8_menuitem_flags_get(t->arg));
}

static void item_text(const item_t *t, char *label, char *value, size_t n) {
    value[0] = 0;
    switch (t->kind) {
    case IT_CONTINUE: snprintf(label, n, "continue"); break;
    case IT_CARTITEM: snprintf(label, n, "%s", p8_menuitem_label(t->arg)); break;
    case IT_SAVE:     snprintf(label, n, "save state");
                      snprintf(value, n, "slot %d%s", slot + 1, slot_used[slot] ? "*" : ""); break;
    case IT_LOAD:     snprintf(label, n, "load state");
                      snprintf(value, n, "slot %d%s", slot + 1, slot_used[slot] ? "*" : ""); break;
    case IT_VOLUME:   snprintf(label, n, "volume");
                      snprintf(value, n, "%d", input_get_volume()); break;
    case IT_BRIGHT:   snprintf(label, n, "brightness");
                      snprintf(value, n, "%d", held_backlight_get()); break;
    case IT_SCREEN:   snprintf(label, n, "screen");
                      snprintf(value, n, "%s", held_lcd_get_scale_mode() == HELD_SCALE_FIT ? "fit" : "crop"); break;
    case IT_RESTART:  snprintf(label, n, "restart cart"); break;
    case IT_EXIT:     snprintf(label, n, "exit cart"); break;
    case IT_LAUNCHER: snprintf(label, n, "back to launcher"); break;
    case IT_POWEROFF: snprintf(label, n, "power off"); break;
    }
}

static void draw(const item_t *it, int n, int sel, int context, int battery, bool usb) {
    int h = 12 + n * ROW_H + 3;
    int y0 = (128 - h) / 2;
    int x0 = 6, x1 = 121;
    gfx_rectfill(x0, y0, x1, y0 + h - 1, 0);
    gfx_rect(x0, y0, x1, y0 + h - 1, 5);

    // title: what is paused + battery
    gfx_print(context == SYSMENU_PICKER ? "menu" : "paused", x0 + 4, y0 + 3, 6);
    char bat[16];
    if (usb) snprintf(bat, sizeof(bat), "usb");
    else snprintf(bat, sizeof(bat), "bat %d%%", battery);
    gfx_print(bat, x1 - 3 - gfx_text_width(bat, 4), y0 + 3, battery <= 20 && !usb ? 8 : 6);
    gfx_rectfill(x0 + 1, y0 + 10, x1 - 1, y0 + 10, 5);

    for (int i = 0; i < n; i++) {
        int y = y0 + 13 + i * ROW_H;
        char label[24], value[24];
        item_text(&it[i], label, value, sizeof(label));
        bool s = i == sel;
        if (s) gfx_rectfill(x0 + 2, y - 1, x1 - 2, y + 5, 1);
        int lc = s ? 7 : (it[i].kind == IT_CARTITEM ? 12 : 6);
        gfx_print(label, x0 + 5, y, lc);
        if (value[0]) {
            char v[32];
            if (s && is_adjustable(&it[i])) snprintf(v, sizeof(v), "< %s >", value);
            else snprintf(v, sizeof(v), "%s", value);
            gfx_print(v, x1 - 4 - gfx_text_width(v, 4), y, s ? 10 : 13);
        } else if (s && it[i].kind == IT_CARTITEM && is_adjustable(&it[i])) {
            gfx_print("< >", x1 - 4 - gfx_text_width("< >", 4), y, 10);
        }
    }
}

sysmenu_result_t sysmenu_run(int context) {
    sysmenu_result_t res = { SM_NONE, 0, 0, 0 };
    item_t it[MAX_ITEMS];
    int n = build_items(context, it);
    int sel = 0;

    // keep the current frame, show the menu in normal screen mode + palette
    uint8_t *fb = gfx_get_fb();
    if (backup) memcpy(backup, fb, SYSMENU_BUFFER_SIZE);
    uint8_t *mem = p8_get_memory();
    uint8_t mode = mem ? mem[0x5f2c] : 0;
    if (mem) mem[0x5f2c] = 0;
    const uint8_t *disp_pal = gfx_get_display_pal();
    gfx_set_display_pal(identity_pal);

    audio_pause();
    if (context == SYSMENU_CART)
        for (int i = 0; i < SAVESTATE_SLOTS; i++)
            slot_used[i] = savestate_exists(p8_cart_get_path(), i);

    uint32_t prev = input_raw_buttons();
    uint32_t held_since = 0, frame = 0;
    int battery = held_battery_level();
    bool usb = held_on_external_power();
    bool done = false;

    while (!done) {
        input_update();
        uint32_t now = input_raw_buttons();
        uint32_t edge = now & ~prev;
        // auto-repeat for the D-pad
        uint32_t dirs = now & (HELD_BTN_UP | HELD_BTN_DOWN | HELD_BTN_LEFT | HELD_BTN_RIGHT);
        if (dirs && dirs == (prev & dirs)) {
            if (++held_since > 12 && (held_since & 3) == 0) edge |= dirs;
        } else {
            held_since = 0;
        }
        prev = now;

        item_t *t = &it[sel];
        if (edge & HELD_BTN_UP)   sel = (sel + n - 1) % n;
        if (edge & HELD_BTN_DOWN) sel = (sel + 1) % n;

        int d = (edge & HELD_BTN_RIGHT) ? 1 : (edge & HELD_BTN_LEFT) ? -1 : 0;
        if (d) {
            switch (t->kind) {
            case IT_SAVE: case IT_LOAD:
                slot = (slot + SAVESTATE_SLOTS + d) % SAVESTATE_SLOTS; break;
            case IT_VOLUME:
                input_set_volume(input_get_volume() + d);
                input_settings_mark_changed(); break;
            case IT_BRIGHT:
                held_backlight_set(held_backlight_get() + d * 5);
                input_settings_mark_changed(); break;
            case IT_SCREEN:
                held_lcd_set_scale_mode(held_lcd_get_scale_mode() == HELD_SCALE_CROP
                                        ? HELD_SCALE_FIT : HELD_SCALE_CROP); break;
            case IT_CARTITEM: {
                int f = p8_menuitem_flags_get(t->arg);
                if ((d < 0 && (f & 1)) || (d > 0 && (f & 2))) {
                    res = (sysmenu_result_t){ SM_MENUITEM, slot, t->arg, d < 0 ? 1 : 2 };
                    done = true;
                }
                break;
            }
            default: break;
            }
        }

        if (!done && (edge & HELD_BTN_A)) {
            switch (t->kind) {
            case IT_CONTINUE: done = true; break;
            case IT_CARTITEM: res = (sysmenu_result_t){ SM_MENUITEM, slot, t->arg, 32 }; done = true; break;
            case IT_SAVE:     res.action = SM_SAVE; res.slot = slot; done = true; break;
            case IT_LOAD:
                if (slot_used[slot]) { res.action = SM_LOAD; res.slot = slot; done = true; }
                break;
            case IT_SCREEN:
                held_lcd_set_scale_mode(held_lcd_get_scale_mode() == HELD_SCALE_CROP
                                        ? HELD_SCALE_FIT : HELD_SCALE_CROP); break;
            case IT_RESTART:  res.action = SM_RESTART; restart_req = true; done = true; break;
            case IT_EXIT:     res.action = SM_EXIT; done = true; break;
            case IT_LAUNCHER:
                settings_return_to_launcher();
                held_power_off();          // only if the launcher could not be started
                break;
            case IT_POWEROFF:
                settings_save_if_changed();
                held_power_off();
                break;
            default: break;
            }
        }
        if (edge & (HELD_BTN_B | HELD_BTN_SELECT)) done = true;

        if (++frame % 60 == 0) {
            battery = held_battery_level();
            usb = held_on_external_power();
        }
        if (!done) {
            draw(it, n, sel, context, battery, usb);
            gfx_flip();
            sleep_ms(16);
        }
    }

    // put the game's frame back
    if (backup) memcpy(fb, backup, SYSMENU_BUFFER_SIZE);
    if (mem) mem[0x5f2c] = mode;
    gfx_set_display_pal(disp_pal);
    settings_save_if_changed();
    audio_resume();
    input_flush();
    return res;
}

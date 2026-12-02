/*
 * Shared settings + launcher integration (see settings.h).
 */
#include "settings.h"
#include <stdio.h>
#include <stdint.h>
#include "pico/stdlib.h"
#include "ph2_app.h"
#include "ph2_chain.h"
#include "ph2_settings.h"
#include "held_hw.h"
#include "input.h"
#include "audio.h"
#include "gfx.h"

static char *buf_mem;            // PSRAM, SETTINGS_PSRAM_RESERVE bytes
static bool sd_ok;
static ph2_settings_t cur;       // last values read from / written to the file
static bool have_cur;

void settings_set_buffer(void *mem) {
    buf_mem = (char *)mem;
}

// ph2_settings work buffers: PSRAM instead of 8.5 kB static SRAM
void ph2_settings_get_buffers(char **file_buffer, char **out_buffer) {
    *file_buffer = buf_mem;
    *out_buffer = buf_mem + PH2_SETTINGS_MAX_SIZE + 16;
}

// boot ROM work area for chain-loading: the unused 8 kB gfx buffer (SRAM,
// 16-byte aligned); only used after core 1, DMA and IRQs are stopped
uint8_t *ph2_chain_workarea(uint32_t *size) {
    size_t len;
    uint8_t *p = gfx_scratch(&len);
    *size = p ? (uint32_t)len : 0;
    return p;
}

void settings_load_apply(bool sd_mounted) {
    sd_ok = sd_mounted && buf_mem;
    if (!sd_ok) return;
    ph2_settings_t s;
    audio_pause();
    bool found = ph2_settings_load(&s);
    audio_resume();
    if (!found) {
        printf("settings: no %s, using defaults\n", PH2_SETTINGS_FILE);
        return;
    }
    cur = s;
    have_cur = true;
    held_backlight_set(s.brightness);
    input_set_volume(s.volume);
    printf("settings: brightness %d, volume %d\n", s.brightness, s.volume);
}

void settings_save_if_changed(void) {
    if (!sd_ok || !input_settings_changed(true)) return;
    ph2_settings_t s;
    s.brightness = held_backlight_get();
    s.volume = input_get_volume();
    if (have_cur && s.brightness == cur.brightness && s.volume == cur.volume) return;
    audio_pause();
    bool ok = ph2_settings_save(&s);
    audio_resume();
    if (ok) { cur = s; have_cur = true; }
    printf("settings: %s brightness %d, volume %d\n", ok ? "saved" : "could not save",
           s.brightness, s.volume);
}

// input.c calls this before switching off
void input_before_power_off(void) {
    settings_save_if_changed();
}

bool settings_started_by_launcher(void) {
    return ph2_started_by_launcher();
}

void settings_return_to_launcher(void) {
    settings_save_if_changed();
    // picoengine apps (the launcher too) enter BOOTSEL if A/B/X/Y are held at start
    while (held_buttons_poll() != 0) sleep_ms(10);
    sleep_ms(50);
    held_backlight_set(0);
    held_lcd_sync();
    printf("returning to the launcher\n");
    stdio_flush();
    sleep_ms(20);
    int rc = ph2_return_to_launcher();
    // only returns on failure, with interrupts disabled
    (void)rc;
}

/*
 * Shared Pico Held 2 settings (/config/settings.ini, see the launcher's
 * README and third_party/ph2_app_support) and the way back to the launcher.
 */
#ifndef SETTINGS_H
#define SETTINGS_H

#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// Work memory for the settings code (>= SETTINGS_PSRAM_RESERVE bytes, kept
// outside the Lua heap so save states are not affected). Call before the rest.
#define SETTINGS_PSRAM_RESERVE (12 * 1024)
void settings_set_buffer(void *mem);

// Read brightness + volume from the SD card and apply them (SD mounted,
// LCD and audio initialised). Without a settings file the wili8jam defaults stay.
void settings_load_apply(bool sd_mounted);

// Write brightness + volume back if they were changed with the SELECT combos.
void settings_save_if_changed(void);

// true when running from a launcher app slot
bool settings_started_by_launcher(void);

// Save settings, wait for all buttons to be released and chain-load the
// launcher. Returns only if that is not possible (then the caller decides).
void settings_return_to_launcher(void);

#ifdef __cplusplus
}
#endif

#endif

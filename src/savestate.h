/*
 * Save states for wili8jam: a snapshot of the whole running cart.
 *
 * The cart's state lives almost entirely in the Lua heap (two TLSF pools:
 * small objects in SRAM, the rest in PSRAM) plus a few C statics (PICO-8
 * memory, draw state, SFX/music channels). A save state is a sparse image of
 * both pools (TLSF control block, block headers and the contents of used
 * blocks) plus those C regions, written between two frames of the game loop.
 * Loading writes it all back in place, so the Lua state continues exactly
 * where it was saved.
 *
 * Because the heap holds raw pointers to C functions, a state only loads on
 * the same firmware build (CRC of the flash image), for the same cart, with
 * the same pool layout and the same lua_State address. All of that is
 * checked, and the whole file is verified (CRC) before anything is touched.
 *
 * Files: /saves/<cart file name>.<slot>.sta
 */
#ifndef SAVESTATE_H
#define SAVESTATE_H

#include <stddef.h>
#include <stdbool.h>
#include "lua.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SAVESTATE_SLOTS 4

// Module state outside the Lua heap: each module reports its regions in a
// fixed order through this callback (same function for saving and loading).
typedef void (*ss_region_fn)(void *ud, const char *name, void *ptr, size_t len);
void p8_api_savestate_regions(ss_region_fn fn, void *ud);
void p8_sfx_savestate_regions(ss_region_fn fn, void *ud);

// Called once from main after the Lua pools are created. Each pool is a TLSF
// instance created with tlsf_create_with_pool(mem, size).
void savestate_set_pools(void *sram_mem, size_t sram_size, void *psram_mem, size_t psram_size);

// Save / load the running cart (call between frames, not from Lua).
// Return 0 on success; msg gets a short text for the on-screen message.
int  savestate_save(lua_State *L, const char *cart_path, int slot, char *msg, size_t msglen);
int  savestate_load(lua_State *L, const char *cart_path, int slot, char *msg, size_t msglen);
bool savestate_exists(const char *cart_path, int slot);

#ifdef __cplusplus
}
#endif

#endif

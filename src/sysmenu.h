/*
 * System menu, opened with SELECT: volume, brightness, screen scaling, save
 * states, the cart's own menuitem() entries, restart/exit, back to the
 * launcher, power off.
 *
 * It is drawn over the current frame; the PICO-8 screen memory, screen mode
 * and screen palette are restored before it returns, and sound is paused
 * while it is open. Back to the launcher and power off are handled inside
 * (they don't return); everything that touches the cart is returned to the
 * caller.
 */
#ifndef SYSMENU_H
#define SYSMENU_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SYSMENU_PICKER 0   // cart picker
#define SYSMENU_CART   1   // cart in the _update/_draw game loop
#define SYSMENU_FLIP   2   // cart running its own flip() loop (no save states)

#define SM_NONE      0     // closed (continue)
#define SM_SAVE      1     // save state into .slot
#define SM_LOAD      2     // load state from .slot
#define SM_RESTART   3     // restart the cart (sysmenu_take_restart() is set)
#define SM_EXIT      4     // back to the cart picker
#define SM_MENUITEM  5     // run cart menu item .item (0..4) with .buttons

typedef struct {
    int action;
    int slot;
    int item;
    int buttons;
} sysmenu_result_t;

// 8 KB of memory for the screen backup (PSRAM is fine)
#define SYSMENU_BUFFER_SIZE 8192
void sysmenu_set_buffer(void *mem);

sysmenu_result_t sysmenu_run(int context);

// true once after "restart cart" was chosen (the caller starts the cart again)
bool sysmenu_take_restart(void);

#ifdef __cplusplus
}
#endif

#endif

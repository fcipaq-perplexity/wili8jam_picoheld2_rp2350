# wili8jam for the Pico Held 2: installing

## Which file?

| File | What |
|-|-|
| `wili8jam_v1.5_sunmaxic.fap` | the firmware as a **launcher app**, Pico Held 2 **v1.5** (SunmaxIC panel) |
| `wili8jam_v1.4_buydisplay.fap` | the firmware as a launcher app, Pico Held 2 **v1.4** (Buydisplay panel) |
| `wili8jam_v1.5_sunmaxic.uf2` | the firmware for flashing directly (no launcher), v1.5 |
| `wili8jam_v1.4_buydisplay.uf2` | the firmware for flashing directly (no launcher), v1.4 |
| `hwtest_*.fap` / `hwtest_*.uf2` | hardware test (display, buttons, stick, sound), same variants |

The variants differ only in the LCD panel init: with the wrong file the screen
stays dark or shows garbage. Nothing breaks, just use the other one.

## With the launcher (recommended)

Launcher: <https://github.com/fcipaq-perplexity/picoheld2_flash_launcher_rp2350>

1. Copy the `.fap` to the SD card: `/apps/wili8jam.fap` (the file name is
   the name shown in the launcher menu).
2. Start it from the launcher's "Choose app" menu. The first start (and the
   first start after replacing the file) flashes it into a slot.
3. **SELECT + START in the cart picker** goes back to the launcher.

Brightness and volume are shared with the launcher and the other apps
(`/config/settings.ini`). Changes made with the SELECT combos are saved when
you leave a cart, leave wili8jam or switch off.

**Don't drag a wili8jam `.uf2` onto the BOOTSEL drive while the launcher is
installed:** it would replace the launcher. To update, just replace the
`.fap` on the SD card.

## Without the launcher

1. Switch the device off.
2. Hold **SELECT** (it is wired to BOOTSEL) and switch it on.
3. A USB drive named `RP2350` shows up on the computer.
4. Copy the `.uf2` onto it. The device reboots into the new firmware when the
   copy is done.

## SD card

- FAT32. Put carts (`.p8` or `.p8.png`) anywhere; the cart picker shows
  folders. `/main.p8` (or `/main.p8.png`) runs automatically at boot.
- Save states go to `/saves/` (created automatically).

## Controls in short

D-pad / stick = arrows, A = O, B = X, START = pause.
SELECT + START: back to the picker (in the picker: back to the launcher).
SELECT + A / B / Y: save state, load state, next slot. SELECT + L: crop / fit
screen. SELECT + UP / DOWN: volume (0-10). SELECT + LEFT / RIGHT: backlight.
Hold R for 2 s: power off.

Save states only load with the firmware build they were saved with: after
installing a new firmware, older states are rejected.

Debug output: USB serial (CDC), any terminal program (baud rate does not matter).

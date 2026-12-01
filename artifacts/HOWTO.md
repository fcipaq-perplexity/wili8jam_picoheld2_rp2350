# wili8jam for the Pico Held 2: flashing

## Which file?

| File | What |
|-|-|
| `wili8jam_v1.5_sunmaxic.uf2` | the firmware, Pico Held 2 **v1.5** (SunmaxIC panel) |
| `wili8jam_v1.4_buydisplay.uf2` | the firmware, Pico Held 2 **v1.4** (Buydisplay panel) |
| `hwtest_v1.5_sunmaxic.uf2` | hardware test (display, buttons, stick, sound), v1.5 |
| `hwtest_v1.4_buydisplay.uf2` | hardware test, v1.4 |

The variants differ only in the LCD panel init: with the wrong file the screen
stays dark or shows garbage. Nothing breaks, just flash the other one.

## Flashing

1. Switch the device off.
2. Hold **SELECT** (it is wired to BOOTSEL) and switch it on.
3. A USB drive named `RP2350` shows up on the computer.
4. Copy the `.uf2` file onto that drive. The device reboots into the new
   firmware when the copy is done.

## SD card

- FAT32. Put carts (`.p8` or `.p8.png`) anywhere; the cart picker shows
  folders. `/main.p8` (or `/main.p8.png`) runs automatically at boot.
- Save states go to `/saves/` (created automatically).

## Controls in short

D-pad / stick = arrows, A = O, B = X, START = pause.
SELECT + START: back to the picker. SELECT + A / B / Y: save state, load
state, next slot. SELECT + L: crop / fit screen. SELECT + UP / DOWN: volume.
SELECT + LEFT / RIGHT: backlight. Hold R for 2 s: power off.

Save states only load with the firmware build they were saved with: after
flashing a new firmware, older states are rejected.

Debug output: USB serial (CDC), any terminal program (baud rate does not matter).

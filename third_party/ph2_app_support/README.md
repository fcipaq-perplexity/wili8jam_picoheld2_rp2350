# ph2_app_support (vendored)

Copied unchanged from the Pico Held 2 launcher,
https://github.com/fcipaq-perplexity/picoheld2_flash_launcher_rp2350
(`app_support/`, commit f61f5c0). GPL v3.

- `ph2_app.c`: power latch before `main()`, `ph2_return_to_launcher()`,
  `ph2_started_by_launcher()`
- `ph2_chain.c`: chain-loading a flash image through the boot ROM
- `ph2_settings.c`: the shared `/config/settings.ini`

wili8jam overrides the two weak buffer hooks (`ph2_settings_get_buffers` in
PSRAM, `ph2_chain_workarea` in the unused 8 KB gfx buffer), see
`src/settings.c`.

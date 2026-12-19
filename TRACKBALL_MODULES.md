# Trackball smoothing modules (ported into the reference config, 2026-12-19)

Auto-mouse layer (zip_temp_layer) is NOT enabled and the keymap is unchanged.

Changed files: `config/west.yml`, `boards/shields/charybdis/charybdis_trackball_processors.dtsi`.
Everything is shared by standalone-right and all dongle builds through `CHARYBDIS_TRACKBALL_PROCESSORS`.

| Layer | Chain now |
|---|---|
| move (BASE) | spike_filter 3 -> pointer_accel -> xy_scaler 3 2 |
| move_pointer (POINTER) | spike_filter 3 -> pointer_accel -> xy_scaler 5 8 (800 CPI sensor x 5/8 = 500 CPI effective) |
| scroll (SCROLL) | y invert -> xy_to_scroll_mapper -> scroll_inertia -> scroll_scaler 1 40 (same total scale as before) |
| snipe (SNIPING) | unchanged |

Modules (pinned to commits in west.yml):
- mjmjm0101/zmk-input-processor-scroll-inertia
- kaievns/zmk-trackball-processors (spike filter used, response curve available but unused)
- oleksandrmaslov/zmk-pointing-acceleration (`&pointer_accel`)
- xinyun2020/zmk-input-processor-accel: commented out in west.yml (alternative to the accel above, never both)

Disable one effect: delete its entry from the `input-processors` list. Not compiled locally.
Tuning knobs: spike filter level (1..10), pointer_accel max-factor / speed-threshold,
scroll_inertia `release`, `start`, `move`, `friction`.

## Report rate (2026-12-19)
`CONFIG_PMW3610_ALT_REPORT_INTERVAL_MIN` 12 -> 7 in the four PMW3610 conf files
(dongle_charybdis_right[_rgb].conf, charybdis_right_standalone[_rgb].conf).
Sensor samples every 8 ms, 12 ms min interval made it 16 ms (~62 Hz); 7 gives ~125 Hz.
No force-awake, no 4 ms mode, so idle power is unchanged; extra radio traffic only while the ball moves.
Fallback if freezes return: set it back to 12. Driver itself was left unchanged (no change needed).

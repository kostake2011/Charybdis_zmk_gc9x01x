# Charybdis 4x6 · ZMK · Dongle with a Round Display

English · **[Русский](README.ru.md)**

A fork of [choovick/zmk-config-charybdis](https://github.com/choovick/zmk-config-charybdis): a wireless split **Charybdis 4x6** running ZMK, where the central role is played by a **USB dongle on a nice!nano with a round GC9A01 display**. The screen shows the battery level of both halves, link state, the active layer and Caps Lock. On top of the original config this fork adds trackball smoothing, a higher sensor report rate and a service layer for flashing.

<p align="center">
  <img src="docs/images/hero.jpg" alt="Charybdis with the dongle" width="720">
</p>

## What's new compared to upstream

- Dongle on a nice!nano with a 240×240 round GC9A01 display and a custom LVGL status screen.
- Trackball report rate raised from about 62 Hz to about 125 Hz.
- Smoothing modules: spike filter, velocity-based pointer acceleration, inertial scroll.
- BOOT layer: enter the bootloader of any of the three devices from the keyboard, no reset buttons needed.
- Combos for unlocking ZMK Studio and toggling a gaming layer.
- `build.yaml` trimmed to what is actually used: left half, right half (with and without the dongle), dongle and settings reset.

## Dongle screen

<p align="center">
  <img src="docs/images/dongle-screens.jpg" alt="Dongle screen states" width="520"><br>
  <sub>Top row: BASE layer, BASE with Caps Lock. Bottom row: left half offline, mouse mode.</sub>
</p>

| Element | What it shows |
|---|---|
| Side arcs | Battery of the left and right half, filling from the bottom; green, amber or red by level |
| Top | Link indicator per half; a red X if that half is offline |
| Centre | Active layer name in a fixed-size pill; LINK LOST when a half is offline |
| Under the layer name | Small mouse-mode pill: MOUSE, SCROLL, SNIPE |
| Lower row | L and R battery percentages |
| Bottom | CAPS pill |
| Idle | After 5 minutes without activity an animated cat covers the status; any key press brings it back |

Redraws are batched (250 ms by default) and the display thread runs at the lowest priority, so it never competes with BLE, USB HID or trackball processing.

Screen code: [`src/status_screen.c`](src/status_screen.c). Shield: [`boards/shields/dongle_screen/`](boards/shields/dongle_screen/). Settings: [`dongle_nice_round.conf`](boards/shields/charybdis/dongle_nice_round.conf).

### Display wiring

Pin numbers are Pro Micro style (the labels printed on the nice!nano).

| GC9A01 | nice!nano |
|---|---|
| SCL / SCK | 15 |
| SDA / MOSI | 16 |
| CS | 10 |
| DC | 9 |
| RES | 8 |
| VCC | 3V3 |
| GND | GND |
| BLK | 3V3 (backlight always on) |

SPI runs at 24 MHz. If the screen is upside down in your case, uncomment `orientation = "180"` in [`dongle_screen.overlay`](boards/shields/dongle_screen/dongle_screen.overlay). If the backlight is too bright, put a series resistor in the BLK line.

## Hardware

| Device | Controller | Firmware (shield) |
|---|---|---|
| Left half | nice!nano v2 | `charybdis_left` |
| Right half with PMW3610 trackball | nice!nano v2 | `dongle_charybdis_right` |
| Dongle with GC9A01 display | nice!nano (clones work too) | `dongle_nice_round dongle_screen` |

In dongle mode both halves are peripherals and connect to the dongle. This build has no RGB, so all `_rgb` variants are removed from `build.yaml`. Parts list, PCBs and case STLs: [docs/bom](docs/bom/readme.md).

## Modules

All modules are listed in [`config/west.yml`](config/west.yml).

| Module | Purpose |
|---|---|
| [zmkfirmware/zmk](https://github.com/zmkfirmware/zmk) `main` | Base firmware, Zephyr 4.1 |
| [badjeff/zmk-pmw3610-driver](https://github.com/badjeff/zmk-pmw3610-driver) `zmk-0.4` | PMW3610 sensor driver |
| [mjmjm0101/zmk-input-processor-scroll-inertia](https://github.com/mjmjm0101/zmk-input-processor-scroll-inertia) | Inertial scrolling |
| [kaievns/zmk-trackball-processors](https://github.com/kaievns/zmk-trackball-processors) | Spike filter against sensor jumps |
| [oleksandrmaslov/zmk-pointing-acceleration](https://github.com/oleksandrmaslov/zmk-pointing-acceleration) | Velocity-based pointer acceleration |

[prospector](https://github.com/carrefinho/prospector), [zmk-dongle-display](https://github.com/englmaxi/zmk-dongle-display) and [zmk-dongle-screen-engine](https://github.com/hitsmaxft/zmk-dongle-screen-engine) remain in `west.yml` for the other dongle variants of the upstream config, but they are not part of the round-screen build, which uses its own `status_screen.c`.

## Trackball

### Report rate

The sensor samples every 8 ms, but `CONFIG_PMW3610_ALT_REPORT_INTERVAL_MIN=12` quantized the interval to 16 ms, about 62 Hz. Setting it to `7` lets every sample through, about 125 Hz. Force-awake is not used, so idle power is unchanged; extra radio traffic only happens while the ball is moving. If trackball freezes come back, set it to `12` again.

The setting lives in `dongle_charybdis_right.conf` and `charybdis_right_standalone.conf`.

### Motion processing

| Layer | Chain |
|---|---|
| BASE, POINTER | spike filter (3), then acceleration from 1.0× at low speed to 2.0× at high speed |
| SCROLL | Y invert, convert to scroll, inertia, scale 1/40 |
| SNIPING | scale 1/3 |

Sensor CPI is 600. To disable an effect, remove it from the `input-processors` list in [`charybdis_trackball_processors.dtsi`](boards/shields/charybdis/charybdis_trackball_processors.dtsi). More details: [TRACKBALL_MODULES.md](TRACKBALL_MODULES.md).

## Keymap

<details open>
<summary><b>BASE</b></summary>
<img src="docs/images/layer-base.png" alt="BASE" width="100%">
</details>

<details>
<summary><b>POINTER</b></summary>
<img src="docs/images/layer-pointer.png" alt="POINTER" width="100%">
</details>

<details>
<summary><b>LOWER</b></summary>
<img src="docs/images/layer-lower.png" alt="LOWER" width="100%">
</details>

<details>
<summary><b>RAISE</b></summary>
<img src="docs/images/layer-raise.png" alt="RAISE" width="100%">
</details>

<details>
<summary><b>SYMBOLS</b></summary>
<img src="docs/images/layer-symbols.png" alt="SYMBOLS" width="100%">
</details>

<details>
<summary><b>BOOT</b></summary>
<img src="docs/images/layer-boot.png" alt="BOOT" width="100%">
</details>

`CA` = Ctrl+Alt, `CAC` = Ctrl+Alt+Cmd, `CSA` = Ctrl+Shift+Alt. Small text under a key is its hold action. Pink marks the key that activates the layer.

| # | Layer | Purpose |
|---|---|---|
| 0 | BASE | Main typing layer, Tab and Ctrl on the left, Space and Alt on the thumbs |
| 1 | POINTER | Mouse buttons, navigation, F-keys |
| 2 | LOWER | Ctrl+Alt and Ctrl+Alt+Cmd macros |
| 3 | RAISE | Media, volume, Bluetooth profile select, BT clear |
| 4 | SYMBOLS | Symbols (`blt`: hold for Del) |
| 5 | SCROLL | Trackball scrolling |
| 6 | SNIPING | Precision trackball mode |
| 7 | GAMING | Gaming layer |
| 8 | BOOT | Service layer: bootloaders and resets |

Auto shift is enabled on the tilde key: hold for `~`, tap for `` ` ``. Home row mods use the balanced flavor with `require-prior-idle-ms`.

## Service key combos

Key positions: row 1 is 0–11 (left to right), row 2 is 12–23, row 3 is 24–35, row 4 is 36–47. Thumbs: left hand 48–52, right hand 53–55.

| Action | How |
|---|---|
| Unlock ZMK Studio | All three right thumb keys together (53 + 54 + 55) |
| Toggle GAMING | Positions 49 + 55 + 54 together |
| Open the BOOT layer | The two top corner keys together (0 + 11) |
| Left half bootloader | On the BOOT layer, top-left corner (0) |
| Right half bootloader | On the BOOT layer, top-right corner (11) |
| Dongle bootloader | On the BOOT layer, the two inner top keys together (5 + 6) |
| Soft reset of a half | On the BOOT layer, the outer keys of row 2 (12 and 23) |
| Leave the BOOT layer | Bottom corner keys (36 or 47) |
| Select Bluetooth profile 0–3 | On the BOOT layer, A, S, D, F |
| Clear the current profile | On the BOOT layer, `;` |

Combos run on the central (the dongle, or the right half without it), so the BOOT layer is reachable while the central is powered. Without the dongle, the 5 + 6 combo puts the right half into the bootloader.

Return to BASE after selecting a profile. Keys on the BOOT layer act on the half they are pressed on.

ZMK Studio is enabled in the central builds: the dongle and the standalone right half (`snippet: studio-rpc-usb-uart`). Connect that device over USB, unlock with the combo and open [studio.zmk.dev](https://zmk.studio).

## Building

### GitHub Actions

1. Fork the repository.
2. Any push starts a build; the `.uf2` files are in the Actions artifacts.

Five firmwares are built:

| File | Target |
|---|---|
| `charybdis_left-nice_nano-zmk.uf2` | Left half |
| `dongle_charybdis_right-nice_nano-zmk.uf2` | Right half, dongle mode |
| `charybdis_right_standalone-nice_nano-zmk.uf2` | Right half, no dongle |
| `dongle_nice_round_dongle_screen-nice_nano-zmk.uf2` | Dongle |
| `settings_reset-nice_nano-zmk.uf2` | Settings reset |

Check the exact file names in the artifacts, they depend on the workflow version.

### Local build

See [manual_build/BUILD_README.md](manual_build/BUILD_README.md).

## Flashing

1. Flash `settings_reset` to each device on first install or after switching modes.
2. Flash the mode you need:

| Mode | Left | Right | Dongle |
|---|---|---|---|
| With dongle | `charybdis_left` | `dongle_charybdis_right` | `dongle_nice_round_dongle_screen` |
| Without dongle | `charybdis_left` | `charybdis_right_standalone` | unplugged |

3. Power on the devices: with the dongle the halves connect to it; without it the left half connects to the right one.
4. Without the dongle, pair the right half with the computer over Bluetooth (or connect it over USB). The computer shows 6 digits: type them on the keyboard and press Enter.

A new computer does not need `settings_reset`: select a free profile and pair.

Enter the bootloader by double-tapping reset on the board or with the combos above. If a device does not respond, disconnect it from power, double-tap reset and drag the `.uf2` onto the drive that appears.

## Credits

- [choovick/zmk-config-charybdis](https://github.com/choovick/zmk-config-charybdis): the original config this fork is based on.
- [Bastard Keyboards](https://bastardkb.com): the Charybdis.
- [ZMK](https://zmk.dev), [badjeff](https://github.com/badjeff), [mjmjm0101](https://github.com/mjmjm0101), [kaievns](https://github.com/kaievns), [oleksandrmaslov](https://github.com/oleksandrmaslov): firmware and trackball modules.
- [englmaxi](https://github.com/englmaxi), [carrefinho](https://github.com/carrefinho), [hitsmaxft](https://github.com/hitsmaxft): inspiration for the dongle display.

## License

MIT, same as upstream.

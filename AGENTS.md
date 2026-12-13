# AGENTS.md

Rules for agents working in `peak`. `CLAUDE.md` is a symlink to this file. The
org-wide workflow (issues, labels, PRs, approvals, the agent environment) is in
[`CycleIQ/.github` CONTRIBUTING.md](https://github.com/CycleIQ/.github/blob/main/CONTRIBUTING.md);
this file adds what is specific to this repo.

## What this repo is

Firmware for Peak, the CycleIQ e-bike handlebar display. It is an ESP-IDF
v6.0.1 C project in `software/`:

- **ESP32-P4**: the application, the display (480×640 ST7701 panel, LVGL 9),
  buttons, sensors, CAN and the ESC link.
- **ESP32-C6**: Bluetooth LE only, through ESP-Hosted over SDIO. Its firmware
  is built separately; see [`software/docs/c6-coprocessor.md`](software/docs/c6-coprocessor.md).
- There is **no Wi-Fi** in v1 (ADR-0005).

The display talks to two kinds of controller: the **CycleIQ ESC** over CAN
(the default, through the `cycleiq-protocol` submodule) and legacy **KT**
controllers over UART. KT stays supported but never limits the design: a
field KT doesn't provide is shown blank.

The PCB is in [`CycleIQ/peak-hardware`](https://github.com/CycleIQ/peak-hardware);
rev A is the v1 hardware.

## Layout

```
AGENTS.md, CLAUDE.md     this file (CLAUDE.md is a symlink)
README.md                what Peak is, build, flash, OTA, releases
.github/workflows/       ci.yml (build, OTA tool tests, format, release),
                         pr-title.yml (conventional-commit PR titles)
software/                the ESP-IDF project (run idf.py from here)
  main/                  app_main and the app task: boot modes, buttons,
                         power/deep sleep, wiring display <- ESC state
  components/
    display/             LCD panel, backlight, LVGL port and the ride screen
                         (ui/home.c); only the display task touches LVGL
    esc/                 controller abstraction (esc.h) with cycleiq.c (CAN)
                         and kt.c (UART, framing in kt_frame.c); pick one
                         in menuconfig "Peak ESC"
    cycleiq_protocol/    git submodule: CycleIQ/cycleiq-protocol (CAN frames)
    connection/          CAN driver and receive dispatcher
    io/                  buttons, battery/VIN, LTR-329 light, TMP117 temp
    peak_ble/            NimBLE over ESP-Hosted: VESC Tool NUS bridge and
                         the BLE OTA service
    peak_ota/            OTA session: writes and verifies the inactive slot
    vesc/                VESC packet framing and the BLE bridge
    error/               shared error header
  scripts/ble-ota/       host BLE OTA uploader and its unit tests
  test/host/             host unit tests (C++20, doctest), no ESP-IDF
  docs/                  BLE architecture, C6 co-processor, repo ADRs
                         (docs/adr/), spike findings (docs/spikes/);
                         see docs/README.md
  prototypes/            HTML UI sketches, not firmware
  coprocessor/           ESP32-C6 image: build-c6.sh and Peak's
                         sdkconfig.defaults overlay (docs/c6-coprocessor.md)
  sdkconfig.defaults     committed config; sdkconfig is generated, gitignored
  dependencies.lock      pinned IDF components (LVGL, ST7701, ESP-Hosted)
```

## Build and test

ESP-IDF v6.0.1 with `IDF_COMPONENT_CHECK_NEW_VERSION=0` set (the cloud
environment sets both; without the variable the build fails with "Missing
required kconfig option after retry").

```sh
git submodule update --init software/components/cycleiq_protocol
. "$IDF_PATH/export.sh"          # /opt/esp-idf/export.sh in the cloud
software/coprocessor/build-c6.sh # C6 image; peak.bin embeds it
cd software
idf.py set-target esp32p4        # once per fresh checkout
idf.py build                     # -> build/peak.bin
```

The ESP32-C6 co-processor image (ESP-Hosted, Bluetooth only) is built by
`software/coprocessor/build-c6.sh` (from the repo root) at the `esp_hosted`
version in `software/dependencies.lock`, into `build-c6/image/`. The P4 build
embeds it and stops if it is missing or for another version; at boot the P4
updates the C6 from it when they differ.

Host unit tests, BLE OTA tool tests and the format check (all run in CI),
each from the repo root:

```sh
cmake -S software/test/host -B build-host
cmake --build build-host
ctest --test-dir build-host --output-on-failure
cd software/scripts/ble-ota && python3 -m unittest -v
cd software && git ls-files '*.c' '*.h' '*.cpp' '*.hpp' \
  | xargs clang-format --dry-run --Werror
```

Use `clang-format` 21.1.8 (`pip install clang-format==21.1.8`), the version CI
pins. Files in `software/.clang-format-ignore` are upstream VESC code; leave
them unformatted.

Host tests cover only pure code (no FreeRTOS or ESP-IDF headers); how to add
one is in [`software/test/host/README.md`](software/test/host/README.md).
Anything that needs the board (`idf.py flash monitor`, BLE, CAN, the
screen) is a HW test for Dawid; agents can't flash.

To change configuration: `idf.py menuconfig`, then `idf.py save-defconfig`,
and commit `sdkconfig.defaults`. Before committing, compare the new defaults
with the old ones key by key; `save-defconfig` can drop values that differ
from IDF defaults only implicitly.

## Code style

- C11, 2-space indents, 80 columns; `clang-format` decides.
- Fallible functions return `esp_err_t`; handle every one. `ESP_ERROR_CHECK`
  only during init where a reboot is acceptable; at runtime, log and recover.
- Units in names: `speed_kph`, `battery_voltage_v`, `motor_temp_c`.
- No blocking in ISRs, callbacks (buttons, GATT, CAN receive) or the display
  path: copy the data and hand it to a task through a queue.
- No heap in hot paths. Mind task stack, priority and core.
- Fail safe on stale or invalid controller data: show blank, ask for less
  assist, never more.
- Only the display task calls LVGL. Producers call `display_update()`.

## Workflow

The full version is in CONTRIBUTING.md; in short:

1. Work only from an issue labelled `ready` (Context, Goal, Acceptance,
   Verify, Out of scope and HW test all filled). If a field is missing,
   propose it instead of guessing.
2. Read the issue, the [plan and ADRs](https://github.com/CycleIQ/.github/tree/main/docs)
   and this file. When a doc disagrees with the code, trust the code and flag
   the doc.
3. Branch from `main`. One issue, one PR, squash-merged, so the
   conventional-commit PR title (`feat:`, `fix:`, `docs:`...) becomes the
   commit.
4. If the issue has a HW test, write the checklist in the PR, use `Refs`
   instead of `Fixes`, and add `needs-hw-test` to the issue.
5. Only Dawid merges. Tags, releases, settings and wire-protocol changes need
   his approval first.

## Rules

- **The rewrite is planned** (ADR-0004: restricted C++20, no exceptions, no
  RTTI, no heap after boot). It is not the current phase. Don't expand the
  current architecture (new components, new tasks, new abstractions) without
  an issue that asks for it; fix and extend within the existing structure.
- **UI design is Dawid's track** (ADR-0010). Keep the existing ride screen as
  a placeholder; don't invent screens, layouts or interactions.
- **BLE only** (ADR-0005). Don't add Wi-Fi code.
- **Protocol:** don't edit `components/cycleiq_protocol`; it's a submodule.
  Change frames in `cycleiq-protocol` (a `protocol-change` issue first), tag
  it, then bump the submodule to that tag here. Submodules point only at
  tagged protocol versions and use HTTPS URLs.
- **C6 image:** `espressif/esp_hosted` is pinned exactly in
  `software/main/idf_component.yml`; a change to it needs a rebuilt C6 image
  (`software/coprocessor/build-c6.sh`) in the same change ([rule](software/docs/c6-coprocessor.md#the-rule)).
- **Upstream VESC files** listed in `software/.clang-format-ignore` stay as
  upstream wrote them.
- **Mountain mode** comes only from the boot combo and never persists
  (ADR-0009). OTA is authorized only in configuration mode (POWER+DOWN at
  boot).
- Stay inside the issue. Anything else you notice becomes a note or a draft
  issue.

## Done means

- The PR follows the org workflow: conventional-commit title, `Fixes` (or
  `Refs` plus `needs-hw-test` when the issue has a HW test), a Verify section
  with real output, a HW test section.
- `idf.py build` and the host tests pass, and their output (or the green CI run) is in the PR.
  CI must be green: build, host tests, BLE OTA tool tests, format, PR title.
- `README.md`, the docs and this file are still accurate. Update this file in
  any PR that changes layout, commands or rules.

# Peak docs

## In this repo

| Doc | What it covers |
| --- | --- |
| [ble-architecture.md](ble-architecture.md) | BLE ownership on the P4, the VESC Tool NUS bridge, the PEAK OTA v1 GATT protocol, the security and rollback plan, and the hardware test matrix |
| [spikes/ble-pairing.md](spikes/ble-pairing.md) | BLE pairing spike (peak#19): what the prototype does, the bench test matrix, the recommendation |
| [c6-coprocessor.md](c6-coprocessor.md) | How the ESP32-C6 ESP-Hosted image is built, flashed and kept in step with the P4 |
| [../test/host/README.md](../test/host/README.md) | Host unit tests: how to run them and add one |

### Decisions for this repo

| ADR | Decision |
| --- | --- |
| [0001](adr/0001-doctest-for-host-tests.md) | doctest for the host unit tests |

## Org-wide decisions

The plan and the decision records (ADRs) live in
[`CycleIQ/.github/docs`](https://github.com/CycleIQ/.github/tree/main/docs).
The ones that shape this repo:

| ADR | Decision |
| --- | --- |
| [0001](https://github.com/CycleIQ/.github/blob/main/docs/adr/0001-github-native-tracking.md) | Tracking is GitHub-native: issues, labels, sub-issues, the org board |
| [0002](https://github.com/CycleIQ/.github/blob/main/docs/adr/0002-separate-hardware-repo-rev-a-is-v1.md) | Hardware lives in `peak-hardware`; rev A is v1 |
| [0003](https://github.com/CycleIQ/.github/blob/main/docs/adr/0003-dbc-defined-protocol-with-generated-codecs.md) | Protocol v1 is defined in a DBC file with generated codecs |
| [0004](https://github.com/CycleIQ/.github/blob/main/docs/adr/0004-restricted-cpp20-for-display.md) | The display rewrite uses restricted C++20 |
| [0005](https://github.com/CycleIQ/.github/blob/main/docs/adr/0005-ble-only-no-wifi-in-v1.md) | BLE only, no Wi-Fi in v1 |
| [0006](https://github.com/CycleIQ/.github/blob/main/docs/adr/0006-vesc-tool-bridge-bonded-devices-only.md) | The VESC Tool bridge stays, for bonded devices only |
| [0007](https://github.com/CycleIQ/.github/blob/main/docs/adr/0007-metric-and-imperial-translation-ready.md) | Metric and imperial units; every UI string in a string table |
| [0008](https://github.com/CycleIQ/.github/blob/main/docs/adr/0008-esc-sends-counters-display-owns-trips.md) | The ESC sends counters; the display owns trips, odometer and range |
| [0009](https://github.com/CycleIQ/.github/blob/main/docs/adr/0009-mountain-mode-boot-combo-only.md) | Mountain mode comes only from the boot combo |
| [0010](https://github.com/CycleIQ/.github/blob/main/docs/adr/0010-v1-scope-and-separate-ui-design-track.md) | v1 scope; UI design is a separate track |

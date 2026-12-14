#ifndef PEAK_BLE_C6_UPDATE_H
#define PEAK_BLE_C6_UPDATE_H

#include <stdbool.h>

/**
 * Bring the C6 co-processor image in step with the one embedded in peak.bin
 * (CycleIQ/peak#26). Call after esp_hosted_connect_to_slave() and before the
 * Bluetooth controller is brought up. Blocks for the length of the update
 * (seconds) when one runs.
 *
 * Returns when nothing needs doing, when the update isn't allowed, or when
 * it failed (the C6 keeps its current image). After a successful update it
 * restarts the P4 and doesn't return.
 *
 * @param allowed false defers a needed update to a later boot (bike moving).
 */
void peak_ble_c6_update_check(bool allowed);

#endif

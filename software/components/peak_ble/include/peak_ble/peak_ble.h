#ifndef PEAK_BLE_H
#define PEAK_BLE_H

#include "esp_err.h"
#include "vesc/transport_iface.h"
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Passed to peak_ble_passkey_cb_t when the passkey should be hidden. */
#define PEAK_BLE_PASSKEY_NONE UINT32_MAX

/**
 * Show (0..999999) or hide (PEAK_BLE_PASSKEY_NONE) the pairing passkey. Called
 * on the NimBLE host task: copy the value and return, never block.
 */
typedef void (*peak_ble_passkey_cb_t)(uint32_t passkey);

typedef struct {
  /** Allow direct OTA BEGIN commands for this boot. Keep false by default. */
  bool ota_enabled;
  /**
   * Accept new pairings for this many seconds after start, until the first
   * device bonds. 0 keeps pairing closed: only bonded devices get access.
   */
  uint32_t pairing_window_s;
  /** Shows the passkey during pairing. NULL means nobody can enter it. */
  peak_ble_passkey_cb_t passkey_cb;
  /**
   * Allow updating the C6 co-processor from the image in peak.bin during
   * start (only when the bike is stopped). false defers a needed update.
   */
  bool c6_update_allowed;
} peak_ble_config_t;

/** Start the ESP-Hosted Bluetooth controller, NimBLE host, and PEAK services.
 */
esp_err_t peak_ble_start(const peak_ble_config_t *config);

/** Stop PEAK BLE and abort any in-progress BLE OTA session. */
esp_err_t peak_ble_stop(void);

/** Nordic UART Service transport for use with vesc_bridge_start(). */
extern const transport_iface_t transport_peak_ble;

#ifdef __cplusplus
}
#endif

#endif

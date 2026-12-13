/*
 * BLE pairing and bonding (spike for CycleIQ/peak#19, ADR-0006).
 *
 * NUS and OTA characteristics require an encrypted, authenticated (MITM)
 * LE Secure Connections link from a bonded peer. Peak has a display and no
 * keyboard, so it pairs as DisplayOnly: the client enters the 6-digit passkey
 * shown on the screen. New pairings are accepted only while the pairing window
 * is open; outside it the Security Manager rejects every Pairing Request and
 * only already-bonded peers can re-encrypt with their stored keys.
 *
 * Bonds live in the P4's NVS (NimBLE runs on the P4; the C6 is only the
 * controller), so a C6 reset doesn't lose them. Bonded peers that use
 * resolvable private addresses (iOS, Android, macOS) are recognised through
 * the controller's resolving list, which NimBLE refills from NVS every time
 * the host syncs with the controller.
 *
 * Everything here runs on the NimBLE host task, except
 * peak_ble_security_configure(), which runs before the host task starts.
 */
#include "peak_ble_internal.h"

#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "host/ble_gap.h"
#include "host/ble_hs.h"
#include "host/ble_store.h"

#include <inttypes.h>

/* Not declared in a public NimBLE header; ESP-IDF examples declare it too. */
void ble_store_config_init(void);

/* Security levels as NimBLE's ble_hs_cfg.sm_sec_lvl uses them. */
#define PEAK_BLE_SM_LVL_REJECT_PAIRING 1
#define PEAK_BLE_SM_LVL_REQUIRE_MITM 3

#define PEAK_BLE_PASSKEY_MAX 1000000U
#define PEAK_BLE_KEY_SIZE_BYTES 16

static const char *TAG = "peak_ble_sec";

static peak_ble_passkey_cb_t s_passkey_cb;
static bool s_pairing_window_open;
static int64_t s_pairing_window_end_us;
static uint16_t s_passkey_conn_handle = BLE_HS_CONN_HANDLE_NONE;

static void close_pairing_window(const char *reason) {
  if (!s_pairing_window_open) {
    return;
  }
  s_pairing_window_open = false;
  ble_hs_cfg.sm_sec_lvl = PEAK_BLE_SM_LVL_REJECT_PAIRING;
  ESP_LOGI(TAG, "Pairing window closed (%s)", reason);
}

static bool pairing_window_is_open(void) {
  if (s_pairing_window_open &&
      esp_timer_get_time() >= s_pairing_window_end_us) {
    close_pairing_window("timeout");
  }
  return s_pairing_window_open;
}

static void show_passkey(uint32_t passkey) {
  if (s_passkey_cb != NULL) {
    s_passkey_cb(passkey);
  }
}

static void hide_passkey(uint16_t conn_handle) {
  if (s_passkey_conn_handle != conn_handle ||
      s_passkey_conn_handle == BLE_HS_CONN_HANDLE_NONE) {
    return;
  }
  s_passkey_conn_handle = BLE_HS_CONN_HANDLE_NONE;
  show_passkey(PEAK_BLE_PASSKEY_NONE);
}

void peak_ble_security_configure(const peak_ble_config_t *config) {
  s_passkey_cb = config != NULL ? config->passkey_cb : NULL;
  s_passkey_conn_handle = BLE_HS_CONN_HANDLE_NONE;

  ble_hs_cfg.sm_io_cap = BLE_HS_IO_DISPLAY_ONLY;
  ble_hs_cfg.sm_bonding = 1;
  ble_hs_cfg.sm_mitm = 1;
  ble_hs_cfg.sm_sc = 1;
  ble_hs_cfg.sm_sc_only = 1;
  ble_hs_cfg.sm_our_key_dist =
      BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
  ble_hs_cfg.sm_their_key_dist =
      BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
  /* When the bond store is full, a new bond replaces the oldest one. */
  ble_hs_cfg.store_status_cb = ble_store_util_status_rr;
  ble_store_config_init();

  s_pairing_window_open = config != NULL && config->pairing_window_s > 0;
  if (s_pairing_window_open) {
    s_pairing_window_end_us =
        esp_timer_get_time() + (int64_t)config->pairing_window_s * 1000000LL;
    ble_hs_cfg.sm_sec_lvl = PEAK_BLE_SM_LVL_REQUIRE_MITM;
    ESP_LOGI(TAG, "Pairing window open for %" PRIu32 " s",
             config->pairing_window_s);
  } else {
    ble_hs_cfg.sm_sec_lvl = PEAK_BLE_SM_LVL_REJECT_PAIRING;
    ESP_LOGI(TAG, "Pairing closed; only bonded devices can connect");
  }

  int bond_count = 0;
  if (ble_store_util_count(BLE_STORE_OBJ_TYPE_PEER_SEC, &bond_count) == 0) {
    ESP_LOGI(TAG, "%d bonded device(s) in NVS", bond_count);
  }
}

bool peak_ble_security_link_trusted(uint16_t conn_handle) {
  struct ble_gap_conn_desc desc;
  if (ble_gap_conn_find(conn_handle, &desc) != 0) {
    return false;
  }
  return desc.sec_state.encrypted && desc.sec_state.authenticated &&
         desc.sec_state.bonded &&
         desc.sec_state.key_size == PEAK_BLE_KEY_SIZE_BYTES;
}

static void handle_passkey_action(const struct ble_gap_event *event) {
  uint16_t conn_handle = event->passkey.conn_handle;
  if (event->passkey.params.action != BLE_SM_IOACT_DISP ||
      !pairing_window_is_open()) {
    /*
     * With sm_sec_lvl rejecting Pairing Requests this shouldn't happen; drop
     * the link rather than complete a pairing outside the window.
     */
    ESP_LOGW(TAG, "Refusing pairing (action %u, window %s)",
             event->passkey.params.action,
             s_pairing_window_open ? "open" : "closed");
    (void)ble_gap_terminate(conn_handle, BLE_ERR_AUTH_FAIL);
    return;
  }

  struct ble_sm_io io = {
      .action = BLE_SM_IOACT_DISP,
      .passkey = esp_random() % PEAK_BLE_PASSKEY_MAX,
  };
  s_passkey_conn_handle = conn_handle;
  show_passkey(io.passkey);
  ESP_LOGI(TAG, "Passkey shown on the display for connection %u", conn_handle);

  int rc = ble_sm_inject_io(conn_handle, &io);
  if (rc != 0) {
    ESP_LOGE(TAG, "Failed to inject passkey: rc=%d", rc);
    hide_passkey(conn_handle);
    (void)ble_gap_terminate(conn_handle, BLE_ERR_AUTH_FAIL);
  }
}

static void log_peer(const char *what, const struct ble_gap_conn_desc *desc) {
  const uint8_t *a = desc->peer_id_addr.val;
  ESP_LOGI(TAG,
           "%s: peer id %02x:%02x:%02x:%02x:%02x:%02x (type %u), "
           "encrypted=%u authenticated=%u bonded=%u key_size=%u",
           what, a[5], a[4], a[3], a[2], a[1], a[0], desc->peer_id_addr.type,
           desc->sec_state.encrypted, desc->sec_state.authenticated,
           desc->sec_state.bonded, desc->sec_state.key_size);
}

static void handle_enc_change(const struct ble_gap_event *event) {
  uint16_t conn_handle = event->enc_change.conn_handle;
  bool was_pairing = s_passkey_conn_handle == conn_handle;
  hide_passkey(conn_handle);

  struct ble_gap_conn_desc desc;
  if (ble_gap_conn_find(conn_handle, &desc) != 0) {
    return;
  }
  if (event->enc_change.status != 0) {
    /* Typically a peer that has keys we don't (e.g. bond deleted here). */
    ESP_LOGW(TAG, "Encryption failed: status=%d", event->enc_change.status);
    log_peer("Encryption failed", &desc);
    return;
  }

  bool trusted = peak_ble_security_link_trusted(conn_handle);
  log_peer(was_pairing ? "Paired" : "Encrypted", &desc);
  if (!was_pairing) {
    return;
  }
  if (!trusted) {
    /* Never keep a bond that doesn't grant access (e.g. Just Works). */
    ESP_LOGW(TAG, "New bond is not authenticated; deleting it");
    (void)ble_store_util_delete_peer(&desc.peer_id_addr);
    (void)ble_gap_terminate(conn_handle, BLE_ERR_AUTH_FAIL);
    return;
  }
  close_pairing_window("device bonded");
}

int peak_ble_security_gap_event(struct ble_gap_event *event) {
  switch (event->type) {
  case BLE_GAP_EVENT_PASSKEY_ACTION:
    handle_passkey_action(event);
    return 0;

  case BLE_GAP_EVENT_ENC_CHANGE:
    handle_enc_change(event);
    return 0;

  case BLE_GAP_EVENT_REPEAT_PAIRING: {
    /*
     * A bonded peer wants to pair again (it lost its keys). Inside the
     * pairing window, forget the old bond and pair afresh; outside it, keep
     * the old bond and refuse.
     */
    struct ble_gap_conn_desc desc;
    if (!pairing_window_is_open() ||
        ble_gap_conn_find(event->repeat_pairing.conn_handle, &desc) != 0) {
      ESP_LOGW(TAG, "Refusing repeat pairing outside the pairing window");
      return BLE_GAP_REPEAT_PAIRING_IGNORE;
    }
    ESP_LOGI(TAG, "Repeat pairing: deleting the old bond");
    (void)ble_store_util_delete_peer(&desc.peer_id_addr);
    return BLE_GAP_REPEAT_PAIRING_RETRY;
  }

  case BLE_GAP_EVENT_DISCONNECT:
    hide_passkey(event->disconnect.conn.conn_handle);
    return 0;

  default:
    return 0;
  }
}

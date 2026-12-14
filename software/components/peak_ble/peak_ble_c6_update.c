// Keeps the ESP32-C6 co-processor image in step with the P4 (CycleIQ/peak#26).
//
// peak.bin embeds the C6 application image built by
// software/coprocessor/build-c6.sh (see peak_ble's CMakeLists.txt). At BLE
// start, after ESP-Hosted has connected to the C6 and before the Bluetooth
// controller comes up, the P4 compares:
//
//   - the ESP-Hosted version the C6 reports with the P4's own, and
//   - the embedded image's version string (esp_hosted version + hash of
//     Peak's C6 overlay, e.g. "3.1.0+peak.3964021f") with the one this P4
//     last installed (NVS).
//
// If either differs and the caller allows it (bike stopped), the P4 streams
// the embedded image to the C6's inactive OTA slot over SDIO, activates it and
// restarts itself so both sides come up together. The C6 keeps running its old
// image until activation, so a failed or interrupted transfer leaves it as it
// was. Attempts per image version are capped so a C6 that keeps rejecting an
// image can't put the display into a reboot loop.
#include "peak_ble_c6_update.h"

#include "esp_app_desc.h"
#include "esp_app_format.h"
#include "esp_hosted.h"
#include "esp_hosted_api_types.h"
#include "esp_hosted_host_fw_ver.h"
#include "esp_hosted_ota.h"
#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

static const char *TAG = "peak_c6";

#define C6_NVS_NAMESPACE "peak_c6"
#define C6_NVS_KEY_INSTALLED "installed"
#define C6_NVS_KEY_TRY_VERSION "try_ver"
#define C6_NVS_KEY_TRIES "tries"
#define C6_MAX_TRIES_PER_IMAGE 3
#define C6_VERSION_LEN sizeof(((esp_app_desc_t *)0)->version)
// Same chunk size as ESP-Hosted's coprocessor_ota example.
#define C6_OTA_CHUNK_BYTES 1400
// The C6 restarts itself after activation (about 0.6 s plus its boot). The P4
// waits past that before restarting, so its boot-time reset of the C6 can't
// interrupt the C6's first boot of the new image. Value from ESP-Hosted's
// coprocessor_ota example.
#define C6_ACTIVATE_SETTLE_MS 2000

extern const uint8_t c6_image_start[] asm("_binary_c6_app_bin_start");
extern const uint8_t c6_image_end[] asm("_binary_c6_app_bin_end");

static uint8_t s_chunk[C6_OTA_CHUNK_BYTES];

// Reads the embedded image's esp_app_desc_t version. The descriptor is the
// start of the first segment, right after the image and segment headers.
static esp_err_t embedded_image_version(char *out, size_t out_len) {
  size_t image_len = (size_t)(c6_image_end - c6_image_start);
  size_t desc_offset =
      sizeof(esp_image_header_t) + sizeof(esp_image_segment_header_t);
  if (image_len < desc_offset + sizeof(esp_app_desc_t)) {
    return ESP_ERR_INVALID_SIZE;
  }

  esp_image_header_t header;
  memcpy(&header, c6_image_start, sizeof(header));
  esp_app_desc_t desc;
  memcpy(&desc, c6_image_start + desc_offset, sizeof(desc));
  if (header.magic != ESP_IMAGE_HEADER_MAGIC ||
      header.chip_id != ESP_CHIP_ID_ESP32C6 ||
      desc.magic_word != ESP_APP_DESC_MAGIC_WORD) {
    return ESP_ERR_INVALID_VERSION;
  }

  size_t len = strnlen(desc.version, sizeof(desc.version));
  if (len == 0 || len >= out_len) {
    return ESP_ERR_INVALID_VERSION;
  }
  memcpy(out, desc.version, len);
  out[len] = '\0';
  return ESP_OK;
}

// The embedded image must be the ESP-Hosted version the P4 runs. The build
// checks this too; this guards against a stale embedded image.
static bool image_matches_host(const char *image_version) {
  char host_prefix[24];
  snprintf(host_prefix, sizeof(host_prefix), "%d.%d.%d+",
           ESP_HOSTED_VERSION_MAJOR_1, ESP_HOSTED_VERSION_MINOR_1,
           ESP_HOSTED_VERSION_PATCH_1);
  return strncmp(image_version, host_prefix, strlen(host_prefix)) == 0;
}

static void nvs_read_str(nvs_handle_t nvs, const char *key, char *out,
                         size_t out_len) {
  size_t len = out_len;
  if (nvs_get_str(nvs, key, out, &len) != ESP_OK) {
    out[0] = '\0';
  }
}

static esp_err_t stream_image(void) {
  size_t image_len = (size_t)(c6_image_end - c6_image_start);

  esp_err_t err = esp_hosted_slave_ota_begin();
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "C6 OTA begin failed: %s", esp_err_to_name(err));
    return err;
  }

  for (size_t offset = 0; offset < image_len; offset += sizeof(s_chunk)) {
    size_t len = image_len - offset;
    if (len > sizeof(s_chunk)) {
      len = sizeof(s_chunk);
    }
    memcpy(s_chunk, c6_image_start + offset, len);
    err = esp_hosted_slave_ota_write(s_chunk, len);
    if (err != ESP_OK) {
      ESP_LOGE(TAG, "C6 OTA write failed at %u of %u bytes: %s",
               (unsigned)offset, (unsigned)image_len, esp_err_to_name(err));
      // Close the session; the C6 keeps running its current image.
      (void)esp_hosted_slave_ota_end();
      return err;
    }
  }

  // The C6 verifies the image here; a bad image is rejected and not marked
  // bootable.
  err = esp_hosted_slave_ota_end();
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "C6 OTA end (image check) failed: %s", esp_err_to_name(err));
  }
  return err;
}

void peak_ble_c6_update_check(bool allowed) {
  char image_version[C6_VERSION_LEN];
  esp_err_t err = embedded_image_version(image_version, sizeof(image_version));
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "Embedded C6 image is invalid: %s", esp_err_to_name(err));
    return;
  }

  esp_hosted_coprocessor_fwver_t cp = {0};
  err = esp_hosted_get_coprocessor_fwversion(&cp);
  if (err != ESP_OK) {
    // Without the C6's version the decision would be a guess; leave the C6
    // alone and let BLE start with what it has.
    ESP_LOGW(TAG, "Could not read the C6 version: %s; not updating",
             esp_err_to_name(err));
    return;
  }
  bool hosted_differs = cp.major1 != ESP_HOSTED_VERSION_MAJOR_1 ||
                        cp.minor1 != ESP_HOSTED_VERSION_MINOR_1 ||
                        cp.patch1 != ESP_HOSTED_VERSION_PATCH_1;

  nvs_handle_t nvs;
  err = nvs_open(C6_NVS_NAMESPACE, NVS_READWRITE, &nvs);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "NVS open failed: %s; not updating", esp_err_to_name(err));
    return;
  }
  char installed[C6_VERSION_LEN];
  nvs_read_str(nvs, C6_NVS_KEY_INSTALLED, installed, sizeof(installed));

  ESP_LOGI(TAG,
           "ESP-Hosted P4 %d.%d.%d, C6 %" PRIu32 ".%" PRIu32 ".%" PRIu32
           "; C6 image embedded %s, last installed %s",
           ESP_HOSTED_VERSION_MAJOR_1, ESP_HOSTED_VERSION_MINOR_1,
           ESP_HOSTED_VERSION_PATCH_1, cp.major1, cp.minor1, cp.patch1,
           image_version, installed[0] != '\0' ? installed : "(none)");

  if (!hosted_differs && strcmp(installed, image_version) == 0) {
    // In step. Clear any attempt count left from an earlier update.
    (void)nvs_erase_key(nvs, C6_NVS_KEY_TRIES);
    (void)nvs_erase_key(nvs, C6_NVS_KEY_TRY_VERSION);
    (void)nvs_commit(nvs);
    nvs_close(nvs);
    return;
  }

  if (!image_matches_host(image_version)) {
    ESP_LOGE(TAG,
             "Embedded C6 image %s doesn't match the P4's ESP-Hosted "
             "version; not updating",
             image_version);
    nvs_close(nvs);
    return;
  }
  if (!allowed) {
    ESP_LOGW(TAG, "C6 update needed but not allowed now (bike moving); "
                  "deferred to the next boot");
    nvs_close(nvs);
    return;
  }

  char try_version[C6_VERSION_LEN];
  nvs_read_str(nvs, C6_NVS_KEY_TRY_VERSION, try_version, sizeof(try_version));
  uint8_t tries = 0;
  if (strcmp(try_version, image_version) == 0) {
    (void)nvs_get_u8(nvs, C6_NVS_KEY_TRIES, &tries);
  }
  if (tries >= C6_MAX_TRIES_PER_IMAGE) {
    ESP_LOGE(TAG, "C6 update to %s failed %u times; not retrying",
             image_version, (unsigned)tries);
    nvs_close(nvs);
    return;
  }
  // Count the attempt before starting, so a reset mid-update still counts.
  tries++;
  err = nvs_set_str(nvs, C6_NVS_KEY_TRY_VERSION, image_version);
  if (err == ESP_OK) {
    err = nvs_set_u8(nvs, C6_NVS_KEY_TRIES, tries);
  }
  if (err == ESP_OK) {
    err = nvs_commit(nvs);
  }
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "NVS write failed: %s; not updating", esp_err_to_name(err));
    nvs_close(nvs);
    return;
  }

  ESP_LOGW(TAG, "Updating the C6 to %s (%u bytes, attempt %u of %u)",
           image_version, (unsigned)(c6_image_end - c6_image_start),
           (unsigned)tries, (unsigned)C6_MAX_TRIES_PER_IMAGE);
  err = stream_image();
  if (err != ESP_OK) {
    nvs_close(nvs);
    return;
  }

  err = nvs_set_str(nvs, C6_NVS_KEY_INSTALLED, image_version);
  if (err == ESP_OK) {
    err = nvs_commit(nvs);
  }
  nvs_close(nvs);
  if (err != ESP_OK) {
    // The C6 would be updated again next boot; that's only wasted time.
    ESP_LOGW(TAG, "Could not record the installed C6 version: %s",
             esp_err_to_name(err));
  }

  err = esp_hosted_slave_ota_activate();
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "C6 OTA activate failed: %s", esp_err_to_name(err));
  }
  ESP_LOGW(TAG, "C6 updated; restarting the display to reconnect");
  (void)esp_hosted_deinit();
  vTaskDelay(pdMS_TO_TICKS(C6_ACTIVATE_SETTLE_MS));
  esp_restart();
}

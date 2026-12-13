# peak.bin embeds the C6 co-processor image (CycleIQ/peak#26), built by
# software/coprocessor/build-c6.sh into build-c6/image/ at the repository root
# (override with the PEAK_C6_IMAGE_DIR environment variable). The image must
# be the espressif/esp_hosted version in software/dependencies.lock.
if(DEFINED ENV{PEAK_C6_IMAGE_DIR})
  set(PEAK_C6_IMAGE_DIR "$ENV{PEAK_C6_IMAGE_DIR}")
else()
  get_filename_component(PEAK_C6_IMAGE_DIR "${CMAKE_CURRENT_LIST_DIR}/../../../build-c6/image" ABSOLUTE)
endif()
set(_c6_version_file "${PEAK_C6_IMAGE_DIR}/version.txt")
set(_c6_lock_file "${CMAKE_CURRENT_LIST_DIR}/../../dependencies.lock")
if(NOT EXISTS "${PEAK_C6_IMAGE_DIR}/c6_app.bin" OR NOT EXISTS "${_c6_version_file}")
  message(FATAL_ERROR
    "No C6 co-processor image in ${PEAK_C6_IMAGE_DIR}. "
    "Build it first, from the repository root: software/coprocessor/build-c6.sh")
endif()
file(STRINGS "${_c6_version_file}" _c6_image_version LIMIT_COUNT 1)
file(READ "${_c6_lock_file}" _c6_lock)
string(FIND "${_c6_lock}" "\n  espressif/esp_hosted:\n" _c6_pos)
set(_c6_hosted_version "")
if(_c6_pos GREATER -1)
  string(SUBSTRING "${_c6_lock}" ${_c6_pos} -1 _c6_block)
  string(REGEX MATCH "\n    version: ([0-9]+\\.[0-9]+\\.[0-9]+)" _c6_match "${_c6_block}")
  set(_c6_hosted_version "${CMAKE_MATCH_1}")
endif()
if(_c6_hosted_version STREQUAL "")
  message(FATAL_ERROR "Could not read the espressif/esp_hosted version from ${_c6_lock_file}")
endif()
if(NOT _c6_image_version MATCHES "^${_c6_hosted_version}\\+")
  message(FATAL_ERROR
    "The C6 image in ${PEAK_C6_IMAGE_DIR} is ${_c6_image_version}, but the P4 uses "
    "espressif/esp_hosted ${_c6_hosted_version}. Rebuild it: software/coprocessor/build-c6.sh")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_c6_version_file}" "${_c6_lock_file}")
message(STATUS "Embedding C6 co-processor image ${_c6_image_version}")

idf_component_register(
  SRCS
    "peak_ble.c"
    "peak_ble_c6_update.c"
    "peak_ble_gatt.c"
    "peak_ble_security.c"
  INCLUDE_DIRS
    "include"
  PRIV_INCLUDE_DIRS
    "."
  REQUIRES
    vesc
  PRIV_REQUIRES
    bt
    esp_hw_support
    esp_system
    esp_timer
    esp_app_format
    bootloader_support
    nvs_flash
    espressif__esp_hosted
    peak_ota
  EMBED_FILES
    "${PEAK_C6_IMAGE_DIR}/c6_app.bin"
)

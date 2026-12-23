#pragma once
#include <FS.h>
#include <SD_MMC.h>
#include <esp_camera.h>
#include <esp_system.h>
#include "display_board.h"

struct CameraTest {
  bool active = false;
  uint16_t sensorId = 0;
  uint32_t frames = 0, failures = 0;
  char error[64] = {};

  bool start() {
    if (active) return true;
    frames = failures = 0;
    error[0] = 0;
    if (!psramFound()) {
      snprintf(error, sizeof(error), "No PSRAM: select OPI PSRAM");
      return false;
    }
    camera_config_t c{};
    c.ledc_channel = LEDC_CHANNEL_0;
    c.ledc_timer = LEDC_TIMER_0;
    c.pin_d0 = 11; c.pin_d1 = 9; c.pin_d2 = 8; c.pin_d3 = 10;
    c.pin_d4 = 12; c.pin_d5 = 18; c.pin_d6 = 17; c.pin_d7 = 16;
    c.pin_xclk = 15; c.pin_pclk = 13;
    c.pin_vsync = 6; c.pin_href = 7;
    c.pin_sccb_sda = 4; c.pin_sccb_scl = 5;
    c.pin_pwdn = -1; c.pin_reset = -1;
    c.xclk_freq_hz = 20000000;
    c.pixel_format = PIXFORMAT_JPEG;
    c.frame_size = FRAMESIZE_QVGA;
    c.jpeg_quality = 12;
    c.fb_count = 1;
    c.fb_location = CAMERA_FB_IN_PSRAM;
    c.grab_mode = CAMERA_GRAB_WHEN_EMPTY;
    esp_err_t result = esp_camera_init(&c);
    if (result != ESP_OK) {
      snprintf(error, sizeof(error), "Init: %s (0x%X)", esp_err_to_name(result), (unsigned)result);
      Serial.printf("CAMERA ERROR %s\n", error);
      return false;
    }
    active = true;
    sensor_t* sensor = esp_camera_sensor_get();
    if (sensor) sensorId = sensor->id.PID;
    Serial.printf("CAMERA READY sensor=0x%04X JPEG=320x240 PSRAM=1\n", sensorId);
    return true;
  }

  void stop() {
    if (active) esp_camera_deinit();
    active = false;
  }
};

struct SdTestResult {
  bool ok = false, wrote = false;
  size_t written = 0, read = 0;
  uint64_t capacityMb = 0;
  char path[40] = {};
  char text[112] = {};
  char message[72] = "OK: write and read a new file";
};

inline SdTestResult testSdWriteRead() {
  SdTestResult result;
  if (!SD_MMC.setPins(board::kSdClock, board::kSdCommand, board::kSdData0) ||
      !SD_MMC.begin("/sdcard", true, false, SDMMC_FREQ_DEFAULT)) {
    snprintf(result.message, sizeof(result.message), "Mount failed / no card");
    SD_MMC.end();
    return result;
  }
  result.capacityMb = SD_MMC.cardSize() / (1024 * 1024);
  bool unused = false;
  for (unsigned attempt = 0; attempt < 16 && !unused; ++attempt) {
    snprintf(result.path, sizeof(result.path), "/interfaz-test-%08lX.txt", (unsigned long)esp_random());
    unused = !SD_MMC.exists(result.path);
  }
  if (!unused) {
    snprintf(result.message, sizeof(result.message), "No unused filename available");
    SD_MMC.end(); return result;
  }
  char expected[112];
  const size_t length = snprintf(expected, sizeof(expected),
      "Interfaz OS - microSD test\nESP32-S3-CAM\nWrite and read OK\nTest %lu\n", (unsigned long)millis());
  File output = SD_MMC.open(result.path, FILE_WRITE);
  if (!output) {
    snprintf(result.message, sizeof(result.message), "Cannot create file");
    SD_MMC.end(); return result;
  }
  result.written = output.write((const uint8_t*)expected, length);
  output.flush(); output.close();
  result.wrote = result.written == length;
  SD_MMC.end();
  if (!result.wrote) {
    snprintf(result.message, sizeof(result.message), "Incomplete write / card full");
    return result;
  }
  // Reopen the filesystem after flushing/closing, then compare actual bytes.
  if (!SD_MMC.begin("/sdcard", true, false, SDMMC_FREQ_DEFAULT)) {
    snprintf(result.message, sizeof(result.message), "Remount for reading failed");
    SD_MMC.end(); return result;
  }
  File input = SD_MMC.open(result.path, FILE_READ);
  if (!input) {
    snprintf(result.message, sizeof(result.message), "Cannot reopen file");
    SD_MMC.end(); return result;
  }
  const size_t actualSize = input.size();
  result.read = input.read((uint8_t*)result.text, sizeof(result.text) - 1);
  result.text[result.read] = 0;
  result.ok = actualSize == length && result.read == length && memcmp(result.text, expected, length) == 0;
  input.close(); SD_MMC.end();
  snprintf(result.message, sizeof(result.message), "%s", result.ok ? "PASS: read-back matches" : "FAIL: content differs or is incomplete");
  Serial.printf("SD_TEST ok=%d path=%s written=%u read=%u size_mb=%llu\n", result.ok,
      result.path, (unsigned)result.written, (unsigned)result.read, (unsigned long long)result.capacityMb);
  Serial.printf("SD_TEXT_BEGIN\n%sSD_TEXT_END\n", result.text);
  return result;
}

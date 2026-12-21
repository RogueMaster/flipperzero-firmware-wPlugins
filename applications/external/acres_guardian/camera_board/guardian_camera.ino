// ACRES Guardian camera board sketch for an AI-Thinker ESP32-CAM.
// Designed and developed solely by H.E. Alex Judah (Alex Ben Judah). Welcome all. World peace.
//
// What it does: watches with the camera, and when the picture changes it saves a snapshot to the
// camera's own microSD card and tells the Flipper "MOTION <percent>% <file>" over the serial pins.
// ACRES Guardian on the Flipper alerts, vibrates and logs it (Wi-Fi, BT & Camera > Camera board motion).
// It never connects to Wi-Fi and never sends pictures anywhere. Only watch your own space.
//
// Wiring (power the Flipper first, 5V on):
//   ESP32-CAM 5V  -> Flipper pin 1 (5V)      ESP32-CAM GND -> Flipper pin 8 or 18 (GND)
//   ESP32-CAM U0T -> Flipper pin 14 (RX)     ESP32-CAM U0R -> Flipper pin 13 (TX)
// Build: Arduino IDE with the esp32 boards package, board "AI Thinker ESP32-CAM".
// SPDX-License-Identifier: MIT
#include "esp_camera.h"
#include "img_converters.h"
#include "FS.h"
#include "SD_MMC.h"

// AI-Thinker ESP32-CAM pins
#define PWDN_GPIO_NUM 32
#define RESET_GPIO_NUM -1
#define XCLK_GPIO_NUM 0
#define SIOD_GPIO_NUM 26
#define SIOC_GPIO_NUM 27
#define Y9_GPIO_NUM 35
#define Y8_GPIO_NUM 34
#define Y7_GPIO_NUM 39
#define Y6_GPIO_NUM 36
#define Y5_GPIO_NUM 21
#define Y4_GPIO_NUM 19
#define Y3_GPIO_NUM 18
#define Y2_GPIO_NUM 5
#define VSYNC_GPIO_NUM 25
#define HREF_GPIO_NUM 23
#define PCLK_GPIO_NUM 22

static const int W = 320, H = 240, BW = W / 8, BH = H / 8; // compare 8x8 blocks
static uint8_t prevBlocks[BW * BH];
static bool havePrev = false, watching = false, sdOk = false;
static int sensitivity = 5; // 1 (calm) to 10 (jumpy); send "sens 7" to change
static unsigned long lastShot = 0;
static int shotNo = 0;
static String cmd;

static bool startCamera() {
  camera_config_t c = {};
  c.ledc_channel = LEDC_CHANNEL_0; c.ledc_timer = LEDC_TIMER_0;
  c.pin_d0 = Y2_GPIO_NUM; c.pin_d1 = Y3_GPIO_NUM; c.pin_d2 = Y4_GPIO_NUM; c.pin_d3 = Y5_GPIO_NUM;
  c.pin_d4 = Y6_GPIO_NUM; c.pin_d5 = Y7_GPIO_NUM; c.pin_d6 = Y8_GPIO_NUM; c.pin_d7 = Y9_GPIO_NUM;
  c.pin_xclk = XCLK_GPIO_NUM; c.pin_pclk = PCLK_GPIO_NUM; c.pin_vsync = VSYNC_GPIO_NUM; c.pin_href = HREF_GPIO_NUM;
  c.pin_sccb_sda = SIOD_GPIO_NUM; c.pin_sccb_scl = SIOC_GPIO_NUM; c.pin_pwdn = PWDN_GPIO_NUM; c.pin_reset = RESET_GPIO_NUM;
  c.xclk_freq_hz = 20000000; c.pixel_format = PIXFORMAT_GRAYSCALE; c.frame_size = FRAMESIZE_QVGA;
  c.fb_count = 1; c.fb_location = CAMERA_FB_IN_PSRAM; c.grab_mode = CAMERA_GRAB_LATEST;
  return esp_camera_init(&c) == ESP_OK;
}

static void saveShot(camera_fb_t* fb, char* name, size_t n) {
  name[0] = 0;
  if (!sdOk) return;
  uint8_t* jpg = nullptr; size_t len = 0;
  if (!frame2jpg(fb, 70, &jpg, &len)) return;
  snprintf(name, n, "/guardian_%05d.jpg", ++shotNo);
  File f = SD_MMC.open(name, FILE_WRITE);
  if (f) { f.write(jpg, len); f.close(); } else name[0] = 0;
  free(jpg);
}

static void checkFrame() {
  camera_fb_t* fb = esp_camera_fb_get();
  if (!fb) return;
  static uint8_t blocks[BW * BH];
  for (int by = 0; by < BH; by++)
    for (int bx = 0; bx < BW; bx++) {
      uint32_t sum = 0;
      for (int y = 0; y < 8; y++) { const uint8_t* row = fb->buf + (by * 8 + y) * W + bx * 8; for (int x = 0; x < 8; x++) sum += row[x]; }
      blocks[by * BW + bx] = sum / 64;
    }
  if (havePrev) {
    int thr = 34 - sensitivity * 2, changed = 0;
    for (int i = 0; i < BW * BH; i++) if (abs((int)blocks[i] - (int)prevBlocks[i]) > thr) changed++;
    int pct = changed * 100 / (BW * BH);
    int need = 12 - sensitivity; if (need < 2) need = 2;
    if (pct >= need && millis() - lastShot > 4000) {
      lastShot = millis();
      char name[32]; saveShot(fb, name, sizeof(name));
      Serial.printf("MOTION %d%% %s\n", pct, name[0] ? name : "(no SD card)");
    }
  }
  memcpy(prevBlocks, blocks, sizeof(blocks)); havePrev = true;
  esp_camera_fb_return(fb);
}

void setup() {
  Serial.begin(115200);
  if (!startCamera()) { Serial.println("Camera did not start. Check the camera ribbon."); }
  sdOk = SD_MMC.begin("/sdcard", true); // 1-bit mode keeps the flash LED pin free
  Serial.println(sdOk ? "Guardian camera ready (SD card ok)" : "Guardian camera ready (no SD card, no snapshots)");
}

void loop() {
  while (Serial.available()) {
    char ch = Serial.read();
    if (ch == '\n' || ch == '\r') {
      cmd.trim();
      if (cmd == "motion") { watching = true; havePrev = false; Serial.println("Watching for motion"); }
      else if (cmd == "stopscan") { watching = false; Serial.println("Stopped"); }
      else if (cmd.startsWith("sens ")) { sensitivity = constrain(cmd.substring(5).toInt(), 1, 10); Serial.printf("Sensitivity %d\n", sensitivity); }
      else if (cmd == "info") { Serial.println("ACRES Guardian camera board"); }
      cmd = "";
    } else if (cmd.length() < 40) cmd += ch;
  }
  if (watching) checkFrame();
  delay(150);
}

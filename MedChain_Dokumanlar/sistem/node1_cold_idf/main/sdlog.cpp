// sdlog.cpp – bkz. sdlog.h
#include "sdlog.h"
#include "config.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"

#if SD_ENABLED
#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"
#include "driver/sdspi_host.h"
#include "driver/spi_common.h"
#include <dirent.h>
#include <unistd.h>

static const char* MOUNT = "/sdcard";

struct Row {
  uint32_t up;
  int16_t  t;
  uint16_t rh;
  uint8_t  alarm, canOk, seq;
};

static QueueHandle_t s_q = nullptr;
static volatile bool s_fault = true;      // kart acilana kadar "hata"
static sdmmc_card_t* s_card = nullptr;
static FILE*         s_file = nullptr;
static bool          s_busInit = false;
static uint8_t       s_sinceFlush = 0;
static uint32_t      s_dropped = 0;

bool sdlogFaulted() { return s_fault; }

static void unmount() {
  if (s_file) { fclose(s_file); s_file = nullptr; }
  if (s_card) { esp_vfs_fat_sdcard_unmount(MOUNT, s_card); s_card = nullptr; }
}

// Kartta mevcut en buyuk LOG_nnnn.CSV + 1
static int nextFileNo() {
  int maxNo = 0;
  DIR* d = opendir(MOUNT);
  if (!d) return 1;
  struct dirent* e;
  while ((e = readdir(d)) != nullptr) {
    int n = 0;
    if (sscanf(e->d_name, "LOG_%4d.CSV", &n) == 1 || sscanf(e->d_name, "log_%4d.csv", &n) == 1)
      if (n > maxNo) maxNo = n;
  }
  closedir(d);
  return maxNo + 1;
}

static bool tryOpen() {
  if (!s_busInit) {
    spi_bus_config_t bus = {};
    bus.mosi_io_num = PIN_SD_MOSI;
    bus.miso_io_num = PIN_SD_MISO;
    bus.sclk_io_num = PIN_SD_SCK;
    bus.quadwp_io_num = -1;
    bus.quadhd_io_num = -1;
    bus.max_transfer_sz = 4096;
    if (spi_bus_initialize(SPI3_HOST, &bus, SPI_DMA_CH_AUTO) != ESP_OK) return false;
    s_busInit = true;
  }
  sdmmc_host_t host = SDSPI_HOST_DEFAULT();
  host.slot = SPI3_HOST;
  sdspi_device_config_t slot = SDSPI_DEVICE_CONFIG_DEFAULT();
  slot.gpio_cs = PIN_SD_CS;
  slot.host_id = SPI3_HOST;
  esp_vfs_fat_sdmmc_mount_config_t mc = {};
  mc.format_if_mount_failed = false;      // kartin icerigini asla silme
  mc.max_files = 2;
  mc.allocation_unit_size = 16 * 1024;
  esp_err_t e = esp_vfs_fat_sdspi_mount(MOUNT, &host, &slot, &mc, &s_card);
  if (e != ESP_OK) {
    s_card = nullptr;
    LOG("SD", "Kart acilamadi (%s). %lu s sonra tekrar", esp_err_to_name(e),
        (unsigned long)(SD_RETRY_MS / 1000));
    return false;
  }
  char path[32];
  snprintf(path, sizeof(path), "%s/LOG_%04d.CSV", MOUNT, nextFileNo());
  s_file = fopen(path, "w");
  if (!s_file) {
    LOG("SD", "Dosya acilamadi: %s", path);
    unmount();
    return false;
  }
  fprintf(s_file, "uptime_ms;temp_c;rh;alarm;can_ok;seq\n");
  fflush(s_file);
  LOG("SD", "Kart OK, dosya %s", path + strlen(MOUNT));
  s_sinceFlush = 0;
  return true;
}

static void task(void*) {
  uint32_t lastTry = 0;
  bool first = true;
  for (;;) {
    if (!s_file && (first || millis() - lastTry >= SD_RETRY_MS)) {
      first = false;
      lastTry = millis();
      s_fault = !tryOpen();
    }
    Row r;
    if (xQueueReceive(s_q, &r, pdMS_TO_TICKS(500)) != pdTRUE) continue;
    if (!s_file) continue;                  // kart yok: satir kaybolur (CAN'e yine gider)
    int ta = r.t < 0 ? -r.t : r.t;
    int w = fprintf(s_file, "%lu;%s%d.%02d;%u.%u;%u;%u;%u\n", (unsigned long)r.up, r.t < 0 ? "-" : "",
                    ta / 100, ta % 100, (r.rh + 5) / 100, ((r.rh + 5) / 10) % 10, r.alarm, r.canOk,
                    r.seq);
    bool ok = w > 0;
    if (ok && ++s_sinceFlush >= SD_FLUSH_EVERY) {
      s_sinceFlush = 0;
      ok = fflush(s_file) == 0 && fsync(fileno(s_file)) == 0;
    }
    if (!ok) {
      LOG("SD", "Yazma hatasi (kart cikarildi mi?). %lu s sonra yeniden denenecek",
          (unsigned long)(SD_RETRY_MS / 1000));
      unmount();
      s_fault = true;
      lastTry = millis();
    }
  }
}

void sdlogBegin() {
  s_q = xQueueCreate(32, sizeof(Row));
  xTaskCreatePinnedToCore(task, "sdlog", 4096, nullptr, 1, nullptr, 0);
}

void sdlogWrite(uint32_t up, int16_t t, uint16_t rh, bool alarm, bool canOk, uint8_t seq) {
  Row r{up, t, rh, (uint8_t)alarm, (uint8_t)canOk, seq};
  if (s_q && xQueueSend(s_q, &r, 0) != pdTRUE) s_dropped++;
}

#else
void sdlogBegin() { LOG("SD", "SD_ENABLED 0 -> kara kutu kapali"); }
void sdlogWrite(uint32_t, int16_t, uint16_t, bool, bool, uint8_t) {}
bool sdlogFaulted() { return false; }
#endif

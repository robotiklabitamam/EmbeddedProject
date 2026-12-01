// i2c_bus.cpp – ESP-IDF yeni I2C master surucusu (driver/i2c_master.h)
#include "i2c_bus.h"
#include "esp_log.h"

static i2c_master_bus_handle_t s_bus = nullptr;

bool i2cBusBegin() {
  i2c_master_bus_config_t cfg = {};
  cfg.i2c_port          = I2C_NUM_0;
  cfg.sda_io_num        = PIN_SDA;
  cfg.scl_io_num        = PIN_SCL;
  cfg.clk_source        = I2C_CLK_SRC_DEFAULT;
  cfg.glitch_ignore_cnt = 7;
  // GY-521 ve BME280 modullerinde pull-up var; dahili pull-up sadece yedek.
  cfg.flags.enable_internal_pullup = 1;

  esp_err_t err = i2c_new_master_bus(&cfg, &s_bus);
  if (err != ESP_OK) {
    LOG("I2C", "Hat baslatilamadi: %s", esp_err_to_name(err));
    s_bus = nullptr;
    return false;
  }
  // Sensor kablosu cekildiginde her islemde surucu hata logu basar; bunu
  // kendi ariza mantigimiz zaten raporluyor, seri portu bogmasin.
  // Hata sonrasi surucu hatti kendisi resetler ve "GPIO 21 is not usable"
  // uyarisi basar (zararsiz). Ikisini de susturuyoruz.
  esp_log_level_set("i2c.master", ESP_LOG_NONE);
  esp_log_level_set("i2c.common", ESP_LOG_NONE);
  return true;
}

bool i2cProbe(uint8_t addr) {
  if (!s_bus) return false;
  return i2c_master_probe(s_bus, addr, 20) == ESP_OK;
}

void i2cBusScan() {
  if (!s_bus) return;
  char line[160];
  int  pos   = 0;
  int  found = 0;
  line[0] = '\0';
  for (uint8_t a = 0x08; a < 0x78; a++) {
    if (i2cProbe(a)) {
      found++;
      if (pos < (int)sizeof(line) - 6) pos += snprintf(line + pos, sizeof(line) - pos, " 0x%02X", a);
    }
  }
  if (found) LOG("I2C", "Tarama: %d cihaz bulundu:%s", found, line);
  else       LOG("I2C", "Tarama: HIC cihaz bulunamadi! SDA=GPIO%d SCL=GPIO%d kablolari kontrol edin",
                 (int)PIN_SDA, (int)PIN_SCL);
}

bool i2cAddDevice(uint8_t addr, i2c_master_dev_handle_t* dev) {
  if (!s_bus || !dev) return false;
  if (*dev) return true;
  i2c_device_config_t dc = {};
  dc.dev_addr_length = I2C_ADDR_BIT_LEN_7;
  dc.device_address  = addr;
  dc.scl_speed_hz    = I2C_FREQ_HZ;
  if (i2c_master_bus_add_device(s_bus, &dc, dev) != ESP_OK) {
    *dev = nullptr;
    return false;
  }
  return true;
}

void i2cRemoveDevice(i2c_master_dev_handle_t* dev) {
  if (dev && *dev) {
    i2c_master_bus_rm_device(*dev);
    *dev = nullptr;
  }
}

bool i2cWriteReg(i2c_master_dev_handle_t dev, uint8_t reg, uint8_t val) {
  if (!dev) return false;
  uint8_t buf[2] = { reg, val };
  return i2c_master_transmit(dev, buf, 2, I2C_TIMEOUT_MS) == ESP_OK;
}

bool i2cReadRegs(i2c_master_dev_handle_t dev, uint8_t reg, uint8_t* buf, size_t len) {
  if (!dev) return false;
  return i2c_master_transmit_receive(dev, &reg, 1, buf, len, I2C_TIMEOUT_MS) == ESP_OK;
}

bool i2cReadReg(i2c_master_dev_handle_t dev, uint8_t reg, uint8_t* val) {
  return i2cReadRegs(dev, reg, val, 1);
}

// mfrc522.cpp – RC522 SPI surucusu (ESP-IDF)
// SPI: mode 0, MSB first, 4 MHz. Adres byte'i: bit7 = 1 okuma / 0 yazma,
// bit6..1 = register adresi, bit0 = 0 (datasheet 8.1.2.3).
#include "mfrc522.h"
#include "config.h"
#include "driver/spi_master.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_rom_sys.h"

static spi_device_handle_t s_dev = nullptr;

// PCD komutlari
constexpr uint8_t CMD_IDLE       = 0x00;
constexpr uint8_t CMD_TRANSCEIVE = 0x0C;

// PICC (kart) komutlari, ISO 14443-3
constexpr uint8_t PICC_REQA = 0x26;
constexpr uint8_t PICC_HLTA = 0x50;
constexpr uint8_t PICC_CT   = 0x88;    // cascade tag
static const uint8_t PICC_SEL[3] = {0x93, 0x95, 0x97};   // cascade seviye 1/2/3

enum XferStatus : uint8_t { XF_OK, XF_TIMEOUT, XF_ERROR, XF_COLLISION, XF_NOROOM };

static inline uint8_t addrWrite(uint8_t reg) { return (uint8_t)((reg << 1) & 0x7E); }
static inline uint8_t addrRead(uint8_t reg)  { return (uint8_t)(0x80 | ((reg << 1) & 0x7E)); }

// ---------------------------------------------------------------------
// SPI register erisimi
// ---------------------------------------------------------------------
uint8_t mfrc522ReadReg(uint8_t reg) {
  if (!s_dev) return 0xFF;
  spi_transaction_t t = {};
  t.flags      = SPI_TRANS_USE_TXDATA | SPI_TRANS_USE_RXDATA;
  t.length     = 16;
  t.tx_data[0] = addrRead(reg);
  t.tx_data[1] = 0x00;
  if (spi_device_polling_transmit(s_dev, &t) != ESP_OK) return 0xFF;
  return t.rx_data[1];
}

void mfrc522WriteReg(uint8_t reg, uint8_t value) {
  if (!s_dev) return;
  spi_transaction_t t = {};
  t.flags      = SPI_TRANS_USE_TXDATA;
  t.length     = 16;
  t.tx_data[0] = addrWrite(reg);
  t.tx_data[1] = value;
  spi_device_polling_transmit(s_dev, &t);
}

static void setBits(uint8_t reg, uint8_t mask)   { mfrc522WriteReg(reg, mfrc522ReadReg(reg) | mask); }
static void clearBits(uint8_t reg, uint8_t mask) { mfrc522WriteReg(reg, mfrc522ReadReg(reg) & (uint8_t)~mask); }

constexpr uint8_t FIFO_MAX_XFER = 16;   // bu projede en uzun cerceve 9 byte

static void writeFifo(const uint8_t* data, uint8_t n) {
  if (!s_dev || n == 0) return;
  if (n > FIFO_MAX_XFER) n = FIFO_MAX_XFER;
  uint8_t buf[1 + FIFO_MAX_XFER];
  buf[0] = addrWrite(RC_FIFODataReg);
  memcpy(buf + 1, data, n);
  spi_transaction_t t = {};
  t.length    = 8 * (n + 1);
  t.tx_buffer = buf;
  spi_device_polling_transmit(s_dev, &t);
}

// Coklu okuma: adres byte'i n kez gonderilir, her cevap bir onceki adresin verisidir.
static void readFifo(uint8_t* data, uint8_t n) {
  if (!s_dev || n == 0) return;
  if (n > FIFO_MAX_XFER) n = FIFO_MAX_XFER;
  uint8_t tx[1 + FIFO_MAX_XFER], rx[1 + FIFO_MAX_XFER];
  memset(tx, addrRead(RC_FIFODataReg), n);
  tx[n] = 0x00;
  spi_transaction_t t = {};
  t.length    = 8 * (n + 1);
  t.tx_buffer = tx;
  t.rx_buffer = rx;
  if (spi_device_polling_transmit(s_dev, &t) == ESP_OK) memcpy(data, rx + 1, n);
}

// ---------------------------------------------------------------------
// ISO 14443-3 CRC_A: polinom x^16+x^12+x^5+1 (yansitilmis 0x8408), baslangic 0x6363
// ---------------------------------------------------------------------
uint16_t mfrc522CrcA(const uint8_t* data, size_t len) {
  uint16_t crc = 0x6363;
  for (size_t i = 0; i < len; i++) {
    uint8_t ch = (uint8_t)(data[i] ^ (uint8_t)(crc & 0x00FF));
    ch = (uint8_t)(ch ^ (ch << 4));
    crc = (uint16_t)((crc >> 8) ^ ((uint16_t)ch << 8) ^ ((uint16_t)ch << 3) ^ ((uint16_t)ch >> 4));
  }
  return crc;   // once dusuk byte gonderilir
}

static void appendCrc(uint8_t* frame, size_t len) {
  uint16_t crc = mfrc522CrcA(frame, len);
  frame[len]     = (uint8_t)(crc & 0xFF);
  frame[len + 1] = (uint8_t)(crc >> 8);
}

// ---------------------------------------------------------------------
// Kartla haberlesme (Transceive). RC522 zamanlayicisi (TAuto) gonderim
// bitince baslar; kart cevap vermezse ~5 ms sonra TimerIRq ile biter.
// txLastBits: son byte'in gecerli bit sayisi (0 = 8 bit). REQA icin 7.
// ---------------------------------------------------------------------
static XferStatus transceive(const uint8_t* send, uint8_t sendLen,
                             uint8_t* back, uint8_t* backLen,
                             uint8_t txLastBits, uint8_t* rxValidBits) {
  mfrc522WriteReg(RC_CommandReg, CMD_IDLE);        // calisan komutu durdur
  mfrc522WriteReg(RC_ComIrqReg, 0x7F);             // tum IRQ bitlerini temizle
  mfrc522WriteReg(RC_FIFOLevelReg, 0x80);          // FIFO'yu bosalt
  writeFifo(send, sendLen);
  mfrc522WriteReg(RC_BitFramingReg, txLastBits & 0x07);
  mfrc522WriteReg(RC_CommandReg, CMD_TRANSCEIVE);
  setBits(RC_BitFramingReg, 0x80);                 // StartSend

  const int64_t deadline = esp_timer_get_time() + RC522_SW_TIMEOUT_US;
  for (;;) {
    uint8_t irq = mfrc522ReadReg(RC_ComIrqReg);
    if (irq & 0x30) break;                         // RxIRq | IdleIRq: cevap geldi
    if (irq & 0x01) return XF_TIMEOUT;             // TimerIRq: kart cevap vermedi
    if (esp_timer_get_time() > deadline) return XF_TIMEOUT;   // cip cevap vermiyor
  }

  uint8_t err = mfrc522ReadReg(RC_ErrorReg);
  if (err & 0x13) return XF_ERROR;                 // BufferOvfl | ParityErr | ProtocolErr

  uint8_t n = mfrc522ReadReg(RC_FIFOLevelReg);
  if (n > *backLen) return XF_NOROOM;
  *backLen = n;
  readFifo(back, n);
  if (rxValidBits) *rxValidBits = mfrc522ReadReg(RC_ControlReg) & 0x07;

  if (err & 0x08) return XF_COLLISION;             // CollErr
  return XF_OK;
}

// ---------------------------------------------------------------------
// Disariya acik fonksiyonlar
// ---------------------------------------------------------------------
bool mfrc522Begin() {
  gpio_config_t io = {};
  io.pin_bit_mask = 1ULL << PIN_RFID_RST;
  io.mode         = GPIO_MODE_OUTPUT;
  gpio_config(&io);
  gpio_set_level(PIN_RFID_RST, 1);

  spi_bus_config_t bus = {};
  bus.mosi_io_num     = PIN_RFID_MOSI;
  bus.miso_io_num     = PIN_RFID_MISO;
  bus.sclk_io_num     = PIN_RFID_SCK;
  bus.quadwp_io_num   = -1;
  bus.quadhd_io_num   = -1;
  bus.data4_io_num    = -1;
  bus.data5_io_num    = -1;
  bus.data6_io_num    = -1;
  bus.data7_io_num    = -1;
  bus.max_transfer_sz = 32;
  esp_err_t e = spi_bus_initialize(SPI3_HOST, &bus, SPI_DMA_DISABLED);
  if (e != ESP_OK) {
    LOG("RFID", "HATA: spi_bus_initialize: %s", esp_err_to_name(e));
    return false;
  }

  spi_device_interface_config_t dev = {};
  dev.clock_speed_hz = RC522_SPI_HZ;
  dev.mode           = 0;
  dev.spics_io_num   = PIN_RFID_SS;
  dev.queue_size     = 1;
  e = spi_bus_add_device(SPI3_HOST, &dev, &s_dev);
  if (e != ESP_OK) {
    LOG("RFID", "HATA: spi_bus_add_device: %s", esp_err_to_name(e));
    s_dev = nullptr;
    return false;
  }
  return true;
}

// Klasik kutuphanedeki PCD_Init() karsiligi
void mfrc522Init() {
  // Hard reset: NRSTPD LOW -> HIGH (datasheet 8.8.1, >100 ns). Osilator
  // kalkis suresi icin klasik kutuphane gibi 50 ms bekle (sadece acilista
  // ve cip yanit vermediginde).
  gpio_set_level(PIN_RFID_RST, 0);
  esp_rom_delay_us(10);
  gpio_set_level(PIN_RFID_RST, 1);
  vTaskDelay(pdMS_TO_TICKS(50));

  mfrc522WriteReg(RC_TxModeReg, 0x00);
  mfrc522WriteReg(RC_RxModeReg, 0x00);
  mfrc522WriteReg(RC_ModWidthReg, 0x26);
  mfrc522WriteReg(RC_TModeReg, 0x80);         // TAuto: zamanlayici gonderim bitince baslar
  mfrc522WriteReg(RC_TPrescalerReg, 0xA9);    // 13.56 MHz / (2*169+1) = 40 kHz -> 25 us/tik
  mfrc522WriteReg(RC_TReloadRegH, (RC522_TIMER_RELOAD >> 8) & 0xFF);
  mfrc522WriteReg(RC_TReloadRegL, RC522_TIMER_RELOAD & 0xFF);
  mfrc522WriteReg(RC_TxASKReg, 0x40);         // %100 ASK modulasyonu
  mfrc522WriteReg(RC_ModeReg, 0x3D);          // CRC on-degeri 0x6363 (ISO 14443-3)

  uint8_t txc = mfrc522ReadReg(RC_TxControlReg);   // anteni ac (Tx1RFEn | Tx2RFEn)
  if ((txc & 0x03) != 0x03) mfrc522WriteReg(RC_TxControlReg, txc | 0x03);
}

bool mfrc522RequestA() {
  mfrc522WriteReg(RC_TxModeReg, 0x00);
  mfrc522WriteReg(RC_RxModeReg, 0x00);
  mfrc522WriteReg(RC_ModWidthReg, 0x26);
  clearBits(RC_CollReg, 0x80);                // ValuesAfterColl

  uint8_t cmd = PICC_REQA;
  uint8_t atqa[2];
  uint8_t len = sizeof(atqa);
  uint8_t validBits = 0;
  XferStatus st = transceive(&cmd, 1, atqa, &len, 7, &validBits);   // REQA 7 bit
  if (st == XF_COLLISION) return true;        // birden fazla kart: yine de kart var
  return st == XF_OK && len == 2 && validBits == 0;
}

// Anticollision + select, cascade seviye 1..3. Alanda tek kart oldugu
// varsayilir: carpisma olursa false doner, bir sonraki sorguda tekrar denenir.
bool mfrc522ReadUid(uint8_t* uid, uint8_t* size) {
  uint8_t n = 0;
  clearBits(RC_CollReg, 0x80);

  for (uint8_t level = 0; level < 3; level++) {
    // ANTICOLLISION: [SEL, NVB=0x20] -> 4 byte UID parcasi + BCC
    uint8_t ac[2] = { PICC_SEL[level], 0x20 };
    uint8_t part[5];
    uint8_t len = sizeof(part);
    if (transceive(ac, 2, part, &len, 0, nullptr) != XF_OK || len != 5) return false;
    if ((uint8_t)(part[0] ^ part[1] ^ part[2] ^ part[3]) != part[4]) return false;   // BCC

    // SELECT: [SEL, NVB=0x70, 4 byte, BCC, CRC_A] -> SAK + CRC_A
    uint8_t sel[9] = { PICC_SEL[level], 0x70, part[0], part[1], part[2], part[3], part[4], 0, 0 };
    appendCrc(sel, 7);
    uint8_t sak[3];
    len = sizeof(sak);
    uint8_t validBits = 0;
    if (transceive(sel, 9, sak, &len, 0, &validBits) != XF_OK || len != 3 || validBits != 0) return false;
    uint16_t crc = mfrc522CrcA(sak, 1);
    if (sak[1] != (uint8_t)(crc & 0xFF) || sak[2] != (uint8_t)(crc >> 8)) return false;

    if (sak[0] & 0x04) {                      // UID tamamlanmadi: CT + 3 byte, sonraki seviye
      if (part[0] != PICC_CT) return false;
      memcpy(uid + n, part + 1, 3);
      n += 3;
    } else {                                  // son seviye: 4 byte
      memcpy(uid + n, part, 4);
      n += 4;
      *size = n;                              // 4, 7 veya 10
      return true;
    }
  }
  return false;
}

void mfrc522HaltA() {
  uint8_t cmd[4] = { PICC_HLTA, 0x00, 0, 0 };
  appendCrc(cmd, 2);
  uint8_t back[2];
  uint8_t len = sizeof(back);
  // Kart HLTA'ya cevap vermez; zaman asimi = basarili
  transceive(cmd, sizeof(cmd), back, &len, 0, nullptr);
}

void mfrc522StopCrypto1() {
  clearBits(RC_Status2Reg, 0x08);             // MFCrypto1On
}

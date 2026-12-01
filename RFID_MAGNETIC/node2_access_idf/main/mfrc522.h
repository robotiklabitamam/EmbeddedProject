// mfrc522.h – RC522 (NXP MFRC522) icin kucuk SPI surucusu (ESP-IDF spi_master)
// Arduino'daki MFRC522 kutuphanesinin bu projede kullanilan kisminin karsiligi:
// register okuma/yazma, REQA, anticollision + select (4/7/10 byte UID), HLTA.
#pragma once
#include <cstdint>
#include <cstddef>

// Register adresleri (datasheet bolum 9.2)
enum Mfrc522Reg : uint8_t {
  RC_CommandReg     = 0x01,
  RC_ComIrqReg      = 0x04,
  RC_ErrorReg       = 0x06,
  RC_Status2Reg     = 0x08,
  RC_FIFODataReg    = 0x09,
  RC_FIFOLevelReg   = 0x0A,
  RC_ControlReg     = 0x0C,
  RC_BitFramingReg  = 0x0D,
  RC_CollReg        = 0x0E,
  RC_ModeReg        = 0x11,
  RC_TxModeReg      = 0x12,
  RC_RxModeReg      = 0x13,
  RC_TxControlReg   = 0x14,
  RC_TxASKReg       = 0x15,
  RC_ModWidthReg    = 0x24,
  RC_TModeReg       = 0x2A,
  RC_TPrescalerReg  = 0x2B,
  RC_TReloadRegH    = 0x2C,
  RC_TReloadRegL    = 0x2D,
  RC_VersionReg     = 0x37,
};

bool     mfrc522Begin();                          // SPI bus + cihaz + RST pini (bir kez)
void     mfrc522Init();                           // hard reset + register ayarlari + anten
uint8_t  mfrc522ReadReg(uint8_t reg);
void     mfrc522WriteReg(uint8_t reg, uint8_t value);
bool     mfrc522RequestA();                       // alanda IDLE kart var mi (REQA)
bool     mfrc522ReadUid(uint8_t* uid, uint8_t* size);   // anticollision + select
void     mfrc522HaltA();
void     mfrc522StopCrypto1();
uint16_t mfrc522CrcA(const uint8_t* data, size_t len);  // ISO 14443-3 CRC_A

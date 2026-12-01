// i2c_bus.h – ortak I2C hatti (GPIO21/22, 400 kHz) ve register yardimcilari
#pragma once
#include "config.h"
#include "driver/i2c_master.h"

bool i2cBusBegin();
void i2cBusScan();                 // bulunan adresleri seri porta yazar
bool i2cProbe(uint8_t addr);

// Cihaz ekle / cikar (handle nullptr ise eklenmemis demektir)
bool i2cAddDevice(uint8_t addr, i2c_master_dev_handle_t* dev);
void i2cRemoveDevice(i2c_master_dev_handle_t* dev);

bool i2cWriteReg(i2c_master_dev_handle_t dev, uint8_t reg, uint8_t val);
bool i2cReadRegs(i2c_master_dev_handle_t dev, uint8_t reg, uint8_t* buf, size_t len);
bool i2cReadReg(i2c_master_dev_handle_t dev, uint8_t reg, uint8_t* val);

#pragma once
#include <stdint.h>

// Minimal BME280 driver written directly from the Bosch datasheet
// (BST-BME280-DS002). No vendor library: forced-mode one-shot measurement,
// which is what a duty-cycled battery node wants — the sensor sleeps at
// ~0.1 uA between wakes and never free-runs.

struct Bme280Reading {
    int32_t  temp_centi_c;   // 0.01 C resolution
    uint32_t press_pa;       // Pa
    uint32_t hum_milli_pct;  // 0.001 %RH resolution
};

class Bme280 {
public:
    // Probes the chip ID, resets, loads calibration. False if not found.
    bool begin(uint8_t i2c_addr);

    // Triggers one forced-mode conversion and blocks until done (~10 ms
    // at 1x oversampling). False on I2C error.
    bool read(Bme280Reading &out);

private:
    uint8_t addr_ = 0;
    int32_t t_fine_ = 0;

    // Calibration words (datasheet table 16)
    uint16_t dig_T1_ = 0; int16_t dig_T2_ = 0, dig_T3_ = 0;
    uint16_t dig_P1_ = 0; int16_t dig_P2_ = 0, dig_P3_ = 0, dig_P4_ = 0,
             dig_P5_ = 0, dig_P6_ = 0, dig_P7_ = 0, dig_P8_ = 0, dig_P9_ = 0;
    uint8_t  dig_H1_ = 0, dig_H3_ = 0; int16_t dig_H2_ = 0, dig_H4_ = 0,
             dig_H5_ = 0; int8_t dig_H6_ = 0;

    bool readCalibration();
    int32_t  compensateT(int32_t adc);
    uint32_t compensateP(int32_t adc);
    uint32_t compensateH(int32_t adc);

    bool write8(uint8_t reg, uint8_t val);
    bool readBytes(uint8_t reg, uint8_t *buf, uint8_t len);
};

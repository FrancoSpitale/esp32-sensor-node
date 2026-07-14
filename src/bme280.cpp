#include "bme280.h"
#include <Wire.h>

// Registers (datasheet section 5.4)
static const uint8_t REG_ID        = 0xD0;
static const uint8_t REG_RESET     = 0xE0;
static const uint8_t REG_CTRL_HUM  = 0xF2;
static const uint8_t REG_STATUS    = 0xF3;
static const uint8_t REG_CTRL_MEAS = 0xF4;
static const uint8_t REG_DATA      = 0xF7;  // 8-byte burst: press, temp, hum
static const uint8_t CHIP_ID       = 0x60;

bool Bme280::begin(uint8_t i2c_addr) {
    addr_ = i2c_addr;

    uint8_t id = 0;
    if (!readBytes(REG_ID, &id, 1) || id != CHIP_ID) return false;

    write8(REG_RESET, 0xB6);
    delay(10);  // startup time after reset, datasheet t_startup max 2 ms

    return readCalibration();
}

bool Bme280::read(Bme280Reading &out) {
    // ctrl_hum must be written before ctrl_meas to take effect (sec 5.4.3).
    // 1x oversampling everywhere: lowest energy per conversion, and this
    // application averages over minutes anyway.
    if (!write8(REG_CTRL_HUM, 0x01)) return false;
    if (!write8(REG_CTRL_MEAS, (0x01 << 5) | (0x01 << 2) | 0x01)) return false; // forced

    // Max measurement time at 1x/1x/1x is ~9.3 ms (appendix B).
    delay(10);
    uint8_t status;
    for (int i = 0; i < 10; i++) {
        if (!readBytes(REG_STATUS, &status, 1)) return false;
        if (!(status & 0x08)) break;  // measuring bit cleared
        delay(2);
    }

    uint8_t d[8];
    if (!readBytes(REG_DATA, d, 8)) return false;

    int32_t adc_p = ((int32_t)d[0] << 12) | ((int32_t)d[1] << 4) | (d[2] >> 4);
    int32_t adc_t = ((int32_t)d[3] << 12) | ((int32_t)d[4] << 4) | (d[5] >> 4);
    int32_t adc_h = ((int32_t)d[6] << 8) | d[7];

    out.temp_centi_c  = compensateT(adc_t);   // must run first: sets t_fine_
    out.press_pa      = compensateP(adc_p);
    out.hum_milli_pct = compensateH(adc_h);
    return true;
}

bool Bme280::readCalibration() {
    uint8_t b[26];
    if (!readBytes(0x88, b, 26)) return false;

    dig_T1_ = (uint16_t)(b[1] << 8 | b[0]);
    dig_T2_ = (int16_t)(b[3] << 8 | b[2]);
    dig_T3_ = (int16_t)(b[5] << 8 | b[4]);
    dig_P1_ = (uint16_t)(b[7] << 8 | b[6]);
    dig_P2_ = (int16_t)(b[9] << 8 | b[8]);
    dig_P3_ = (int16_t)(b[11] << 8 | b[10]);
    dig_P4_ = (int16_t)(b[13] << 8 | b[12]);
    dig_P5_ = (int16_t)(b[15] << 8 | b[14]);
    dig_P6_ = (int16_t)(b[17] << 8 | b[16]);
    dig_P7_ = (int16_t)(b[19] << 8 | b[18]);
    dig_P8_ = (int16_t)(b[21] << 8 | b[20]);
    dig_P9_ = (int16_t)(b[23] << 8 | b[22]);
    dig_H1_ = b[25];

    uint8_t h[7];
    if (!readBytes(0xE1, h, 7)) return false;

    dig_H2_ = (int16_t)(h[1] << 8 | h[0]);
    dig_H3_ = h[2];
    // H4/H5 share a nibble (datasheet table 16): 0xE4..0xE6
    dig_H4_ = (int16_t)((h[3] << 4) | (h[4] & 0x0F));
    dig_H5_ = (int16_t)((h[5] << 4) | (h[4] >> 4));
    dig_H6_ = (int8_t)h[6];
    return true;
}

// Fixed-point compensation routines transcribed from datasheet section 4.2.3.
// Kept verbatim on purpose: reviewability against the reference beats style.
int32_t Bme280::compensateT(int32_t adc) {
    int32_t var1 = ((((adc >> 3) - ((int32_t)dig_T1_ << 1))) * ((int32_t)dig_T2_)) >> 11;
    int32_t var2 = (((((adc >> 4) - ((int32_t)dig_T1_)) *
                      ((adc >> 4) - ((int32_t)dig_T1_))) >> 12) *
                    ((int32_t)dig_T3_)) >> 14;
    t_fine_ = var1 + var2;
    return (t_fine_ * 5 + 128) >> 8;
}

uint32_t Bme280::compensateP(int32_t adc) {
    int64_t var1 = (int64_t)t_fine_ - 128000;
    int64_t var2 = var1 * var1 * (int64_t)dig_P6_;
    var2 = var2 + ((var1 * (int64_t)dig_P5_) << 17);
    var2 = var2 + (((int64_t)dig_P4_) << 35);
    var1 = ((var1 * var1 * (int64_t)dig_P3_) >> 8) + ((var1 * (int64_t)dig_P2_) << 12);
    var1 = (((((int64_t)1) << 47) + var1)) * ((int64_t)dig_P1_) >> 33;
    if (var1 == 0) return 0;  // avoid div-by-zero on bad calibration
    int64_t p = 1048576 - adc;
    p = (((p << 31) - var2) * 3125) / var1;
    var1 = (((int64_t)dig_P9_) * (p >> 13) * (p >> 13)) >> 25;
    var2 = (((int64_t)dig_P8_) * p) >> 19;
    p = ((p + var1 + var2) >> 8) + (((int64_t)dig_P7_) << 4);
    return (uint32_t)(p / 256);  // Q24.8 -> Pa
}

uint32_t Bme280::compensateH(int32_t adc) {
    int32_t v = t_fine_ - (int32_t)76800;
    v = (((((adc << 14) - (((int32_t)dig_H4_) << 20) - (((int32_t)dig_H5_) * v)) +
           ((int32_t)16384)) >> 15) *
         (((((((v * ((int32_t)dig_H6_)) >> 10) *
              (((v * ((int32_t)dig_H3_)) >> 11) + ((int32_t)32768))) >> 10) +
            ((int32_t)2097152)) * ((int32_t)dig_H2_) + 8192) >> 14));
    v = v - (((((v >> 15) * (v >> 15)) >> 7) * ((int32_t)dig_H1_)) >> 4);
    v = v < 0 ? 0 : v;
    v = v > 419430400 ? 419430400 : v;
    // Q22.10 %RH -> milli-percent
    return (uint32_t)(((uint64_t)(v >> 12) * 1000) >> 10);
}

bool Bme280::write8(uint8_t reg, uint8_t val) {
    Wire.beginTransmission(addr_);
    Wire.write(reg);
    Wire.write(val);
    return Wire.endTransmission() == 0;
}

bool Bme280::readBytes(uint8_t reg, uint8_t *buf, uint8_t len) {
    Wire.beginTransmission(addr_);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0) return false;
    if (Wire.requestFrom((int)addr_, (int)len) != len) return false;
    for (uint8_t i = 0; i < len; i++) buf[i] = Wire.read();
    return true;
}

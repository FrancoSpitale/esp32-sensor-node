#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

// Ring buffer of sensor samples kept in RTC slow memory so it survives deep
// sleep. Plain C, no dynamic allocation, no dependencies — also compiles on
// the host for unit testing.
//
// A CRC over the payload detects corruption after brownout or a cold boot
// with garbage RTC RAM: on mismatch the buffer resets itself instead of
// uploading junk.

#define TB_CAPACITY 16

struct Sample {
    uint32_t timestamp_s;   // seconds since first boot (RTC clock)
    int32_t  temp_centi_c;  // 25.31 C -> 2531
    uint32_t press_pa;      // pascals
    uint32_t hum_milli_pct; // 46.333 % -> 46333
};

struct TelemetryBuffer {
    uint32_t magic;
    uint16_t head;   // next write position
    uint16_t count;  // valid samples (<= TB_CAPACITY)
    Sample   samples[TB_CAPACITY];
    uint16_t crc;
};

static const uint32_t TB_MAGIC = 0x7E1E0DA7;

// CCITT CRC-16, bitwise — tiny and good enough for a 300-byte struct.
static inline uint16_t tb_crc16(const uint8_t *data, size_t len) {
    uint16_t crc = 0xFFFF;
    for (size_t i = 0; i < len; i++) {
        crc ^= (uint16_t)data[i] << 8;
        for (int b = 0; b < 8; b++)
            crc = (crc & 0x8000) ? (uint16_t)((crc << 1) ^ 0x1021) : (uint16_t)(crc << 1);
    }
    return crc;
}

static inline uint16_t tb_compute_crc(const TelemetryBuffer *tb) {
    // CRC covers everything up to (not including) the crc field itself.
    return tb_crc16((const uint8_t *)tb, offsetof(TelemetryBuffer, crc));
}

static inline void tb_reset(TelemetryBuffer *tb) {
    memset(tb, 0, sizeof(*tb));
    tb->magic = TB_MAGIC;
    tb->crc = tb_compute_crc(tb);
}

// Returns true if the buffer was valid; false if it had to be reset.
static inline bool tb_validate(TelemetryBuffer *tb) {
    if (tb->magic == TB_MAGIC && tb->count <= TB_CAPACITY &&
        tb->head < TB_CAPACITY && tb->crc == tb_compute_crc(tb))
        return true;
    tb_reset(tb);
    return false;
}

// Overwrites the oldest sample when full: on prolonged uplink failure we keep
// the freshest data rather than stalling acquisition.
static inline void tb_push(TelemetryBuffer *tb, const Sample *s) {
    tb->samples[tb->head] = *s;
    tb->head = (uint16_t)((tb->head + 1) % TB_CAPACITY);
    if (tb->count < TB_CAPACITY) tb->count++;
    tb->crc = tb_compute_crc(tb);
}

// Oldest-first read; idx in [0, count).
static inline const Sample *tb_get(const TelemetryBuffer *tb, uint16_t idx) {
    uint16_t start = (uint16_t)((tb->head + TB_CAPACITY - tb->count) % TB_CAPACITY);
    return &tb->samples[(start + idx) % TB_CAPACITY];
}

static inline void tb_clear(TelemetryBuffer *tb) {
    tb->head = 0;
    tb->count = 0;
    tb->crc = tb_compute_crc(tb);
}

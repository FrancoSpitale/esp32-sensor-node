// Low-power ESP32 environmental sensor node
//
// Duty cycle: wake on RTC timer -> one forced-mode BME280 reading -> store in
// RTC-RAM ring buffer -> back to deep sleep. Wi-Fi turns on only once every
// BATCH_SIZE samples to POST the whole batch, because radio time dominates
// the energy budget. State survives sleep in RTC slow memory, guarded by a
// CRC so a brownout can't feed garbage upstream.

#include <Arduino.h>
#include <Wire.h>
#include "config.h"
#include "bme280.h"
#include "telemetry_buffer.h"
#include "uplink.h"

RTC_DATA_ATTR static TelemetryBuffer g_buf;
RTC_DATA_ATTR static uint32_t g_boot_count;
RTC_DATA_ATTR static uint32_t g_uptime_s;       // accumulated across sleeps
RTC_DATA_ATTR static uint32_t g_upload_backoff; // extra batches to skip after failures
RTC_DATA_ATTR static uint32_t g_upload_fails;

static void goToSleep() {
    esp_sleep_enable_timer_wakeup((uint64_t)SAMPLE_INTERVAL_S * 1000000ULL);
    g_uptime_s += SAMPLE_INTERVAL_S;
    esp_deep_sleep_start();
}

void setup() {
    Serial.begin(115200);
    g_boot_count++;

    if (!tb_validate(&g_buf)) {
        // First boot or corrupted RTC RAM — start clean.
        Serial.println("[buf] reset (cold boot or CRC mismatch)");
        g_boot_count = 1;
        g_uptime_s = 0;
        g_upload_backoff = 0;
        g_upload_fails = 0;
    }

    Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN);

    Bme280 sensor;
    if (sensor.begin(BME280_ADDR)) {
        Bme280Reading r;
        if (sensor.read(r)) {
            Sample s = { g_uptime_s, r.temp_centi_c, r.press_pa, r.hum_milli_pct };
            tb_push(&g_buf, &s);
            Serial.printf("[sample] #%u T=%.2fC P=%luPa RH=%.3f%%\n",
                          g_buf.count, r.temp_centi_c / 100.0,
                          (unsigned long)r.press_pa, r.hum_milli_pct / 1000.0);
        } else {
            Serial.println("[sensor] read failed");
        }
    } else {
        Serial.println("[sensor] BME280 not found");
    }

    // Upload when the batch is full. On failure, exponential backoff (skip
    // 1, then 2, then 4 batches, capped) so a dead server doesn't drain the
    // battery with a 15 s Wi-Fi timeout every wake. Data is safe: the ring
    // buffer keeps the freshest TB_CAPACITY samples regardless.
    if (g_buf.count >= BATCH_SIZE) {
        if (g_upload_backoff > 0) {
            g_upload_backoff--;
            Serial.printf("[uplink] backing off, %lu batches left\n",
                          (unsigned long)g_upload_backoff);
        } else if (uplink_send(&g_buf, g_boot_count)) {
            Serial.printf("[uplink] sent %u samples\n", g_buf.count);
            tb_clear(&g_buf);
            g_upload_fails = 0;
        } else {
            g_upload_fails++;
            g_upload_backoff = g_upload_fails > 3 ? 4 : (1u << (g_upload_fails - 1));
            Serial.printf("[uplink] failed (%lu), backoff %lu batches\n",
                          (unsigned long)g_upload_fails, (unsigned long)g_upload_backoff);
        }
    }

    Serial.flush();
    goToSleep();
}

void loop() {
    // never reached — the node deep-sleeps at the end of setup()
}

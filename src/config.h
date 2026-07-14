#pragma once

// ---- Wi-Fi / uplink -------------------------------------------------------
// Replace before flashing. Credentials never belong in a public repo:
// keep your real values in a local copy or inject via build_flags.
#define WIFI_SSID       "changeme"
#define WIFI_PASSWORD   "changeme"
#define UPLINK_HOST     "example.com"
#define UPLINK_PORT     80
#define UPLINK_PATH     "/api/telemetry"
#define DEVICE_ID       "node-01"

// ---- Duty cycle -----------------------------------------------------------
// Sample every 5 minutes; connect to Wi-Fi only once per BATCH_SIZE samples.
// Radio time dominates the energy budget, so batching 12 samples cuts the
// average current draw by roughly an order of magnitude vs. upload-per-sample.
#define SAMPLE_INTERVAL_S   300
#define BATCH_SIZE          12

// ---- Timeouts -------------------------------------------------------------
#define WIFI_TIMEOUT_MS     15000
#define HTTP_TIMEOUT_MS     10000

// ---- Hardware -------------------------------------------------------------
#define I2C_SDA_PIN     21
#define I2C_SCL_PIN     22
#define BME280_ADDR     0x76

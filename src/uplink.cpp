#include "uplink.h"
#include "config.h"
#include <WiFi.h>
#include <HTTPClient.h>
#include <stdio.h>

// One sample serializes to ~90 bytes; TB_CAPACITY=16 fits comfortably.
static char body[2048];

static size_t buildJson(const TelemetryBuffer *tb, uint32_t boot_count) {
    size_t n = 0;
    n += snprintf(body + n, sizeof(body) - n,
                  "{\"device\":\"%s\",\"boot\":%lu,\"samples\":[",
                  DEVICE_ID, (unsigned long)boot_count);
    for (uint16_t i = 0; i < tb->count && n < sizeof(body) - 128; i++) {
        const Sample *s = tb_get(tb, i);
        n += snprintf(body + n, sizeof(body) - n,
                      "%s{\"t\":%lu,\"temp_c\":%ld.%02ld,\"press_pa\":%lu,\"rh\":%lu.%03lu}",
                      i ? "," : "",
                      (unsigned long)s->timestamp_s,
                      (long)(s->temp_centi_c / 100), (long)labs(s->temp_centi_c % 100),
                      (unsigned long)s->press_pa,
                      (unsigned long)(s->hum_milli_pct / 1000),
                      (unsigned long)(s->hum_milli_pct % 1000));
    }
    n += snprintf(body + n, sizeof(body) - n, "]}");
    return n;
}

bool uplink_send(const TelemetryBuffer *tb, uint32_t boot_count) {
    size_t len = buildJson(tb, boot_count);

    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

    uint32_t start = millis();
    while (WiFi.status() != WL_CONNECTED) {
        if (millis() - start > WIFI_TIMEOUT_MS) {
            WiFi.mode(WIFI_OFF);
            return false;
        }
        delay(100);
    }

    HTTPClient http;
    http.setTimeout(HTTP_TIMEOUT_MS);
    bool ok = false;
    if (http.begin(UPLINK_HOST, UPLINK_PORT, UPLINK_PATH)) {
        http.addHeader("Content-Type", "application/json");
        int code = http.POST((uint8_t *)body, len);
        ok = code >= 200 && code < 300;
        http.end();
    }

    // Radio off before returning: every ms of Wi-Fi is ~100 mA.
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    return ok;
}

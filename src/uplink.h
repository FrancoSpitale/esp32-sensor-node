#pragma once
#include "telemetry_buffer.h"

// Connects to Wi-Fi, POSTs the whole buffer as one JSON document, disconnects.
// Returns true only on HTTP 2xx — caller decides whether to clear the buffer.
bool uplink_send(const TelemetryBuffer *tb, uint32_t boot_count);

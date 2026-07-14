// Host-native unit tests for the RTC-RAM telemetry ring buffer.
// Run with: pio test -e native
#include <unity.h>
#include "../../src/telemetry_buffer.h"

static TelemetryBuffer tb;

static Sample mk(uint32_t t) {
    Sample s = { t, (int32_t)(2000 + t), 101325, 50000 };
    return s;
}

void setUp() { tb_reset(&tb); }
void tearDown() {}

void test_fresh_buffer_is_valid_and_empty() {
    TEST_ASSERT_TRUE(tb_validate(&tb));
    TEST_ASSERT_EQUAL_UINT16(0, tb.count);
}

void test_garbage_is_detected_and_reset() {
    memset(&tb, 0xA5, sizeof(tb));
    TEST_ASSERT_FALSE(tb_validate(&tb));
    TEST_ASSERT_EQUAL_UINT16(0, tb.count);
    TEST_ASSERT_TRUE(tb_validate(&tb));  // valid after self-reset
}

void test_corrupted_payload_fails_crc() {
    tb_push(&tb, &mk(1));
    tb.samples[0].press_pa ^= 0xFF;  // bit-flip without updating CRC
    TEST_ASSERT_FALSE(tb_validate(&tb));
}

void test_push_and_read_back_in_order() {
    for (uint32_t i = 0; i < 5; i++) tb_push(&tb, &mk(i));
    TEST_ASSERT_EQUAL_UINT16(5, tb.count);
    for (uint16_t i = 0; i < 5; i++)
        TEST_ASSERT_EQUAL_UINT32(i, tb_get(&tb, i)->timestamp_s);
}

void test_overflow_keeps_newest() {
    for (uint32_t i = 0; i < TB_CAPACITY + 3; i++) tb_push(&tb, &mk(i));
    TEST_ASSERT_EQUAL_UINT16(TB_CAPACITY, tb.count);
    // Oldest surviving sample should be #3
    TEST_ASSERT_EQUAL_UINT32(3, tb_get(&tb, 0)->timestamp_s);
    TEST_ASSERT_EQUAL_UINT32(TB_CAPACITY + 2, tb_get(&tb, tb.count - 1)->timestamp_s);
}

void test_clear_preserves_validity() {
    for (uint32_t i = 0; i < 4; i++) tb_push(&tb, &mk(i));
    tb_clear(&tb);
    TEST_ASSERT_EQUAL_UINT16(0, tb.count);
    TEST_ASSERT_TRUE(tb_validate(&tb));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_fresh_buffer_is_valid_and_empty);
    RUN_TEST(test_garbage_is_detected_and_reset);
    RUN_TEST(test_corrupted_payload_fails_crc);
    RUN_TEST(test_push_and_read_back_in_order);
    RUN_TEST(test_overflow_keeps_newest);
    RUN_TEST(test_clear_preserves_validity);
    return UNITY_END();
}

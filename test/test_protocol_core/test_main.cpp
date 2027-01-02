#include <unity.h>

#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>

#include "ProtocolCore.h"

void setUp() {}
void tearDown() {}

namespace {

void test_semver_parsing_valid_and_invalid() {
    uint32_t parts[3] = {};
    TEST_ASSERT_TRUE(proto_parse_semver("0.7.9", parts));
    TEST_ASSERT_EQUAL_UINT32(0, parts[0]);
    TEST_ASSERT_EQUAL_UINT32(7, parts[1]);
    TEST_ASSERT_EQUAL_UINT32(9, parts[2]);

    TEST_ASSERT_TRUE(proto_parse_semver("  v1.23.456", parts));
    TEST_ASSERT_EQUAL_UINT32(1, parts[0]);
    TEST_ASSERT_EQUAL_UINT32(23, parts[1]);
    TEST_ASSERT_EQUAL_UINT32(456, parts[2]);

    TEST_ASSERT_TRUE(proto_parse_semver("\tV65535.0.1", parts));
    TEST_ASSERT_EQUAL_UINT32(65535, parts[0]);

    TEST_ASSERT_FALSE(proto_parse_semver(nullptr, parts));
    TEST_ASSERT_FALSE(proto_parse_semver("1.2.3", nullptr));
    TEST_ASSERT_FALSE(proto_parse_semver("", parts));
    TEST_ASSERT_FALSE(proto_parse_semver("1.2", parts));
    TEST_ASSERT_FALSE(proto_parse_semver("1.2.3.4", parts));
    TEST_ASSERT_FALSE(proto_parse_semver("1.2.3-rc1", parts));
    TEST_ASSERT_FALSE(proto_parse_semver("65536.0.0", parts));
    TEST_ASSERT_FALSE(proto_parse_semver("vv1.0.0", parts));
    TEST_ASSERT_FALSE(proto_parse_semver("1.-2.3", parts));
    TEST_ASSERT_FALSE(proto_parse_semver("1.2.3 ", parts));
}

void test_semver_comparisons() {
    TEST_ASSERT_TRUE(proto_same_semver("0.7.9", "v0.7.9"));
    TEST_ASSERT_FALSE(proto_same_semver("0.7.9", "0.7.10"));
    TEST_ASSERT_FALSE(proto_same_semver("bad", "bad"));

    TEST_ASSERT_TRUE(proto_is_newer_semver("0.8.0", "0.7.9"));
    TEST_ASSERT_TRUE(proto_is_newer_semver("0.7.10", "0.7.9"));
    TEST_ASSERT_TRUE(proto_is_newer_semver("1.0.0", "0.99.99"));
    TEST_ASSERT_FALSE(proto_is_newer_semver("0.7.9", "0.7.9"));
    TEST_ASSERT_FALSE(proto_is_newer_semver("0.7.8", "0.7.9"));
    TEST_ASSERT_FALSE(proto_is_newer_semver("bad", "0.7.9"));
}

void test_extract_sha256_valid_formats_and_case_normalization() {
    const char* manifest =
        "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef  version.txt\n"
        "ABCDEF0123456789abcdef0123456789ABCDEF0123456789abcdef0123456789 *./hydracup-esp32dev-littlefs.bin\r\n"
        "fedcba9876543210fedcba9876543210fedcba9876543210fedcba9876543210\thydracup-esp32dev-firmware.bin  \n";

    char sha[65] = {};
    TEST_ASSERT_TRUE(proto_extract_sha256(manifest, "hydracup-esp32dev-littlefs.bin", sha));
    TEST_ASSERT_EQUAL_STRING(
        "abcdef0123456789abcdef0123456789abcdef0123456789abcdef0123456789", sha);

    TEST_ASSERT_TRUE(proto_extract_sha256(manifest, "hydracup-esp32dev-firmware.bin", sha));
    TEST_ASSERT_EQUAL_STRING(
        "fedcba9876543210fedcba9876543210fedcba9876543210fedcba9876543210", sha);

    TEST_ASSERT_FALSE(proto_extract_sha256(manifest, "nonexistent.bin", sha));
}

void test_extract_sha256_rejects_malformed_and_underflow_inputs() {
    char sha[65] = {};
    // Regression: 64 hex + '*' + trailing spaces used to advance pointer past lineEnd.
    const char* starOnly =
        "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef*   \n";
    TEST_ASSERT_FALSE(proto_extract_sha256(starOnly, "a", sha));
    TEST_ASSERT_FALSE(proto_extract_sha256(starOnly, "", sha));

    // Missing whitespace separator between digest and filename must be rejected.
    const char* noSep =
        "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdefa\n";
    TEST_ASSERT_FALSE(proto_extract_sha256(noSep, "a", sha));

    // Non-hex characters in digest must be rejected.
    const char* nonHex =
        "zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz  version.txt\n";
    TEST_ASSERT_FALSE(proto_extract_sha256(nonHex, "version.txt", sha));

    // Short line and null pointers.
    TEST_ASSERT_FALSE(proto_extract_sha256("short", "short", sha));
    TEST_ASSERT_FALSE(proto_extract_sha256(nullptr, "version.txt", sha));
    TEST_ASSERT_FALSE(proto_extract_sha256(noSep, nullptr, sha));
    TEST_ASSERT_FALSE(proto_extract_sha256(noSep, "a", nullptr));
}

void test_iso_date_and_leap_year_validation() {
    TEST_ASSERT_TRUE(proto_is_valid_iso_date("2024-02-29"));
    TEST_ASSERT_TRUE(proto_is_valid_iso_date("2026-12-31"));
    TEST_ASSERT_TRUE(proto_is_valid_iso_date("2400-02-29"));

    TEST_ASSERT_FALSE(proto_is_valid_iso_date(nullptr));
    TEST_ASSERT_FALSE(proto_is_valid_iso_date(""));
    TEST_ASSERT_FALSE(proto_is_valid_iso_date("2020-12-31"));
    TEST_ASSERT_FALSE(proto_is_valid_iso_date("2025-02-29"));
    TEST_ASSERT_FALSE(proto_is_valid_iso_date("2100-02-29"));
    TEST_ASSERT_FALSE(proto_is_valid_iso_date("2026-00-10"));
    TEST_ASSERT_FALSE(proto_is_valid_iso_date("2026-13-10"));
    TEST_ASSERT_FALSE(proto_is_valid_iso_date("2026-04-31"));
    TEST_ASSERT_FALSE(proto_is_valid_iso_date("2026/04/10"));
}

void test_history_timestamp_validation_and_offset_bounds() {
    TEST_ASSERT_TRUE(proto_is_valid_history_timestamp(
        "2024-02-29T23:59:59+08:00", "2024-02", "2024-03-01"));
    TEST_ASSERT_TRUE(proto_is_valid_history_timestamp(
        "2026-07-12T00:00:00+14:00", "2026-07", "2026-07-13"));
    TEST_ASSERT_TRUE(proto_is_valid_history_timestamp(
        "2026-07-12T12:30:00-12:00", "2026-07", "2026-07-13"));

    // Reject same-day or future relative to `today`.
    TEST_ASSERT_FALSE(proto_is_valid_history_timestamp(
        "2026-07-13T08:00:00+08:00", "2026-07", "2026-07-13"));
    // Reject mismatched month.
    TEST_ASSERT_FALSE(proto_is_valid_history_timestamp(
        "2026-06-30T08:00:00+08:00", "2026-07", "2026-07-13"));
    // Reject invalid leap day and out-of-range offsets.
    TEST_ASSERT_FALSE(proto_is_valid_history_timestamp(
        "2025-02-29T10:00:00+08:00", "2025-02", "2025-03-01"));
    TEST_ASSERT_FALSE(proto_is_valid_history_timestamp(
        "2026-07-12T10:00:00+14:30", "2026-07", "2026-07-13"));
    TEST_ASSERT_FALSE(proto_is_valid_history_timestamp(
        "2026-07-12T10:00:00-12:01", "2026-07", "2026-07-13"));
    TEST_ASSERT_FALSE(proto_is_valid_history_timestamp(
        "2026-07-12T24:00:00+08:00", "2026-07", "2026-07-13"));
    TEST_ASSERT_FALSE(proto_is_valid_history_timestamp(
        "2026-07-12T10:00:00+08:00", "2026-07", "not-a-date"));
}

void test_daily_rollover_handles_forward_duplicate_and_clock_rollback() {
    TEST_ASSERT_EQUAL_INT(
        static_cast<int>(DailyRolloverAction::INIT_ACTIVE_DATE),
        static_cast<int>(proto_evaluate_daily_rollover("", "2026-07-13", "")));

    TEST_ASSERT_EQUAL_INT(
        static_cast<int>(DailyRolloverAction::NONE),
        static_cast<int>(proto_evaluate_daily_rollover("2026-07-13", "2026-07-13", "")));

    // Normal midnight rollover.
    TEST_ASSERT_EQUAL_INT(
        static_cast<int>(DailyRolloverAction::SETTLE_AND_ADVANCE),
        static_cast<int>(proto_evaluate_daily_rollover("2026-07-13", "2026-07-14", "2026-07-13")));

    // Already settled for today -> advance active date without duplicate settlement.
    TEST_ASSERT_EQUAL_INT(
        static_cast<int>(DailyRolloverAction::ADVANCE_WITHOUT_SETTLE),
        static_cast<int>(proto_evaluate_daily_rollover("2026-07-13", "2026-07-14", "2026-07-14")));

    // Clock rollback / westward timezone shift -> re-anchor without bogus settlement.
    TEST_ASSERT_EQUAL_INT(
        static_cast<int>(DailyRolloverAction::REANCHOR_ON_CLOCK_ROLLBACK),
        static_cast<int>(proto_evaluate_daily_rollover("2026-07-15", "2026-07-13", "2026-07-14")));

    // After re-anchoring to 2026-07-13, midnight to 2026-07-14 works again (or advances if already settled).
    TEST_ASSERT_EQUAL_INT(
        static_cast<int>(DailyRolloverAction::SETTLE_AND_ADVANCE),
        static_cast<int>(proto_evaluate_daily_rollover("2026-07-13", "2026-07-14", "2026-07-12")));

    // Invalid date string is ignored safely.
    TEST_ASSERT_EQUAL_INT(
        static_cast<int>(DailyRolloverAction::NONE),
        static_cast<int>(proto_evaluate_daily_rollover("2026-07-13", "unsynced", "")));
}

void test_safe_double_to_u32_guards_negative_nan_inf_and_overflow() {
    uint32_t out = 99;
    TEST_ASSERT_TRUE(proto_safe_double_to_u32(0.0, out));
    TEST_ASSERT_EQUAL_UINT32(0, out);

    TEST_ASSERT_TRUE(proto_safe_double_to_u32(4294967295.0, out));
    TEST_ASSERT_EQUAL_UINT32(4294967295u, out);

    TEST_ASSERT_FALSE(proto_safe_double_to_u32(-1.0, out));
    TEST_ASSERT_FALSE(proto_safe_double_to_u32(4294967296.0, out));
    TEST_ASSERT_FALSE(proto_safe_double_to_u32(std::numeric_limits<double>::quiet_NaN(), out));
    TEST_ASSERT_FALSE(proto_safe_double_to_u32(std::numeric_limits<double>::infinity(), out));
    TEST_ASSERT_FALSE(proto_safe_double_to_u32(-std::numeric_limits<double>::infinity(), out));
}

}  // namespace

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_semver_parsing_valid_and_invalid);
    RUN_TEST(test_semver_comparisons);
    RUN_TEST(test_extract_sha256_valid_formats_and_case_normalization);
    RUN_TEST(test_extract_sha256_rejects_malformed_and_underflow_inputs);
    RUN_TEST(test_iso_date_and_leap_year_validation);
    RUN_TEST(test_history_timestamp_validation_and_offset_bounds);
    RUN_TEST(test_daily_rollover_handles_forward_duplicate_and_clock_rollback);
    RUN_TEST(test_safe_double_to_u32_guards_negative_nan_inf_and_overflow);
    return UNITY_END();
}

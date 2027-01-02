#include <unity.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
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


void test_extract_sha256_preserves_output_on_partial_failure() {
    char sha[65] = {};
    std::memset(sha, 'a', 64);
    sha[64] = '\0';
    // First 32 chars valid hex, 33rd char invalid 'g' -> must fail and leave `sha` untouched.
    const char* badDigest =
        "0123456789abcdef0123456789abcdefg123456789abcdef0123456789abcdef  firmware.bin\n";
    TEST_ASSERT_FALSE(proto_extract_sha256(badDigest, "firmware.bin", sha));
    TEST_ASSERT_EQUAL_STRING(
        "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", sha);
}

void test_rollover_leap_year_month_end_and_corrupted_active_date() {
    // Leap year Feb 28 -> Feb 29 -> Mar 1.
    TEST_ASSERT_EQUAL_INT(
        static_cast<int>(DailyRolloverAction::SETTLE_AND_ADVANCE),
        static_cast<int>(proto_evaluate_daily_rollover("2024-02-28", "2024-02-29", "2024-02-28")));
    TEST_ASSERT_EQUAL_INT(
        static_cast<int>(DailyRolloverAction::SETTLE_AND_ADVANCE),
        static_cast<int>(proto_evaluate_daily_rollover("2024-02-29", "2024-03-01", "2024-02-29")));

    // Non-leap year Feb 28 -> Mar 1, and invalid Feb 29 rejected.
    TEST_ASSERT_EQUAL_INT(
        static_cast<int>(DailyRolloverAction::NONE),
        static_cast<int>(proto_evaluate_daily_rollover("2025-02-28", "2025-02-29", "")));
    TEST_ASSERT_EQUAL_INT(
        static_cast<int>(DailyRolloverAction::SETTLE_AND_ADVANCE),
        static_cast<int>(proto_evaluate_daily_rollover("2025-02-28", "2025-03-01", "2025-02-28")));

    // Year rollover Dec 31 -> Jan 1.
    TEST_ASSERT_EQUAL_INT(
        static_cast<int>(DailyRolloverAction::SETTLE_AND_ADVANCE),
        static_cast<int>(proto_evaluate_daily_rollover("2026-12-31", "2027-01-01", "2026-12-31")));

    // Corrupted activeDate re-anchors cleanly instead of false rollover/rollback.
    TEST_ASSERT_EQUAL_INT(
        static_cast<int>(DailyRolloverAction::INIT_ACTIVE_DATE),
        static_cast<int>(proto_evaluate_daily_rollover("9999-99-99", "2027-01-02", "")));
    TEST_ASSERT_EQUAL_INT(
        static_cast<int>(DailyRolloverAction::INIT_ACTIVE_DATE),
        static_cast<int>(proto_evaluate_daily_rollover("corrupt", "2027-01-02", "")));
}

void test_safe_double_to_u64_guards_boundaries_and_non_finite() {
    uint64_t out = 77;
    TEST_ASSERT_TRUE(proto_safe_double_to_u64(0.0, out));
    TEST_ASSERT_EQUAL_UINT32(0u, static_cast<uint32_t>(out));

    TEST_ASSERT_TRUE(proto_safe_double_to_u64(9007199254740992.0, out));
    TEST_ASSERT_TRUE(out == 9007199254740992ULL);

    // 2^64 and fractional values must be rejected (leaving `out` unchanged).
    out = 77;
    TEST_ASSERT_FALSE(proto_safe_double_to_u64(18446744073709551616.0, out));
    TEST_ASSERT_FALSE(proto_safe_double_to_u64(1.9, out));
    TEST_ASSERT_FALSE(proto_safe_double_to_u64(0.5, out));
    TEST_ASSERT_FALSE(proto_safe_double_to_u64(-0.1, out));
    TEST_ASSERT_FALSE(proto_safe_double_to_u64(-1.0, out));
    TEST_ASSERT_FALSE(proto_safe_double_to_u64(std::numeric_limits<double>::quiet_NaN(), out));
    TEST_ASSERT_FALSE(proto_safe_double_to_u64(std::numeric_limits<double>::infinity(), out));
    TEST_ASSERT_FALSE(proto_safe_double_to_u64(-std::numeric_limits<double>::infinity(), out));
    TEST_ASSERT_TRUE(out == 77ULL);
}

void test_json_string_escaping_and_truncation_safety() {
    char buf[64] = {};
    size_t written = 0;

    TEST_ASSERT_TRUE(proto_escape_json_string("plain_text-123", buf, sizeof(buf), &written));
    TEST_ASSERT_EQUAL_STRING("plain_text-123", buf);
    TEST_ASSERT_EQUAL_UINT32(14u, static_cast<uint32_t>(written));

    TEST_ASSERT_TRUE(proto_escape_json_string("a\"b\\c\nd\te\rf\x01", buf, sizeof(buf), &written));
    TEST_ASSERT_EQUAL_STRING("a\\\"b\\\\c\\nd\\te\\rf\\u0001", buf);

    // Null input produces empty string.
    TEST_ASSERT_TRUE(proto_escape_json_string(nullptr, buf, sizeof(buf), &written));
    TEST_ASSERT_EQUAL_STRING("", buf);
    TEST_ASSERT_EQUAL_UINT32(0u, static_cast<uint32_t>(written));

    // Tight buffer truncation must fail and leave NUL-terminated empty string.
    char tiny[5] = {'x', 'x', 'x', 'x', 'x'};
    TEST_ASSERT_FALSE(proto_escape_json_string("12345", tiny, sizeof(tiny), &written));
    TEST_ASSERT_EQUAL_STRING("", tiny);
    TEST_ASSERT_EQUAL_UINT32(0u, static_cast<uint32_t>(written));

    TEST_ASSERT_FALSE(proto_escape_json_string("abc", nullptr, 10));
    TEST_ASSERT_FALSE(proto_escape_json_string("abc", tiny, 0));
}

void test_format_drink_log_line_sanitizes_floats_escapes_ts_and_guards_buffer() {
    char line[192] = {};
    TEST_ASSERT_TRUE(proto_format_drink_log_line("2027-01-02T09:15:00+08:00", 125.4f, 625.2f,
                                                 line, sizeof(line)));
    TEST_ASSERT_EQUAL_STRING("{\"ts\":\"2027-01-02T09:15:00+08:00\",\"ml\":125,\"total\":625}\n",
                             line);

    // Non-finite and negative values must be clamped to 0, and quotes/newlines escaped.
    TEST_ASSERT_TRUE(proto_format_drink_log_line("bad\"ts\ninject",
                                                 std::numeric_limits<float>::quiet_NaN(),
                                                 -std::numeric_limits<float>::infinity(),
                                                 line, sizeof(line)));
    TEST_ASSERT_EQUAL_STRING("{\"ts\":\"bad\\\"ts\\ninject\",\"ml\":0,\"total\":0}\n",
                             line);

    // Too-small buffer must fail cleanly.
    char small[16] = {};
    TEST_ASSERT_FALSE(proto_format_drink_log_line("2027-01-02T09:15:00+08:00", 50.0f, 50.0f,
                                                  small, sizeof(small)));
    TEST_ASSERT_EQUAL_STRING("", small);
}

void test_format_widget_json_sanitizes_and_escapes_payload() {
    ProtoWidgetPayload payload;
    payload.todayTotalMl = 850.5f;
    payload.dailyGoalMl = 2000;
    payload.drinkCountToday = 4;
    payload.lastDrinkMl = 180.0f;
    payload.lastDrinkAt = "2027-01-02T10:00:00+08:00";
    payload.reminderState = "counting";
    payload.nextReminderSec = 1234;
    payload.cupStateName = "stable";

    char out[512] = {};
    TEST_ASSERT_TRUE(proto_format_widget_json(payload, out, sizeof(out)));
    const char* expectedWidget =
        "{\"ok\":true,\"today_total_ml\":850.5,\"daily_goal_ml\":2000,"
        "\"drink_count_today\":4,\"last_drink_ml\":180,"
        "\"last_drink_at\":\"2027-01-02T10:00:00+08:00\","
        "\"reminder_state\":\"counting\",\"next_reminder_sec\":1234,"
        "\"cup_state_name\":\"stable\"}";
    TEST_ASSERT_TRUE(std::strcmp(expectedWidget, out) == 0);

    // Poisoned floats and JSON injection attempts in strings must be sanitized/escaped.
    ProtoWidgetPayload poisoned;
    poisoned.todayTotalMl = std::numeric_limits<float>::quiet_NaN();
    poisoned.lastDrinkMl = std::numeric_limits<float>::infinity();
    poisoned.lastDrinkAt = "x\",\"injected\":true,\"y\":\"";
    poisoned.reminderState = "alert\nline";
    poisoned.cupStateName = nullptr;
    TEST_ASSERT_TRUE(proto_format_widget_json(poisoned, out, sizeof(out)));
    TEST_ASSERT_TRUE(std::strstr(out, "\"today_total_ml\":0,") != nullptr);
    TEST_ASSERT_TRUE(std::strstr(out, "\"last_drink_ml\":0,") != nullptr);
    TEST_ASSERT_TRUE(std::strstr(out, "x\\\",\\\"injected\\\":true") != nullptr);
    TEST_ASSERT_TRUE(std::strstr(out, "\"reminder_state\":\"alert\\nline\"") != nullptr);
    TEST_ASSERT_TRUE(std::strstr(out, "\"cup_state_name\":\"unknown\"") != nullptr);

    // Undersized output buffer fails cleanly.
    char tiny[32] = {};
    TEST_ASSERT_FALSE(proto_format_widget_json(payload, tiny, sizeof(tiny)));
    TEST_ASSERT_EQUAL_STRING("", tiny);
}

void test_tz_formatters_clamp_and_prevent_signed_overflow() {
    char tz[32] = {};
    char iso[16] = {};

    TEST_ASSERT_TRUE(proto_format_posix_tz(8 * 3600, 0, tz, sizeof(tz)));
    TEST_ASSERT_EQUAL_STRING("UTC-08:00", tz);
    TEST_ASSERT_TRUE(proto_format_iso_tz_offset(8 * 3600, 0, iso, sizeof(iso)));
    TEST_ASSERT_EQUAL_STRING("+08:00", iso);

    TEST_ASSERT_TRUE(proto_format_posix_tz(-5 * 3600, 3600, tz, sizeof(tz)));
    TEST_ASSERT_EQUAL_STRING("UTC+04:00", tz);
    TEST_ASSERT_TRUE(proto_format_iso_tz_offset(-5 * 3600, 3600, iso, sizeof(iso)));
    TEST_ASSERT_EQUAL_STRING("-04:00", iso);

    // Half-hour offset (UTC+05:30).
    TEST_ASSERT_TRUE(proto_format_posix_tz(5 * 3600 + 1800, 0, tz, sizeof(tz)));
    TEST_ASSERT_EQUAL_STRING("UTC-05:30", tz);
    TEST_ASSERT_TRUE(proto_format_iso_tz_offset(5 * 3600 + 1800, 0, iso, sizeof(iso)));
    TEST_ASSERT_EQUAL_STRING("+05:30", iso);

    // Extreme signed int inputs must not trigger UB and must clamp to [-12:00, +14:00].
    TEST_ASSERT_TRUE(proto_format_posix_tz(std::numeric_limits<int>::max(),
                                           std::numeric_limits<int>::max(), tz, sizeof(tz)));
    TEST_ASSERT_EQUAL_STRING("UTC-14:00", tz);
    TEST_ASSERT_TRUE(proto_format_iso_tz_offset(std::numeric_limits<int>::min(),
                                                std::numeric_limits<int>::min(), iso, sizeof(iso)));
    TEST_ASSERT_EQUAL_STRING("-12:00", iso);

    // Buffer too small.
    char tiny[4] = {};
    TEST_ASSERT_FALSE(proto_format_posix_tz(0, 0, tiny, sizeof(tiny)));
    TEST_ASSERT_FALSE(proto_format_iso_tz_offset(0, 0, tiny, sizeof(tiny)));
}

void test_read_bounded_jsonl_line_boundaries_and_nul_handling() {
    std::FILE* file = std::tmpfile();
    TEST_ASSERT_TRUE(file != nullptr);

    auto writeStr = [&](const std::string& data) {
        TEST_ASSERT_EQUAL_UINT32(static_cast<uint32_t>(data.size()),
                                 static_cast<uint32_t>(std::fwrite(data.data(), 1, data.size(), file)));
    };
    const std::string sentinel = "{\"ok\":1}";

    writeStr(std::string(253, 'a') + "\r\n" + sentinel + "\n");
    writeStr(std::string(254, 'b') + "\n" + sentinel + "\n");
    writeStr(std::string(254, 'c') + "\r\n" + sentinel + "\n");
    writeStr(std::string(255, 'd') + "\n" + sentinel + "\n");
    writeStr(std::string(255, 'e') + "\r\n" + sentinel + "\n");
    writeStr(std::string(255, 'f') + "\rx\n" + sentinel + "\n");
    writeStr(std::string(512, 'g') + "\n" + sentinel + "\n");
    writeStr(std::string("{\"ok\":2}") + '\0' + "garbage\n" + sentinel + "\n");
    writeStr(std::string(1, '\0') + "\n" + sentinel + "\n");
    writeStr(std::string(255, 'h') + '\0' + "tail\n" + sentinel + "\n");
    writeStr("\r\n" + sentinel + "\n");
    writeStr(sentinel);  // EOF without newline

    std::rewind(file);
    char buf[256] = {};
    size_t len = 0;

    auto expectSentinel = [&]() {
        TEST_ASSERT_EQUAL_INT(static_cast<int>(ProtoLineReadStatus::OK),
                              static_cast<int>(proto_read_bounded_jsonl_line(file, buf, sizeof(buf), &len)));
        TEST_ASSERT_EQUAL_UINT32(static_cast<uint32_t>(sentinel.size()), static_cast<uint32_t>(len));
        TEST_ASSERT_EQUAL_STRING(sentinel.c_str(), buf);
    };

    TEST_ASSERT_EQUAL_INT(static_cast<int>(ProtoLineReadStatus::OK),
                          static_cast<int>(proto_read_bounded_jsonl_line(file, buf, sizeof(buf), &len)));
    TEST_ASSERT_EQUAL_UINT32(253u, static_cast<uint32_t>(len));
    expectSentinel();

    TEST_ASSERT_EQUAL_INT(static_cast<int>(ProtoLineReadStatus::OK),
                          static_cast<int>(proto_read_bounded_jsonl_line(file, buf, sizeof(buf), &len)));
    TEST_ASSERT_EQUAL_UINT32(254u, static_cast<uint32_t>(len));
    expectSentinel();

    TEST_ASSERT_EQUAL_INT(static_cast<int>(ProtoLineReadStatus::OK),
                          static_cast<int>(proto_read_bounded_jsonl_line(file, buf, sizeof(buf), &len)));
    TEST_ASSERT_EQUAL_UINT32(254u, static_cast<uint32_t>(len));
    expectSentinel();

    TEST_ASSERT_EQUAL_INT(static_cast<int>(ProtoLineReadStatus::OK),
                          static_cast<int>(proto_read_bounded_jsonl_line(file, buf, sizeof(buf), &len)));
    TEST_ASSERT_EQUAL_UINT32(255u, static_cast<uint32_t>(len));
    expectSentinel();

    TEST_ASSERT_EQUAL_INT(static_cast<int>(ProtoLineReadStatus::OK),
                          static_cast<int>(proto_read_bounded_jsonl_line(file, buf, sizeof(buf), &len)));
    TEST_ASSERT_EQUAL_UINT32(255u, static_cast<uint32_t>(len));
    expectSentinel();

    TEST_ASSERT_EQUAL_INT(static_cast<int>(ProtoLineReadStatus::OVERFLOW_LINE),
                          static_cast<int>(proto_read_bounded_jsonl_line(file, buf, sizeof(buf), &len)));
    TEST_ASSERT_EQUAL_UINT32(0u, static_cast<uint32_t>(len));
    TEST_ASSERT_TRUE(buf[0] == '\0');
    expectSentinel();

    TEST_ASSERT_EQUAL_INT(static_cast<int>(ProtoLineReadStatus::OVERFLOW_LINE),
                          static_cast<int>(proto_read_bounded_jsonl_line(file, buf, sizeof(buf), &len)));
    expectSentinel();

    TEST_ASSERT_EQUAL_INT(static_cast<int>(ProtoLineReadStatus::CONTAINS_NUL),
                          static_cast<int>(proto_read_bounded_jsonl_line(file, buf, sizeof(buf), &len)));
    TEST_ASSERT_EQUAL_UINT32(0u, static_cast<uint32_t>(len));
    TEST_ASSERT_TRUE(buf[0] == '\0');
    expectSentinel();

    TEST_ASSERT_EQUAL_INT(static_cast<int>(ProtoLineReadStatus::CONTAINS_NUL),
                          static_cast<int>(proto_read_bounded_jsonl_line(file, buf, sizeof(buf), &len)));
    expectSentinel();

    TEST_ASSERT_EQUAL_INT(static_cast<int>(ProtoLineReadStatus::CONTAINS_NUL),
                          static_cast<int>(proto_read_bounded_jsonl_line(file, buf, sizeof(buf), &len)));
    expectSentinel();

    TEST_ASSERT_EQUAL_INT(static_cast<int>(ProtoLineReadStatus::OK),
                          static_cast<int>(proto_read_bounded_jsonl_line(file, buf, sizeof(buf), &len)));
    TEST_ASSERT_EQUAL_UINT32(0u, static_cast<uint32_t>(len));
    expectSentinel();

    expectSentinel();
    TEST_ASSERT_EQUAL_INT(static_cast<int>(ProtoLineReadStatus::END_OF_FILE),
                          static_cast<int>(proto_read_bounded_jsonl_line(file, buf, sizeof(buf), &len)));
    std::fclose(file);

    // Overflow at EOF without trailing newline.
    std::FILE* overflowEof = std::tmpfile();
    TEST_ASSERT_TRUE(overflowEof != nullptr);
    const std::string noNlOverflow(256, 'z');
    TEST_ASSERT_EQUAL_UINT32(256u, static_cast<uint32_t>(
        std::fwrite(noNlOverflow.data(), 1, noNlOverflow.size(), overflowEof)));
    std::rewind(overflowEof);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(ProtoLineReadStatus::OVERFLOW_LINE),
                          static_cast<int>(proto_read_bounded_jsonl_line(overflowEof, buf, sizeof(buf), &len)));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(ProtoLineReadStatus::END_OF_FILE),
                          static_cast<int>(proto_read_bounded_jsonl_line(overflowEof, buf, sizeof(buf), &len)));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(ProtoLineReadStatus::END_OF_FILE),
                          static_cast<int>(proto_read_bounded_jsonl_line(nullptr, buf, sizeof(buf), &len)));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(ProtoLineReadStatus::END_OF_FILE),
                          static_cast<int>(proto_read_bounded_jsonl_line(overflowEof, buf, 1, &len)));
    std::fclose(overflowEof);
}

void test_extract_json_u64_seq_valid_and_corrupt() {
    auto extract = [](const char* text, uint64_t& value) -> bool {
        return proto_extract_json_u64_seq(text, std::strlen(text), value);
    };
    uint64_t value = 0;

    TEST_ASSERT_TRUE(extract(
        "{\"seq\":42,\"type\":\"drink\",\"occurredAt\":null,\"uptimeMs\":100,\"amountMl\":50}", value));
    TEST_ASSERT_TRUE(value == 42ULL);

    TEST_ASSERT_TRUE(extract("{\"meta\":{\"seq\":999},\"note\":\"\\\"seq\\\":7\",\"seq\": 43 }", value));
    TEST_ASSERT_TRUE(value == 43ULL);

    TEST_ASSERT_TRUE(extract("{\"seq\":1e16,\"arr\":[1,true,false,null,{\"a\":\"\\u0041\"}]}", value));
    TEST_ASSERT_TRUE(value == 10000000000000000ULL);

    TEST_ASSERT_TRUE(extract("{\"seq\":42.0}", value));
    TEST_ASSERT_TRUE(value == 42ULL);

    TEST_ASSERT_TRUE(extract("{\"seq\":18446744073709551615}", value));
    TEST_ASSERT_TRUE(value == std::numeric_limits<uint64_t>::max());

    TEST_ASSERT_FALSE(extract("{\"seq\":42.5}", value));
    TEST_ASSERT_FALSE(extract("{\"seq\":-1}", value));
    TEST_ASSERT_FALSE(extract("{\"seq\":\"42\"}", value));
    TEST_ASSERT_FALSE(extract("{\"seq\":1,\"seq\":2}", value));
    TEST_ASSERT_FALSE(extract("{\"type\":\"drink\"}", value));
    TEST_ASSERT_FALSE(extract("{\"seq\":42,\"type\":\"drin", value));
    TEST_ASSERT_FALSE(extract("{\"seq\":42,\"bad\":bad}", value));
    TEST_ASSERT_FALSE(extract("{\"seq\":42,}", value));
    TEST_ASSERT_FALSE(extract("{\"seq\":42} trailing", value));
    TEST_ASSERT_FALSE(extract("{\"seq\":42,\"s\":\"a\x01b\"}", value));
    TEST_ASSERT_FALSE(extract("{\"seq\":18446744073709551616}", value));
    TEST_ASSERT_FALSE(extract("{\"seq\":42,\"x\":{]}", value));
    TEST_ASSERT_FALSE(extract("garbage", value));
    TEST_ASSERT_FALSE(proto_extract_json_u64_seq(nullptr, 0, value));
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
    RUN_TEST(test_extract_sha256_preserves_output_on_partial_failure);
    RUN_TEST(test_rollover_leap_year_month_end_and_corrupted_active_date);
    RUN_TEST(test_safe_double_to_u64_guards_boundaries_and_non_finite);
    RUN_TEST(test_json_string_escaping_and_truncation_safety);
    RUN_TEST(test_format_drink_log_line_sanitizes_floats_escapes_ts_and_guards_buffer);
    RUN_TEST(test_format_widget_json_sanitizes_and_escapes_payload);
    RUN_TEST(test_tz_formatters_clamp_and_prevent_signed_overflow);
    RUN_TEST(test_read_bounded_jsonl_line_boundaries_and_nul_handling);
    RUN_TEST(test_extract_json_u64_seq_valid_and_corrupt);
    return UNITY_END();
}

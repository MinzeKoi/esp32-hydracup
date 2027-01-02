#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>

enum class DailyRolloverAction : uint8_t {
    NONE,
    INIT_ACTIVE_DATE,
    ADVANCE_WITHOUT_SETTLE,
    SETTLE_AND_ADVANCE,
    REANCHOR_ON_CLOCK_ROLLBACK
};

struct ProtoWidgetPayload {
    float todayTotalMl = 0.0f;
    uint32_t dailyGoalMl = 0;
    uint32_t drinkCountToday = 0;
    float lastDrinkMl = 0.0f;
    const char* lastDrinkAt = "";
    const char* reminderState = "";
    uint32_t nextReminderSec = 0;
    const char* cupStateName = "unknown";
};

// Strict "X.Y.Z" parser (optional leading spaces/tabs and optional single 'v'/'V').
// Rejects trailing characters, negative values, or components > 65535.
bool proto_parse_semver(const char* text, uint32_t parts[3]);
bool proto_same_semver(const char* left, const char* right);
bool proto_is_newer_semver(const char* candidate, const char* running);

// Extracts a 64-char lowercase hex SHA-256 digest for `asset` from a sha256sum listing.
// Requires whitespace separation after the 64 hex chars; tolerates optional '*' and './'.
// Leaves `out` untouched on failure.
bool proto_extract_sha256(const char* text, const char* asset, char out[65]);

// Strict calendar date validator for "YYYY-MM-DD" (year >= 2021, leap-year aware).
bool proto_is_valid_iso_date(const char* value);

// Strict history timestamp validator for "YYYY-MM-DDTHH:MM:SS[+-]HH:MM" matching `month`
// ("YYYY-MM") and strictly earlier than `today` ("YYYY-MM-DD", optional).
bool proto_is_valid_history_timestamp(const char* value, const std::string& month,
                                      const char* today);

// Pure decision function for daily counter rollover & midnight settlement.
// Handles initial anchoring (including corrupted activeDate recovery), normal forward
// rollover, duplicate settlement suppression, and clock rollback / westward timezone changes.
DailyRolloverAction proto_evaluate_daily_rollover(const std::string& activeDate,
                                                  const std::string& today,
                                                  const std::string& lastSettledKey);

// Safe finite, non-negative, in-range conversion from JSON double to uint32_t / uint64_t.
bool proto_safe_double_to_u32(double value, uint32_t& out);
bool proto_safe_double_to_u64(double value, uint64_t& out);

// RFC 8259 JSON string escaper (does not emit surrounding quotes).
// Always NUL-terminates `out` when outSize > 0; returns false if truncated.
bool proto_escape_json_string(const char* input, char* out, size_t outSize,
                              size_t* written = nullptr);

// Formats a single drink event JSONL line with escaped timestamp and finite non-negative ml.
// Returns false on buffer truncation without leaving partial output.
bool proto_format_drink_log_line(const char* timestamp, float amountMl, float totalMl,
                                 char* out, size_t outSize);

// Formats the public /api/widget JSON payload with finite float sanitization, JSON string
// escaping, and strict buffer-overflow protection.
bool proto_format_widget_json(const ProtoWidgetPayload& payload, char* out, size_t outSize);

// Overflow-safe POSIX TZ ("UTC-08:00") and ISO-8601 offset ("+08:00") formatters clamped
// to the valid UTC-12:00..UTC+14:00 range.
bool proto_format_posix_tz(int offsetSeconds, int daylightSeconds, char* out, size_t outSize);
bool proto_format_iso_tz_offset(int offsetSeconds, int daylightSeconds, char* out, size_t outSize);

enum class ProtoLineReadStatus : uint8_t {
    END_OF_FILE,
    OK,
    OVERFLOW_LINE,
    CONTAINS_NUL
};

// Reads one bounded JSONL line from `file` without relying on fgets/strlen.
// Strips trailing '\r'/'\n'. On embedded NUL or line overflow (> bufSize - 1 content bytes),
// drains through '\n' or EOF so the next valid record is never swallowed, clears `buf`,
// and returns CONTAINS_NUL or OVERFLOW_LINE.
ProtoLineReadStatus proto_read_bounded_jsonl_line(std::FILE* file, char* buf, size_t bufSize,
                                                  size_t* outLen = nullptr);

// Zero-allocation fallback extractor for a top-level unsigned integer "seq" field from a
// structurally valid JSON object (used when cJSON_Parse fails under transient heap pressure).
bool proto_extract_json_u64_seq(const char* line, size_t len, uint64_t& out);

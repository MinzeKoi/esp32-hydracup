#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

enum class DailyRolloverAction : uint8_t {
    NONE,
    INIT_ACTIVE_DATE,
    ADVANCE_WITHOUT_SETTLE,
    SETTLE_AND_ADVANCE,
    REANCHOR_ON_CLOCK_ROLLBACK
};

// Strict "X.Y.Z" parser (optional leading spaces/tabs and optional single 'v'/'V').
// Rejects trailing characters, negative values, or components > 65535.
bool proto_parse_semver(const char* text, uint32_t parts[3]);
bool proto_same_semver(const char* left, const char* right);
bool proto_is_newer_semver(const char* candidate, const char* running);

// Extracts a 64-char lowercase hex SHA-256 digest for `asset` from a sha256sum listing.
// Requires whitespace separation after the 64 hex chars; tolerates optional '*' and './'.
bool proto_extract_sha256(const char* text, const char* asset, char out[65]);

// Strict calendar date validator for "YYYY-MM-DD" (year >= 2021, leap-year aware).
bool proto_is_valid_iso_date(const char* value);

// Strict history timestamp validator for "YYYY-MM-DDTHH:MM:SS[+-]HH:MM" matching `month`
// ("YYYY-MM") and strictly earlier than `today` ("YYYY-MM-DD", optional).
bool proto_is_valid_history_timestamp(const char* value, const std::string& month,
                                      const char* today);

// Pure decision function for daily counter rollover & midnight settlement.
// Handles initial anchoring, normal forward rollover, duplicate settlement suppression,
// and clock rollback / westward timezone changes without wedging future rollovers.
DailyRolloverAction proto_evaluate_daily_rollover(const std::string& activeDate,
                                                  const std::string& today,
                                                  const std::string& lastSettledKey);

// Safe finite, non-negative, in-range conversion from JSON double to uint32_t.
bool proto_safe_double_to_u32(double value, uint32_t& out);

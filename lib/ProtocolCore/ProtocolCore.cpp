#include "ProtocolCore.h"

#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>

namespace {

constexpr int64_t MIN_TZ_OFFSET_SEC = -12 * 3600;
constexpr int64_t MAX_TZ_OFFSET_SEC = 14 * 3600;

bool isAsciiDigit(char ch) {
    return ch >= '0' && ch <= '9';
}

char toLowerHex(char ch) {
    if (ch >= 'A' && ch <= 'F') return static_cast<char>(ch - 'A' + 'a');
    return ch;
}

bool isHexChar(char ch) {
    return (ch >= '0' && ch <= '9') ||
           (ch >= 'a' && ch <= 'f') ||
           (ch >= 'A' && ch <= 'F');
}

bool isLeapYear(int year) {
    return (year % 400 == 0) || (year % 4 == 0 && year % 100 != 0);
}

int daysInMonth(int year, int month) {
    static constexpr uint8_t DAYS_BY_MONTH[] = {
        31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31
    };
    if (month < 1 || month > 12) return 0;
    int maxDay = DAYS_BY_MONTH[month - 1];
    if (month == 2 && isLeapYear(year)) ++maxDay;
    return maxDay;
}

double sanitizeNonNegativeFloat(float value) {
    if (!std::isfinite(value) || value <= 0.0f) return 0.0;
    return static_cast<double>(value);
}

int64_t clampTzOffsetSeconds(int offsetSeconds, int daylightSeconds) {
    int64_t total = static_cast<int64_t>(offsetSeconds) + static_cast<int64_t>(daylightSeconds);
    if (total < MIN_TZ_OFFSET_SEC) return MIN_TZ_OFFSET_SEC;
    if (total > MAX_TZ_OFFSET_SEC) return MAX_TZ_OFFSET_SEC;
    return total;
}

}  // namespace

bool proto_parse_semver(const char* text, uint32_t parts[3]) {
    if (!text || !parts) return false;
    while (*text == ' ' || *text == '\t') ++text;
    if (*text == 'v' || *text == 'V') ++text;
    for (int index = 0; index < 3; ++index) {
        if (!isAsciiDigit(*text)) return false;
        uint32_t value = 0;
        while (isAsciiDigit(*text)) {
            value = value * 10u + static_cast<uint32_t>(*text - '0');
            if (value > 65535u) return false;
            ++text;
        }
        parts[index] = value;
        if (index < 2) {
            if (*text != '.') return false;
            ++text;
        }
    }
    return *text == '\0';
}

bool proto_same_semver(const char* left, const char* right) {
    uint32_t a[3] = {};
    uint32_t b[3] = {};
    if (!proto_parse_semver(left, a) || !proto_parse_semver(right, b)) return false;
    return a[0] == b[0] && a[1] == b[1] && a[2] == b[2];
}

bool proto_is_newer_semver(const char* candidate, const char* running) {
    uint32_t left[3] = {};
    uint32_t right[3] = {};
    if (!proto_parse_semver(candidate, left) || !proto_parse_semver(running, right)) return false;
    for (int index = 0; index < 3; ++index) {
        if (left[index] != right[index]) return left[index] > right[index];
    }
    return false;
}

bool proto_extract_sha256(const char* text, const char* asset, char out[65]) {
    if (!text || !asset || !out || asset[0] == '\0') return false;
    const size_t assetLength = std::strlen(asset);
    for (const char* line = text; line && *line;) {
        const char* newline = std::strchr(line, '\n');
        size_t length = newline ? static_cast<size_t>(newline - line) : std::strlen(line);
        while (length > 0 && (line[length - 1] == '\r' || line[length - 1] == ' ' ||
                              line[length - 1] == '\t')) {
            --length;
        }
        if (length > 65) {
            const char* lineEnd = line + length;
            const char* cursor = line + 64;
            if (*cursor == ' ' || *cursor == '\t') {
                while (cursor < lineEnd && (*cursor == ' ' || *cursor == '\t')) ++cursor;
                if (cursor < lineEnd && *cursor == '*') ++cursor;
                if (static_cast<size_t>(lineEnd - cursor) >= 2 &&
                    cursor[0] == '.' && cursor[1] == '/') {
                    cursor += 2;
                }
                const size_t nameLength = static_cast<size_t>(lineEnd - cursor);
                if (nameLength == assetLength && std::memcmp(cursor, asset, assetLength) == 0) {
                    char candidate[65] = {};
                    for (size_t i = 0; i < 64; ++i) {
                        if (!isHexChar(line[i])) return false;
                        candidate[i] = toLowerHex(line[i]);
                    }
                    candidate[64] = '\0';
                    std::memcpy(out, candidate, sizeof(candidate));
                    return true;
                }
            }
        }
        line = newline ? newline + 1 : nullptr;
    }
    return false;
}

bool proto_is_valid_iso_date(const char* value) {
    if (!value || std::strlen(value) != 10 || value[4] != '-' || value[7] != '-') return false;
    for (size_t i = 0; i < 10; ++i) {
        if (i == 4 || i == 7) continue;
        if (!isAsciiDigit(value[i])) return false;
    }
    const int year = (value[0] - '0') * 1000 + (value[1] - '0') * 100 +
                     (value[2] - '0') * 10 + (value[3] - '0');
    const int month = (value[5] - '0') * 10 + (value[6] - '0');
    const int day = (value[8] - '0') * 10 + (value[9] - '0');
    if (year < 2021 || month < 1 || month > 12) return false;
    const int maxDay = daysInMonth(year, month);
    return day >= 1 && day <= maxDay;
}

bool proto_is_valid_history_timestamp(const char* value, const std::string& month,
                                      const char* today) {
    if (!value || month.size() != 7 || std::strlen(value) != 25 ||
        value[4] != '-' || value[7] != '-' || value[10] != 'T' ||
        value[13] != ':' || value[16] != ':' ||
        (value[19] != '+' && value[19] != '-') || value[22] != ':' ||
        std::strncmp(value, month.c_str(), 7) != 0) {
        return false;
    }
    if (today && today[0] != '\0') {
        if (!proto_is_valid_iso_date(today)) return false;
        if (std::strncmp(value, today, 10) >= 0) return false;
    }
    for (size_t index = 0; index < 25; ++index) {
        if (index == 4 || index == 7 || index == 10 || index == 13 || index == 16 ||
            index == 19 || index == 22) continue;
        if (!isAsciiDigit(value[index])) return false;
    }
    const int year = (value[0] - '0') * 1000 + (value[1] - '0') * 100 +
                     (value[2] - '0') * 10 + (value[3] - '0');
    const int monthNumber = (value[5] - '0') * 10 + (value[6] - '0');
    const int day = (value[8] - '0') * 10 + (value[9] - '0');
    if (year < 2021 || monthNumber < 1 || monthNumber > 12) return false;
    const int maxDay = daysInMonth(year, monthNumber);
    const int hour = (value[11] - '0') * 10 + (value[12] - '0');
    const int minute = (value[14] - '0') * 10 + (value[15] - '0');
    const int second = (value[17] - '0') * 10 + (value[18] - '0');
    const int offsetHour = (value[20] - '0') * 10 + (value[21] - '0');
    const int offsetMinute = (value[23] - '0') * 10 + (value[24] - '0');
    const bool validOffset = (value[19] == '+')
        ? (offsetHour < 14 || (offsetHour == 14 && offsetMinute == 0))
        : (offsetHour < 12 || (offsetHour == 12 && offsetMinute == 0));
    return day >= 1 && day <= maxDay && hour <= 23 && minute <= 59 && second <= 59 &&
           offsetMinute <= 59 && validOffset;
}

DailyRolloverAction proto_evaluate_daily_rollover(const std::string& activeDate,
                                                  const std::string& today,
                                                  const std::string& lastSettledKey) {
    if (!proto_is_valid_iso_date(today.c_str())) return DailyRolloverAction::NONE;
    if (activeDate.empty() || !proto_is_valid_iso_date(activeDate.c_str())) {
        return DailyRolloverAction::INIT_ACTIVE_DATE;
    }
    if (today > activeDate) {
        return lastSettledKey != today
            ? DailyRolloverAction::SETTLE_AND_ADVANCE
            : DailyRolloverAction::ADVANCE_WITHOUT_SETTLE;
    }
    if (today < activeDate) {
        return DailyRolloverAction::REANCHOR_ON_CLOCK_ROLLBACK;
    }
    return DailyRolloverAction::NONE;
}

bool proto_safe_double_to_u32(double value, uint32_t& out) {
    if (!std::isfinite(value) || value < 0.0 || value > 4294967295.0) return false;
    out = static_cast<uint32_t>(value);
    return true;
}

bool proto_safe_double_to_u64(double value, uint64_t& out) {
    // 2^64 is the smallest double outside uint64_t range; any finite integer double < 2^64 is safe.
    if (!std::isfinite(value) || value < 0.0 || value >= 18446744073709551616.0 ||
        std::trunc(value) != value) {
        return false;
    }
    out = static_cast<uint64_t>(value);
    return true;
}

bool proto_escape_json_string(const char* input, char* out, size_t outSize, size_t* written) {
    if (written) *written = 0;
    if (!out || outSize == 0) return false;
    if (!input) {
        out[0] = '\0';
        return true;
    }
    size_t pos = 0;
    auto appendChar = [&](char ch) -> bool {
        if (pos + 1 >= outSize) return false;
        out[pos++] = ch;
        return true;
    };
    auto appendLiteral = [&](const char* literal, size_t len) -> bool {
        if (pos + len >= outSize) return false;
        std::memcpy(out + pos, literal, len);
        pos += len;
        return true;
    };

    for (const unsigned char* cursor = reinterpret_cast<const unsigned char*>(input);
         *cursor != 0; ++cursor) {
        const unsigned char ch = *cursor;
        bool ok = true;
        switch (ch) {
            case '"':  ok = appendLiteral("\\\"", 2); break;
            case '\\': ok = appendLiteral("\\\\", 2); break;
            case '\b': ok = appendLiteral("\\b", 2); break;
            case '\f': ok = appendLiteral("\\f", 2); break;
            case '\n': ok = appendLiteral("\\n", 2); break;
            case '\r': ok = appendLiteral("\\r", 2); break;
            case '\t': ok = appendLiteral("\\t", 2); break;
            default:
                if (ch < 0x20) {
                    static constexpr char HEX[] = "0123456789abcdef";
                    const char esc[6] = {
                        '\\', 'u', '0', '0',
                        HEX[(ch >> 4) & 0x0F],
                        HEX[ch & 0x0F]
                    };
                    ok = appendLiteral(esc, sizeof(esc));
                } else {
                    ok = appendChar(static_cast<char>(ch));
                }
                break;
        }
        if (!ok) {
            out[0] = '\0';
            if (written) *written = 0;
            return false;
        }
    }
    out[pos] = '\0';
    if (written) *written = pos;
    return true;
}

bool proto_format_drink_log_line(const char* timestamp, float amountMl, float totalMl,
                                 char* out, size_t outSize) {
    if (!out || outSize == 0) return false;
    char escapedTs[96] = {};
    if (!proto_escape_json_string(timestamp ? timestamp : "", escapedTs, sizeof(escapedTs))) {
        out[0] = '\0';
        return false;
    }
    const double safeAmount = sanitizeNonNegativeFloat(amountMl);
    const double safeTotal = sanitizeNonNegativeFloat(totalMl);
    const int n = std::snprintf(out, outSize,
                                "{\"ts\":\"%s\",\"ml\":%.0f,\"total\":%.0f}\n",
                                escapedTs, safeAmount, safeTotal);
    if (n <= 0 || static_cast<size_t>(n) >= outSize) {
        out[0] = '\0';
        return false;
    }
    return true;
}

bool proto_format_widget_json(const ProtoWidgetPayload& payload, char* out, size_t outSize) {
    if (!out || outSize == 0) return false;
    char escapedLastDrinkAt[96] = {};
    char escapedReminderState[64] = {};
    char escapedCupState[64] = {};
    if (!proto_escape_json_string(payload.lastDrinkAt ? payload.lastDrinkAt : "",
                                  escapedLastDrinkAt, sizeof(escapedLastDrinkAt)) ||
        !proto_escape_json_string(payload.reminderState ? payload.reminderState : "",
                                  escapedReminderState, sizeof(escapedReminderState)) ||
        !proto_escape_json_string(payload.cupStateName ? payload.cupStateName : "unknown",
                                  escapedCupState, sizeof(escapedCupState))) {
        out[0] = '\0';
        return false;
    }
    const double todayTotal = sanitizeNonNegativeFloat(payload.todayTotalMl);
    const double lastDrink = sanitizeNonNegativeFloat(payload.lastDrinkMl);
    const int n = std::snprintf(
        out, outSize,
        "{\"ok\":true,\"today_total_ml\":%.6g,\"daily_goal_ml\":%u,"
        "\"drink_count_today\":%u,\"last_drink_ml\":%.6g,"
        "\"last_drink_at\":\"%s\",\"reminder_state\":\"%s\","
        "\"next_reminder_sec\":%u,\"cup_state_name\":\"%s\"}",
        todayTotal,
        static_cast<unsigned>(payload.dailyGoalMl),
        static_cast<unsigned>(payload.drinkCountToday),
        lastDrink,
        escapedLastDrinkAt,
        escapedReminderState,
        static_cast<unsigned>(payload.nextReminderSec),
        escapedCupState);
    if (n <= 0 || static_cast<size_t>(n) >= outSize) {
        out[0] = '\0';
        return false;
    }
    return true;
}

bool proto_format_posix_tz(int offsetSeconds, int daylightSeconds, char* out, size_t outSize) {
    if (!out || outSize == 0) return false;
    const int64_t total = clampTzOffsetSeconds(offsetSeconds, daylightSeconds);
    const char sign = total >= 0 ? '-' : '+';
    const uint32_t absSec = static_cast<uint32_t>(total >= 0 ? total : -total);
    const int n = std::snprintf(out, outSize, "UTC%c%02u:%02u",
                                sign,
                                static_cast<unsigned int>(absSec / 3600u),
                                static_cast<unsigned int>((absSec % 3600u) / 60u));
    if (n <= 0 || static_cast<size_t>(n) >= outSize) {
        out[0] = '\0';
        return false;
    }
    return true;
}

bool proto_format_iso_tz_offset(int offsetSeconds, int daylightSeconds, char* out, size_t outSize) {
    if (!out || outSize == 0) return false;
    const int64_t total = clampTzOffsetSeconds(offsetSeconds, daylightSeconds);
    const char sign = total >= 0 ? '+' : '-';
    const uint32_t absSec = static_cast<uint32_t>(total >= 0 ? total : -total);
    const int n = std::snprintf(out, outSize, "%c%02u:%02u",
                                sign,
                                static_cast<unsigned int>(absSec / 3600u),
                                static_cast<unsigned int>((absSec % 3600u) / 60u));
    if (n <= 0 || static_cast<size_t>(n) >= outSize) {
        out[0] = '\0';
        return false;
    }
    return true;
}

namespace {

void drainToLineEnd(std::FILE* file) {
    int ch = 0;
    while ((ch = std::fgetc(file)) != EOF && ch != '\n') {}
}

bool isJsonWs(char ch) {
    return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n';
}

void skipJsonWs(const char* text, size_t len, size_t& pos) {
    while (pos < len && isJsonWs(text[pos])) ++pos;
}

bool parseJsonStringSpan(const char* text, size_t len, size_t& pos,
                         size_t& contentStart, size_t& contentEnd, bool& hadEscape) {
    if (pos >= len || text[pos] != '"') return false;
    ++pos;
    contentStart = pos;
    hadEscape = false;
    while (pos < len) {
        const unsigned char ch = static_cast<unsigned char>(text[pos]);
        if (ch == '"') {
            contentEnd = pos;
            ++pos;
            return true;
        }
        if (ch < 0x20u) return false;
        if (ch == '\\') {
            hadEscape = true;
            ++pos;
            if (pos >= len) return false;
            const char esc = text[pos++];
            switch (esc) {
                case '"': case '\\': case '/': case 'b':
                case 'f': case 'n': case 'r': case 't':
                    break;
                case 'u':
                    for (int i = 0; i < 4; ++i) {
                        if (pos >= len || !isHexChar(text[pos++])) return false;
                    }
                    break;
                default:
                    return false;
            }
            continue;
        }
        ++pos;
    }
    return false;
}

bool scanJsonNumberSpan(const char* text, size_t len, size_t& pos,
                        bool& isNegative, bool& isInteger) {
    if (pos >= len) return false;
    isNegative = false;
    isInteger = true;
    if (text[pos] == '-') {
        isNegative = true;
        ++pos;
        if (pos >= len) return false;
    }
    if (text[pos] == '0') {
        ++pos;
    } else if (isAsciiDigit(text[pos])) {
        while (pos < len && isAsciiDigit(text[pos])) ++pos;
    } else {
        return false;
    }
    if (pos < len && text[pos] == '.') {
        isInteger = false;
        ++pos;
        if (pos >= len || !isAsciiDigit(text[pos])) return false;
        while (pos < len && isAsciiDigit(text[pos])) ++pos;
    }
    if (pos < len && (text[pos] == 'e' || text[pos] == 'E')) {
        isInteger = false;
        ++pos;
        if (pos < len && (text[pos] == '+' || text[pos] == '-')) ++pos;
        if (pos >= len || !isAsciiDigit(text[pos])) return false;
        while (pos < len && isAsciiDigit(text[pos])) ++pos;
    }
    return true;
}

bool parseNonNegJsonU64(const char* text, size_t len, size_t& pos, uint64_t& out) {
    const size_t start = pos;
    bool isNegative = false;
    bool isInteger = true;
    if (!scanJsonNumberSpan(text, len, pos, isNegative, isInteger) || isNegative) return false;
    const size_t numLen = pos - start;
    if (isInteger) {
        uint64_t value = 0;
        for (size_t i = start; i < pos; ++i) {
            const uint64_t digit = static_cast<uint64_t>(text[i] - '0');
            if (value > (std::numeric_limits<uint64_t>::max() - digit) / 10u) return false;
            value = value * 10u + digit;
        }
        out = value;
        return true;
    }
    if (numLen >= 64) return false;
    char numBuf[64] = {};
    std::memcpy(numBuf, text + start, numLen);
    errno = 0;
    char* end = nullptr;
    const double parsed = std::strtod(numBuf, &end);
    if (errno != 0 || end != numBuf + numLen) return false;
    return proto_safe_double_to_u64(parsed, out);
}

bool matchLiteral(const char* text, size_t len, size_t& pos, const char* literal, size_t litLen) {
    if (len - pos < litLen || std::memcmp(text + pos, literal, litLen) != 0) return false;
    pos += litLen;
    return true;
}

bool skipJsonValue(const char* text, size_t len, size_t& pos) {
    constexpr size_t MAX_DEPTH = 32;
    enum class State : uint8_t { VALUE, OBJ_KEY_OR_END, OBJ_KEY, OBJ_COLON, OBJ_AFTER_VAL, ARR_VAL_OR_END, ARR_AFTER_VAL };
    char stack[MAX_DEPTH] = {};
    size_t depth = 0;
    State state = State::VALUE;

    for (;;) {
        skipJsonWs(text, len, pos);
        if (pos >= len) return false;

        if (state == State::OBJ_KEY_OR_END) {
            if (text[pos] == '}') {
                ++pos;
                if (--depth == 0) return true;
                state = (stack[depth - 1] == '{') ? State::OBJ_AFTER_VAL : State::ARR_AFTER_VAL;
                continue;
            }
            state = State::OBJ_KEY;
        }
        if (state == State::OBJ_KEY) {
            size_t ks = 0;
            size_t ke = 0;
            bool esc = false;
            if (!parseJsonStringSpan(text, len, pos, ks, ke, esc)) return false;
            state = State::OBJ_COLON;
            continue;
        }
        if (state == State::OBJ_COLON) {
            if (text[pos] != ':') return false;
            ++pos;
            state = State::VALUE;
            continue;
        }
        if (state == State::OBJ_AFTER_VAL) {
            if (text[pos] == ',') {
                ++pos;
                state = State::OBJ_KEY;
                continue;
            }
            if (text[pos] == '}') {
                ++pos;
                if (--depth == 0) return true;
                state = (stack[depth - 1] == '{') ? State::OBJ_AFTER_VAL : State::ARR_AFTER_VAL;
                continue;
            }
            return false;
        }
        if (state == State::ARR_VAL_OR_END) {
            if (text[pos] == ']') {
                ++pos;
                if (--depth == 0) return true;
                state = (stack[depth - 1] == '{') ? State::OBJ_AFTER_VAL : State::ARR_AFTER_VAL;
                continue;
            }
            state = State::VALUE;
        }
        if (state == State::ARR_AFTER_VAL) {
            if (text[pos] == ',') {
                ++pos;
                state = State::VALUE;
                continue;
            }
            if (text[pos] == ']') {
                ++pos;
                if (--depth == 0) return true;
                state = (stack[depth - 1] == '{') ? State::OBJ_AFTER_VAL : State::ARR_AFTER_VAL;
                continue;
            }
            return false;
        }

        const char ch = text[pos];
        if (ch == '{') {
            if (depth >= MAX_DEPTH) return false;
            stack[depth++] = '{';
            ++pos;
            state = State::OBJ_KEY_OR_END;
            continue;
        }
        if (ch == '[') {
            if (depth >= MAX_DEPTH) return false;
            stack[depth++] = '[';
            ++pos;
            state = State::ARR_VAL_OR_END;
            continue;
        }
        if (ch == '"') {
            size_t s = 0;
            size_t e = 0;
            bool esc = false;
            if (!parseJsonStringSpan(text, len, pos, s, e, esc)) return false;
        } else if (ch == 't') {
            if (!matchLiteral(text, len, pos, "true", 4)) return false;
        } else if (ch == 'f') {
            if (!matchLiteral(text, len, pos, "false", 5)) return false;
        } else if (ch == 'n') {
            if (!matchLiteral(text, len, pos, "null", 4)) return false;
        } else if (ch == '-' || isAsciiDigit(ch)) {
            bool neg = false;
            bool isInt = false;
            if (!scanJsonNumberSpan(text, len, pos, neg, isInt)) return false;
        } else {
            return false;
        }

        if (depth == 0) return true;
        state = (stack[depth - 1] == '{') ? State::OBJ_AFTER_VAL : State::ARR_AFTER_VAL;
    }
}

}  // namespace

ProtoLineReadStatus proto_read_bounded_jsonl_line(std::FILE* file, char* buf, size_t bufSize,
                                                  size_t* outLen) {
    if (outLen) *outLen = 0;
    if (!file || !buf || bufSize < 2) {
        if (buf && bufSize > 0) buf[0] = '\0';
        return ProtoLineReadStatus::END_OF_FILE;
    }

    size_t len = 0;
    bool sawNewline = false;
    bool sawNul = false;
    bool overflow = false;
    int ch = 0;

    while ((ch = std::fgetc(file)) != EOF) {
        if (ch == '\n') {
            sawNewline = true;
            break;
        }
        if (ch == '\0') {
            sawNul = true;
            drainToLineEnd(file);
            break;
        }
        if (len + 1 < bufSize) {
            buf[len++] = static_cast<char>(ch);
            continue;
        }
        if (ch == '\r') {
            const int next = std::fgetc(file);
            if (next == '\n') {
                sawNewline = true;
                break;
            }
            if (next == EOF) break;
            if (next == '\0') {
                sawNul = true;
                drainToLineEnd(file);
                break;
            }
            overflow = true;
            drainToLineEnd(file);
            break;
        }
        overflow = true;
        drainToLineEnd(file);
        break;
    }

    if (sawNul) {
        buf[0] = '\0';
        return ProtoLineReadStatus::CONTAINS_NUL;
    }
    if (overflow) {
        buf[0] = '\0';
        return ProtoLineReadStatus::OVERFLOW_LINE;
    }
    if (!sawNewline && len == 0) {
        buf[0] = '\0';
        return ProtoLineReadStatus::END_OF_FILE;
    }
    while (len > 0 && buf[len - 1] == '\r') --len;
    buf[len] = '\0';
    if (outLen) *outLen = len;
    return ProtoLineReadStatus::OK;
}

bool proto_extract_json_u64_seq(const char* line, size_t len, uint64_t& out) {
    if (!line || len == 0) return false;
    size_t pos = 0;
    skipJsonWs(line, len, pos);
    if (pos >= len || line[pos] != '{') return false;
    ++pos;
    skipJsonWs(line, len, pos);
    if (pos >= len || line[pos] == '}') return false;

    bool foundSeq = false;
    uint64_t seqValue = 0;
    for (;;) {
        skipJsonWs(line, len, pos);
        size_t keyStart = 0;
        size_t keyEnd = 0;
        bool keyEsc = false;
        if (!parseJsonStringSpan(line, len, pos, keyStart, keyEnd, keyEsc)) return false;
        skipJsonWs(line, len, pos);
        if (pos >= len || line[pos] != ':') return false;
        ++pos;
        skipJsonWs(line, len, pos);

        const bool isSeqKey = !keyEsc && (keyEnd - keyStart == 3) &&
                              std::memcmp(line + keyStart, "seq", 3) == 0;
        if (isSeqKey) {
            if (foundSeq || !parseNonNegJsonU64(line, len, pos, seqValue)) return false;
            foundSeq = true;
        } else {
            if (!skipJsonValue(line, len, pos)) return false;
        }

        skipJsonWs(line, len, pos);
        if (pos >= len) return false;
        if (line[pos] == ',') {
            ++pos;
            continue;
        }
        if (line[pos] == '}') {
            ++pos;
            break;
        }
        return false;
    }
    skipJsonWs(line, len, pos);
    if (pos != len || !foundSeq) return false;
    out = seqValue;
    return true;
}

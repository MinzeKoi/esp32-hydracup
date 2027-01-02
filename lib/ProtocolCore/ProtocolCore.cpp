#include "ProtocolCore.h"

#include <cmath>
#include <cstring>

namespace {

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
                    for (size_t i = 0; i < 64; ++i) {
                        if (!isHexChar(line[i])) return false;
                        out[i] = toLowerHex(line[i]);
                    }
                    out[64] = '\0';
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
    if (activeDate.empty()) return DailyRolloverAction::INIT_ACTIVE_DATE;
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

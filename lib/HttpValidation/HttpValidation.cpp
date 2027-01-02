#include "HttpValidation.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>

namespace {

bool isAsciiDigit(char ch) {
    return ch >= '0' && ch <= '9';
}

}  // namespace

bool http_is_valid_log_month(const std::string& month) {
    if (month == "unsynced") return true;
    if (month.size() != 7 || month[4] != '-') return false;
    for (size_t i = 0; i < 4; ++i) {
        if (!isAsciiDigit(month[i])) return false;
    }
    if (!isAsciiDigit(month[5]) || !isAsciiDigit(month[6])) return false;
    const int m = (month[5] - '0') * 10 + (month[6] - '0');
    return m >= 1 && m <= 12;
}

bool http_normalize_cloud_origin(const std::string& input, std::string& output) {
    const auto isSpace = [](unsigned char value) { return std::isspace(value) != 0; };
    auto first = std::find_if_not(input.begin(), input.end(), isSpace);
    auto last = std::find_if_not(input.rbegin(), input.rend(), isSpace).base();
    output = first < last ? std::string(first, last) : "";
    while (!output.empty() && output.back() == '/') output.pop_back();
    if (output.empty()) return true;
    if (output.size() >= 192) return false;
    constexpr size_t schemeLength = 8;
    if (output.rfind("https://", 0) != 0 || output.size() == schemeLength) return false;
    const std::string authority = output.substr(schemeLength);
    if (authority.find_first_of("/?#@") != std::string::npos ||
        std::any_of(authority.begin(), authority.end(), isSpace)) return false;
    const size_t colon = authority.rfind(':');
    if (colon != std::string::npos) {
        if (authority.find(':') != colon || colon == 0 || colon + 1 == authority.size()) return false;
        const std::string portText = authority.substr(colon + 1);
        if (!std::all_of(portText.begin(), portText.end(), [](unsigned char value) { return std::isdigit(value) != 0; })) return false;
        const unsigned long port = std::strtoul(portText.c_str(), nullptr, 10);
        if (port == 0 || port > 65535) return false;
    }
    const std::string host = authority.substr(0, colon);
    if (host.empty() || host.front() == '.' || host.back() == '.') return false;
    bool labelStart = true;
    bool previousHyphen = false;
    for (unsigned char value : host) {
        if (value == '.') {
            if (labelStart || previousHyphen) return false;
            labelStart = true;
            previousHyphen = false;
            continue;
        }
        if (!(std::isalnum(value) || value == '-')) return false;
        if (labelStart && value == '-') return false;
        labelStart = false;
        previousHyphen = value == '-';
    }
    return !labelStart && !previousHyphen;
}

bool http_is_valid_drink_delta_range(float minMl, float maxMl) {
    return std::isfinite(minMl) && std::isfinite(maxMl) && minMl > 0.0f && minMl <= maxMl;
}

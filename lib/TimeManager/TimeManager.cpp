#include "TimeManager.h"
#include "ProtocolCore.h"

#include <cstdio>
#include <cstdlib>

#include "esp_sntp.h"
#include "hal_log.h"
#include "hal_time.h"

namespace {
constexpr const char* TAG = "NTP";

void onTimeSynced(struct timeval*) {
    LOG_INFO(TAG, "SNTP synced");
}

void configureTimezone(int offsetSeconds, int daylightSeconds) {
    char tz[32] = {};
    if (!proto_format_posix_tz(offsetSeconds, daylightSeconds, tz, sizeof(tz))) {
        std::snprintf(tz, sizeof(tz), "UTC-00:00");
    }
    setenv("TZ", tz, 1);
    tzset();
}
}

void TimeManager::init(const AppConfig& cfg) {
    _tzOffsetSec = cfg.timezoneOffsetSec;
    _dstOffsetSec = cfg.daylightOffsetSec;
    _ntpServer1 = cfg.ntpServer1;
    _ntpServer2 = cfg.ntpServer2;
    _ntpFallback = (_ntpServer1 != "ntp.aliyun.com" && _ntpServer2 != "ntp.aliyun.com")
        ? "ntp.aliyun.com"
        : "pool.ntp.org";
    configureTimezone(_tzOffsetSec, _dstOffsetSec);
    esp_sntp_setoperatingmode(SNTP_OPMODE_POLL);
    esp_sntp_set_time_sync_notification_cb(&onTimeSynced);
    uint8_t slot = 0;
    if (!_ntpServer1.empty()) esp_sntp_setservername(slot++, _ntpServer1.c_str());
    if (!_ntpServer2.empty()) esp_sntp_setservername(slot++, _ntpServer2.c_str());
    if (!_ntpFallback.empty() && slot < 3) esp_sntp_setservername(slot++, _ntpFallback.c_str());
    esp_sntp_init();
    _initialized = true;
    _lastSyncMs = hal_millis();
    LOG_INFO(TAG, "SNTP configured offset=%d servers=%s/%s/%s",
             _tzOffsetSec + _dstOffsetSec, _ntpServer1.c_str(), _ntpServer2.c_str(),
             _ntpFallback.c_str());
}

void TimeManager::update() {
    if (!_initialized) return;
    const bool synced = isSynced();
    const uint32_t interval = synced ? RESYNC_INTERVAL_MS : UNSYNCED_RETRY_INTERVAL_MS;
    if (hal_millis() - _lastSyncMs >= interval) {
        esp_sntp_stop();
        esp_sntp_init();
        _lastSyncMs = hal_millis();
        LOG_INFO(TAG, "%s", synced ? "periodic resync triggered" : "unsynced retry triggered");
    }
}

bool TimeManager::getLocalTm(struct tm& t) const {
    if (!_initialized) return false;
    const time_t now = time(nullptr);
    if (now < 0) return false;
    localtime_r(&now, &t);
    return t.tm_year > (2020 - 1900);
}

bool TimeManager::isSynced() const {
    struct tm local = {};
    return getLocalTm(local);
}

std::string TimeManager::getISOTimestamp() const {
    if (!isSynced()) return "boot+" + std::to_string(hal_millis()) + "ms";
    struct tm local = {};
    if (!getLocalTm(local)) return "boot+" + std::to_string(hal_millis()) + "ms";
    char value[40] = {};
    if (strftime(value, sizeof(value), "%Y-%m-%dT%H:%M:%S", &local) == 0) {
        return "boot+" + std::to_string(hal_millis()) + "ms";
    }
    char zone[16] = {};
    if (!proto_format_iso_tz_offset(_tzOffsetSec, _dstOffsetSec, zone, sizeof(zone))) {
        std::snprintf(zone, sizeof(zone), "+00:00");
    }
    return std::string(value) + zone;
}

std::string TimeManager::getYearMonth() const {
    struct tm local = {};
    if (!getLocalTm(local)) return "unsynced";
    char value[12] = {};
    if (strftime(value, sizeof(value), "%Y-%m", &local) == 0) return "unsynced";
    return value;
}

std::string TimeManager::getDateString() const {
    struct tm local = {};
    if (!getLocalTm(local)) return {};
    char value[16] = {};
    if (strftime(value, sizeof(value), "%Y-%m-%d", &local) == 0) return {};
    return value;
}

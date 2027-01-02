#include "EventLogger.h"

#include <cstdio>
#include <cstring>
#include <sys/stat.h>

#include "HttpValidation.h"
#include "ProtocolCore.h"
#include "TimeManager.h"
#include "hal_log.h"

void EventLogger::init(bool fsOk) {
    _fsOk = fsOk;
    _fsMutex = xSemaphoreCreateMutex();
    _queue = xQueueCreate(8, sizeof(LogMessage));
    if (!_fsOk || !_fsMutex || !_queue ||
        xTaskCreate(_taskFunc, "storage_log", 4096, this, 1, &_taskHandle) != pdPASS) {
        _fsOk = false;
        LOG_WARN("EventLog", "worker unavailable; logging disabled");
        return;
    }
    mkdir("/logfs/logs", 0777);
}

void EventLogger::logDrink(const std::string& timestamp, float amountMl, float totalMl,
                           TimeManager* tm) {
    if (!_fsOk || !_queue) return;
    LogMessage message = {};
    const std::string rawYearMonth = tm && tm->isSynced() ? tm->getYearMonth() : "unsynced";
    const std::string yearMonth = http_is_valid_log_month(rawYearMonth) ? rawYearMonth : "unsynced";
    std::strncpy(message.timestamp, timestamp.c_str(), sizeof(message.timestamp) - 1);
    std::strncpy(message.yearMonth, yearMonth.c_str(), sizeof(message.yearMonth) - 1);
    message.amountMl = amountMl;
    message.totalMl = totalMl;
    if (xQueueSend(_queue, &message, 0) != pdTRUE) {
        _droppedCount++;
        LOG_WARN("EventLog", "queue full, drink log dropped");
    }
}

bool EventLogger::lockFilesystem(TickType_t timeoutTicks) {
    return _fsMutex && xSemaphoreTake(_fsMutex, timeoutTicks) == pdTRUE;
}

void EventLogger::unlockFilesystem() { if (_fsMutex) xSemaphoreGive(_fsMutex); }

void EventLogger::_taskFunc(void* param) { static_cast<EventLogger*>(param)->_taskLoop(); }

void EventLogger::_taskLoop() {
    LogMessage message = {};
    for (;;) {
        if (xQueueReceive(_queue, &message, portMAX_DELAY) != pdTRUE) continue;
        if (!lockFilesystem(pdMS_TO_TICKS(2000))) { _droppedCount++; continue; }
        const char* safeMonth = http_is_valid_log_month(message.yearMonth) ? message.yearMonth : "unsynced";
        char line[192] = {};
        if (!proto_format_drink_log_line(message.timestamp, message.amountMl, message.totalMl,
                                         line, sizeof(line))) {
            _droppedCount++;
            LOG_WARN("EventLog", "failed to format drink log entry");
            unlockFilesystem();
            continue;
        }
        char path[64];
        std::snprintf(path, sizeof(path), "/logfs/logs/drink-%s.jsonl", safeMonth);
        FILE* file = std::fopen(path, "a");
        if (file) {
            if (std::fputs(line, file) == EOF) {
                _droppedCount++;
                LOG_WARN("EventLog", "failed to write %s", path);
            } else {
                LOG_INFO("EventLog", "%s", path);
            }
            std::fclose(file);
        } else {
            _droppedCount++;
            LOG_WARN("EventLog", "failed to open %s", path);
        }
        unlockFilesystem();
    }
}

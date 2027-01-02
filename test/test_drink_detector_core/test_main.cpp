#include <unity.h>
#include <cmath>
#include <cstring>
#include <limits>

#include "DrinkDetectorCore.h"

namespace {

struct RecordingSink final : DrinkDetectorEventSink {
    int drinkEvents = 0;
    int refillEvents = 0;
    float lastDrinkMl = 0.0f;
    float lastRefillMl = 0.0f;

    void onDrinkConfirmed(float amountMl) override {
        drinkEvents++;
        lastDrinkMl = amountMl;
    }

    void onRefillDetected(float amountMl) override {
        refillEvents++;
        lastRefillMl = amountMl;
    }
};

struct RecordingPersistence final : DrinkCounterPersistence {
    DrinkCounterLoadStatus loadStatus = DrinkCounterLoadStatus::EMPTY;
    DrinkCounterSnapshot stored;
    int loadCalls = 0;
    int saveCalls = 0;
    char lastSavePeriod[16] = {};
    DrinkCounterSnapshot lastSaved;

    DrinkCounterLoadStatus load(const char*, DrinkCounterSnapshot& snapshot) override {
        loadCalls++;
        snapshot = stored;
        return loadStatus;
    }

    void save(const char* period, const DrinkCounterSnapshot& snapshot) override {
        saveCalls++;
        std::strncpy(lastSavePeriod, period, sizeof(lastSavePeriod) - 1);
        lastSavePeriod[sizeof(lastSavePeriod) - 1] = '\0';
        lastSaved = snapshot;
    }
};

struct RecordingEffects final : DrinkDetectorEffects {
    int reminderResets = 0;
    int drinkBeeps = 0;
    int drinkNotifications = 0;
    int drinkLogs = 0;
    int statusPublishes = 0;
    float lastPublishedTotal = 0.0f;
    uint32_t lastNotifiedCount = 0;
    char lastPublishedEvent[16] = {};
    char lastTimestamp[32] = {};

    void resetReminder() override { reminderResets++; }
    void playDrinkBeep() override { drinkBeeps++; }
    void notifyDrink(float, float, uint32_t drinkCount) override {
        drinkNotifications++;
        lastNotifiedCount = drinkCount;
    }
    void logDrink(const char* timestamp, float, float) override {
        drinkLogs++;
        std::strncpy(lastTimestamp, timestamp, sizeof(lastTimestamp) - 1);
        lastTimestamp[sizeof(lastTimestamp) - 1] = '\0';
    }
    void publishStatus(float totalMl, const char* event) override {
        statusPublishes++;
        lastPublishedTotal = totalMl;
        std::strncpy(lastPublishedEvent, event, sizeof(lastPublishedEvent) - 1);
        lastPublishedEvent[sizeof(lastPublishedEvent) - 1] = '\0';
    }
};

DrinkDetectorObservation sample(float weight, float stableWeight, bool stable) {
    DrinkDetectorObservation observation;
    observation.weightGrams = weight;
    observation.stableWeightGrams = stableWeight;
    observation.scaleStable = stable;
    return observation;
}

void initializeAtStableCup(DrinkDetectorCore& detector, uint32_t& nowMs,
                           float weight = 100.0f) {
    detector.update(sample(0.0f, 0.0f, false), nowMs++);
    detector.update(sample(weight, weight, false), nowMs++);
    detector.update(sample(weight, weight, true), nowMs++);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(DrinkDetectorState::CUP_STABLE),
                          static_cast<int>(detector.getState()));
}

}  // namespace

void setUp() {}
void tearDown() {}

void test_initial_cup_path_reaches_stable() {
    RecordingSink sink;
    DrinkDetectorCore detector;
    detector.init(DrinkDetectorConfig{}, &sink);
    uint32_t nowMs = 0;

    initializeAtStableCup(detector, nowMs);

    TEST_ASSERT_EQUAL_INT(0, sink.drinkEvents);
    TEST_ASSERT_EQUAL_INT(0, sink.refillEvents);
}

void test_weight_change_without_lift_does_not_create_event() {
    RecordingSink sink;
    DrinkDetectorCore detector;
    detector.init(DrinkDetectorConfig{}, &sink);
    uint32_t nowMs = 0;
    initializeAtStableCup(detector, nowMs, 250.0f);

    detector.update(sample(220.0f, 220.0f, false), nowMs++);
    detector.update(sample(220.0f, 220.0f, true), nowMs++);

    TEST_ASSERT_EQUAL_INT(static_cast<int>(DrinkDetectorState::CUP_STABLE),
                          static_cast<int>(detector.getState()));
    TEST_ASSERT_EQUAL_INT(0, sink.drinkEvents);
    TEST_ASSERT_EQUAL_INT(0, sink.refillEvents);
}

void test_lift_and_valid_delta_confirms_drink() {
    RecordingSink sink;
    DrinkDetectorCore detector;
    detector.init(DrinkDetectorConfig{}, &sink);
    uint32_t nowMs = 0;
    initializeAtStableCup(detector, nowMs, 250.0f);

    detector.update(sample(0.0f, 0.0f, false), nowMs++);
    detector.update(sample(200.0f, 200.0f, true), nowMs++);
    detector.update(sample(200.0f, 200.0f, true), nowMs++);

    TEST_ASSERT_EQUAL_INT(1, sink.drinkEvents);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 50.0f, sink.lastDrinkMl);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(DrinkDetectorState::DRINK_CONFIRMED),
                          static_cast<int>(detector.getState()));

    detector.update(sample(200.0f, 200.0f, true), nowMs++);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(DrinkDetectorState::CUP_STABLE),
                          static_cast<int>(detector.getState()));
}

void test_delta_above_maximum_is_ignored() {
    RecordingSink sink;
    DrinkDetectorCore detector;
    DrinkDetectorConfig config;
    config.minDrinkDeltaMl = 20.0f;
    config.maxDrinkDeltaMl = 100.0f;
    detector.init(config, &sink);
    uint32_t nowMs = 0;
    initializeAtStableCup(detector, nowMs, 250.0f);

    detector.update(sample(0.0f, 0.0f, false), nowMs++);
    detector.update(sample(120.0f, 120.0f, true), nowMs++);
    detector.update(sample(120.0f, 120.0f, true), nowMs++);

    TEST_ASSERT_EQUAL_INT(0, sink.drinkEvents);
    TEST_ASSERT_EQUAL_INT(0, sink.refillEvents);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(DrinkDetectorState::CUP_STABLE),
                          static_cast<int>(detector.getState()));
}

void test_delta_below_minimum_is_ignored() {
    RecordingSink sink;
    DrinkDetectorCore detector;
    detector.init(DrinkDetectorConfig{}, &sink);
    uint32_t nowMs = 0;
    initializeAtStableCup(detector, nowMs, 250.0f);

    detector.update(sample(0.0f, 0.0f, false), nowMs++);
    detector.update(sample(235.0f, 235.0f, true), nowMs++);
    detector.update(sample(235.0f, 235.0f, true), nowMs++);

    TEST_ASSERT_EQUAL_INT(0, sink.drinkEvents);
    TEST_ASSERT_EQUAL_INT(0, sink.refillEvents);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(DrinkDetectorState::CUP_STABLE),
                          static_cast<int>(detector.getState()));
}

void test_lift_and_increased_weight_reports_refill() {
    RecordingSink sink;
    DrinkDetectorCore detector;
    detector.init(DrinkDetectorConfig{}, &sink);
    uint32_t nowMs = 0;
    initializeAtStableCup(detector, nowMs, 150.0f);

    detector.update(sample(0.0f, 0.0f, false), nowMs++);
    detector.update(sample(200.0f, 200.0f, true), nowMs++);
    detector.update(sample(200.0f, 200.0f, true), nowMs++);

    TEST_ASSERT_EQUAL_INT(0, sink.drinkEvents);
    TEST_ASSERT_EQUAL_INT(1, sink.refillEvents);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 50.0f, sink.lastRefillMl);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(DrinkDetectorState::REFILL_DETECTED),
                          static_cast<int>(detector.getState()));
}

void test_lift_timeout_clears_pending_lift() {
    RecordingSink sink;
    DrinkDetectorCore detector;
    DrinkDetectorConfig config;
    config.liftTimeoutMs = 100;
    detector.init(config, &sink);
    uint32_t nowMs = 0;
    initializeAtStableCup(detector, nowMs, 250.0f);

    detector.update(sample(0.0f, 0.0f, false), 10);
    detector.update(sample(200.0f, 200.0f, true), 111);
    detector.update(sample(200.0f, 200.0f, true), 112);

    TEST_ASSERT_EQUAL_INT(0, sink.drinkEvents);
    TEST_ASSERT_EQUAL_INT(0, sink.refillEvents);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(DrinkDetectorState::CUP_STABLE),
                          static_cast<int>(detector.getState()));
}

void test_lift_timeout_handles_uint32_wraparound() {
    RecordingSink sink;
    DrinkDetectorCore detector;
    DrinkDetectorConfig config;
    config.liftTimeoutMs = 100;
    detector.init(config, &sink);
    uint32_t nowMs = 0;
    initializeAtStableCup(detector, nowMs, 250.0f);

    detector.update(sample(0.0f, 0.0f, false), UINT32_MAX - 15);
    detector.update(sample(200.0f, 200.0f, true), 64);
    detector.update(sample(200.0f, 200.0f, true), 65);

    TEST_ASSERT_EQUAL_INT(1, sink.drinkEvents);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 50.0f, sink.lastDrinkMl);
}

void test_lift_timeout_is_strictly_greater_than_boundary() {
    RecordingSink boundarySink;
    DrinkDetectorCore boundaryDetector;
    DrinkDetectorConfig config;
    config.liftTimeoutMs = 100;
    boundaryDetector.init(config, &boundarySink);
    uint32_t nowMs = 0;
    initializeAtStableCup(boundaryDetector, nowMs, 250.0f);

    boundaryDetector.update(sample(0.0f, 0.0f, false), 100);
    boundaryDetector.update(sample(200.0f, 200.0f, true), 200);
    boundaryDetector.update(sample(200.0f, 200.0f, true), 201);
    TEST_ASSERT_EQUAL_INT(1, boundarySink.drinkEvents);

    RecordingSink expiredSink;
    DrinkDetectorCore expiredDetector;
    expiredDetector.init(config, &expiredSink);
    nowMs = 0;
    initializeAtStableCup(expiredDetector, nowMs, 250.0f);
    expiredDetector.update(sample(0.0f, 0.0f, false), 100);
    expiredDetector.update(sample(200.0f, 200.0f, true), 201);
    expiredDetector.update(sample(200.0f, 200.0f, true), 202);
    TEST_ASSERT_EQUAL_INT(0, expiredSink.drinkEvents);
}

void test_event_handler_restores_and_dispatches_drink_effects() {
    RecordingPersistence persistence;
    persistence.loadStatus = DrinkCounterLoadStatus::CURRENT_PERIOD;
    std::strcpy(persistence.stored.period, "2026-07-13");
    persistence.stored.totalMl = 300.0f;
    persistence.stored.lastDrinkMl = 25.0f;
    persistence.stored.drinkCount = 3;
    RecordingEffects effects;
    DrinkDetectorEventHandler handler;
    handler.init(&persistence, &effects);

    TEST_ASSERT_EQUAL_INT(static_cast<int>(DrinkCounterLoadStatus::CURRENT_PERIOD),
                          static_cast<int>(handler.restore("2026-07-13")));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 300.0f, handler.getTodayTotalMl());
    TEST_ASSERT_EQUAL_UINT32(3, handler.getDrinkCountToday());

    handler.onDrinkConfirmed(50.0f, "2026-07-13", "2026-07-13T10:00:00");

    TEST_ASSERT_FLOAT_WITHIN(0.01f, 350.0f, handler.getTodayTotalMl());
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 50.0f, handler.getLastDrinkMl());
    TEST_ASSERT_EQUAL_UINT32(4, handler.getDrinkCountToday());
    TEST_ASSERT_EQUAL_INT(1, effects.reminderResets);
    TEST_ASSERT_EQUAL_INT(1, effects.drinkBeeps);
    TEST_ASSERT_EQUAL_INT(1, effects.drinkNotifications);
    TEST_ASSERT_EQUAL_INT(1, effects.drinkLogs);
    TEST_ASSERT_EQUAL_INT(1, effects.statusPublishes);
    TEST_ASSERT_EQUAL_UINT32(4, effects.lastNotifiedCount);
    TEST_ASSERT_EQUAL_STRING("drink", effects.lastPublishedEvent);
    TEST_ASSERT_EQUAL_STRING("2026-07-13T10:00:00", effects.lastTimestamp);
    TEST_ASSERT_EQUAL_INT(1, persistence.saveCalls);
    TEST_ASSERT_EQUAL_STRING("2026-07-13", persistence.lastSavePeriod);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 350.0f, persistence.lastSaved.totalMl);
}

void test_event_handler_previous_restore_and_reset_save() {
    RecordingPersistence persistence;
    persistence.loadStatus = DrinkCounterLoadStatus::PREVIOUS_PERIOD;
    std::strcpy(persistence.stored.period, "2026-07-12");
    persistence.stored.totalMl = 600.0f;
    persistence.stored.drinkCount = 5;
    RecordingEffects effects;
    DrinkDetectorEventHandler handler;
    handler.init(&persistence, &effects);

    TEST_ASSERT_EQUAL_INT(static_cast<int>(DrinkCounterLoadStatus::PREVIOUS_PERIOD),
                          static_cast<int>(handler.restore("2026-07-13")));
    TEST_ASSERT_EQUAL_STRING("2026-07-12", handler.getRestoredPeriod());
    TEST_ASSERT_EQUAL_INT(0, persistence.saveCalls);

    handler.resetDailyCounters("2026-07-13");

    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, handler.getTodayTotalMl());
    TEST_ASSERT_EQUAL_UINT32(0, handler.getDrinkCountToday());
    TEST_ASSERT_EQUAL_INT(1, persistence.saveCalls);
    TEST_ASSERT_EQUAL_STRING("2026-07-13", persistence.lastSavePeriod);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, persistence.lastSaved.totalMl);
}

void test_event_handler_empty_restore_initializes_persistence() {
    RecordingPersistence persistence;
    RecordingEffects effects;
    DrinkDetectorEventHandler handler;
    handler.init(&persistence, &effects);

    TEST_ASSERT_EQUAL_INT(static_cast<int>(DrinkCounterLoadStatus::EMPTY),
                          static_cast<int>(handler.restore("2026-07-13")));
    TEST_ASSERT_EQUAL_INT(1, persistence.saveCalls);
    TEST_ASSERT_EQUAL_STRING("2026-07-13", persistence.lastSavePeriod);
    TEST_ASSERT_EQUAL_UINT32(0, persistence.lastSaved.drinkCount);
}

void test_event_handler_load_failure_preserves_ram_counters() {
    RecordingPersistence persistence;
    RecordingEffects effects;
    DrinkDetectorEventHandler handler;
    handler.init(&persistence, &effects);
    handler.onDrinkConfirmed(40.0f, "", "boot+100ms");
    const int savesBefore = persistence.saveCalls;
    DrinkCounterSnapshot unavailable;

    TEST_ASSERT_EQUAL_INT(static_cast<int>(DrinkCounterLoadStatus::LOAD_FAILED),
                          static_cast<int>(handler.applyRestore(
                              DrinkCounterLoadStatus::LOAD_FAILED, unavailable,
                              "2026-07-13")));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 40.0f, handler.getTodayTotalMl());
    TEST_ASSERT_EQUAL_UINT32(1, handler.getDrinkCountToday());
    TEST_ASSERT_EQUAL_INT(savesBefore, persistence.saveCalls);
}

void test_event_handler_merges_pre_restore_snapshot() {
    RecordingPersistence persistence;
    RecordingEffects effects;
    DrinkDetectorEventHandler handler;
    handler.init(&persistence, &effects);
    DrinkCounterSnapshot persisted;
    std::strcpy(persisted.period, "2026-07-13");
    persisted.totalMl = 300.0f;
    persisted.lastDrinkMl = 100.0f;
    persisted.drinkCount = 3;
    handler.applyRestore(DrinkCounterLoadStatus::CURRENT_PERIOD, persisted, "2026-07-13");

    DrinkCounterSnapshot preSync;
    preSync.totalMl = 50.0f;
    preSync.lastDrinkMl = 50.0f;
    preSync.drinkCount = 1;
    handler.mergeSnapshot(preSync, "2026-07-13");

    TEST_ASSERT_FLOAT_WITHIN(0.01f, 350.0f, handler.getTodayTotalMl());
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 50.0f, handler.getLastDrinkMl());
    TEST_ASSERT_EQUAL_UINT32(4, handler.getDrinkCountToday());
    TEST_ASSERT_EQUAL_INT(1, persistence.saveCalls);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 350.0f, persistence.lastSaved.totalMl);
}

void test_event_handler_refill_only_publishes_status() {
    RecordingPersistence persistence;
    RecordingEffects effects;
    DrinkDetectorEventHandler handler;
    handler.init(&persistence, &effects);
    handler.onRefillDetected(100.0f);

    TEST_ASSERT_EQUAL_INT(1, effects.statusPublishes);
    TEST_ASSERT_EQUAL_STRING("refill", effects.lastPublishedEvent);
    TEST_ASSERT_EQUAL_INT(0, persistence.saveCalls);
    TEST_ASSERT_EQUAL_UINT32(0, handler.getDrinkCountToday());
}

void test_refill_above_drink_maximum_keeps_existing_refill_rule() {
    RecordingSink sink;
    DrinkDetectorCore detector;
    DrinkDetectorConfig config;
    config.maxDrinkDeltaMl = 100.0f;
    detector.init(config, &sink);
    uint32_t nowMs = 0;
    initializeAtStableCup(detector, nowMs, 150.0f);

    detector.update(sample(0.0f, 0.0f, false), nowMs++);
    detector.update(sample(400.0f, 400.0f, true), nowMs++);
    detector.update(sample(400.0f, 400.0f, true), nowMs++);

    TEST_ASSERT_EQUAL_INT(0, sink.drinkEvents);
    TEST_ASSERT_EQUAL_INT(1, sink.refillEvents);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 250.0f, sink.lastRefillMl);
}

void test_immediate_lift_after_drink_confirmed_tracks_next_drink() {
    RecordingSink sink;
    DrinkDetectorCore detector;
    detector.init(DrinkDetectorConfig{}, &sink);
    uint32_t nowMs = 0;
    initializeAtStableCup(detector, nowMs, 300.0f);

    detector.update(sample(0.0f, 0.0f, false), nowMs++);
    detector.update(sample(240.0f, 240.0f, true), nowMs++);
    detector.update(sample(240.0f, 240.0f, true), nowMs++);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(DrinkDetectorState::DRINK_CONFIRMED),
                          static_cast<int>(detector.getState()));

    detector.update(sample(0.0f, 0.0f, false), nowMs++);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(DrinkDetectorState::NO_CUP),
                          static_cast<int>(detector.getState()));

    detector.update(sample(190.0f, 190.0f, true), nowMs++);
    detector.update(sample(190.0f, 190.0f, true), nowMs++);
    TEST_ASSERT_EQUAL_INT(2, sink.drinkEvents);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 50.0f, sink.lastDrinkMl);
}

void test_immediate_instability_after_refill_preserves_reference_weight() {
    RecordingSink sink;
    DrinkDetectorCore detector;
    detector.init(DrinkDetectorConfig{}, &sink);
    uint32_t nowMs = 0;
    initializeAtStableCup(detector, nowMs, 150.0f);

    detector.update(sample(0.0f, 0.0f, false), nowMs++);
    detector.update(sample(260.0f, 260.0f, true), nowMs++);
    detector.update(sample(260.0f, 260.0f, true), nowMs++);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(DrinkDetectorState::REFILL_DETECTED),
                          static_cast<int>(detector.getState()));

    detector.update(sample(255.0f, 0.0f, false), nowMs++);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(DrinkDetectorState::POSSIBLE_DRINK),
                          static_cast<int>(detector.getState()));

    detector.update(sample(0.0f, 0.0f, false), nowMs++);
    detector.update(sample(210.0f, 210.0f, true), nowMs++);
    detector.update(sample(210.0f, 210.0f, true), nowMs++);
    TEST_ASSERT_EQUAL_INT(1, sink.drinkEvents);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 50.0f, sink.lastDrinkMl);
}


void test_nan_and_inf_weight_observations_do_not_poison_state() {
    RecordingSink sink;
    DrinkDetectorCore detector;
    detector.init(DrinkDetectorConfig{}, &sink);
    uint32_t nowMs = 0;
    initializeAtStableCup(detector, nowMs, 300.0f);

    const float nanVal = std::numeric_limits<float>::quiet_NaN();
    const float infVal = std::numeric_limits<float>::infinity();

    detector.update(sample(nanVal, nanVal, true), nowMs++);
    detector.update(sample(infVal, infVal, true), nowMs++);
    detector.update(sample(-infVal, -infVal, false), nowMs++);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(DrinkDetectorState::CUP_STABLE),
                          static_cast<int>(detector.getState()));

    // Subsequent real lift + drink still uses the unpoisoned 300g reference.
    detector.update(sample(0.0f, 0.0f, false), nowMs++);
    detector.update(sample(240.0f, 240.0f, true), nowMs++);
    detector.update(sample(240.0f, 240.0f, true), nowMs++);
    TEST_ASSERT_EQUAL_INT(1, sink.drinkEvents);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 60.0f, sink.lastDrinkMl);
}

void test_nan_stable_weight_during_settlement_preserves_reference() {
    RecordingSink sink;
    DrinkDetectorCore detector;
    detector.init(DrinkDetectorConfig{}, &sink);
    uint32_t nowMs = 0;
    initializeAtStableCup(detector, nowMs, 300.0f);

    detector.update(sample(0.0f, 0.0f, false), nowMs++);
    detector.update(sample(250.0f, std::numeric_limits<float>::quiet_NaN(), true), nowMs++);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(DrinkDetectorState::NO_CUP),
                          static_cast<int>(detector.getState()));

    detector.update(sample(250.0f, 250.0f, false), nowMs++);
    detector.update(sample(250.0f, std::numeric_limits<float>::infinity(), true), nowMs++);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(DrinkDetectorState::CUP_UNSTABLE),
                          static_cast<int>(detector.getState()));

    detector.update(sample(250.0f, 250.0f, true), nowMs++);
    TEST_ASSERT_EQUAL_INT(1, sink.drinkEvents);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 50.0f, sink.lastDrinkMl);
}

void test_invalid_config_is_sanitized_on_init() {
    RecordingSink sink;
    DrinkDetectorCore detector;
    DrinkDetectorConfig bad;
    bad.cupPresentThresholdGram = std::numeric_limits<float>::quiet_NaN();
    bad.minDrinkDeltaMl = 120.0f;
    bad.maxDrinkDeltaMl = 50.0f;
    detector.init(bad, &sink);
    uint32_t nowMs = 0;
    initializeAtStableCup(detector, nowMs, 350.0f);

    detector.update(sample(0.0f, 0.0f, false), nowMs++);
    detector.update(sample(200.0f, 200.0f, true), nowMs++);
    detector.update(sample(200.0f, 200.0f, true), nowMs++);
    TEST_ASSERT_EQUAL_INT(1, sink.drinkEvents);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 150.0f, sink.lastDrinkMl);
}

void test_event_handler_ignores_non_finite_and_non_positive_drink() {
    RecordingPersistence persistence;
    RecordingEffects effects;
    DrinkDetectorEventHandler handler;
    handler.init(&persistence, &effects);

    handler.onDrinkConfirmed(std::numeric_limits<float>::quiet_NaN(), "2026-07-13", "2026-07-13T10:00:00");
    handler.onDrinkConfirmed(std::numeric_limits<float>::infinity(), "2026-07-13", "2026-07-13T10:00:01");
    handler.onDrinkConfirmed(0.0f, "2026-07-13", "2026-07-13T10:00:02");
    handler.onDrinkConfirmed(-25.0f, "2026-07-13", "2026-07-13T10:00:03");

    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, handler.getTodayTotalMl());
    TEST_ASSERT_EQUAL_UINT32(0, handler.getDrinkCountToday());
    TEST_ASSERT_EQUAL_INT(0, effects.drinkLogs);
    TEST_ASSERT_EQUAL_INT(0, persistence.saveCalls);
}

void test_event_handler_sanitizes_corrupted_restore_and_merge_snapshots() {
    RecordingPersistence persistence;
    RecordingEffects effects;
    DrinkDetectorEventHandler handler;
    handler.init(&persistence, &effects);

    DrinkCounterSnapshot corrupted;
    std::strcpy(corrupted.period, "2026-07-13");
    corrupted.totalMl = std::numeric_limits<float>::quiet_NaN();
    corrupted.lastDrinkMl = -10.0f;
    corrupted.drinkCount = 2;
    handler.applyRestore(DrinkCounterLoadStatus::CURRENT_PERIOD, corrupted, "2026-07-13");
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, handler.getTodayTotalMl());
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, handler.getLastDrinkMl());

    DrinkCounterSnapshot badMerge;
    badMerge.totalMl = std::numeric_limits<float>::infinity();
    badMerge.lastDrinkMl = std::numeric_limits<float>::quiet_NaN();
    badMerge.drinkCount = 0;
    handler.mergeSnapshot(badMerge, "2026-07-13");
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, handler.getTodayTotalMl());
    TEST_ASSERT_EQUAL_INT(0, persistence.saveCalls);
}

void test_extreme_sensor_jitter_recovery_still_detects_subsequent_drink() {
    RecordingSink sink;
    DrinkDetectorCore detector;
    detector.init(DrinkDetectorConfig{}, &sink);
    uint32_t nowMs = 0;
    initializeAtStableCup(detector, nowMs, 300.0f);

    // Rapid jitter above/below threshold without settling.
    for (int i = 0; i < 10; ++i) {
        detector.update(sample(20.0f, 0.0f, false), nowMs++);
        detector.update(sample(280.0f, 280.0f, false), nowMs++);
    }
    // Finally settles after lift at 240g -> 60ml drink from original 300g baseline.
    detector.update(sample(240.0f, 240.0f, true), nowMs++);
    TEST_ASSERT_EQUAL_INT(1, sink.drinkEvents);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 60.0f, sink.lastDrinkMl);
}


void test_extreme_float_subtraction_overflow_does_not_emit_false_event() {
    DrinkDetectorCore detector;
    RecordingSink sink;
    DrinkDetectorConfig cfg;
    detector.init(cfg, &sink);

    // Establish huge finite reference weight.
    const float huge = std::numeric_limits<float>::max() * 0.75f;
    detector.update(sample(huge, huge, true), 100);
    detector.update(sample(huge, huge, true), 200);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(DrinkDetectorState::CUP_STABLE),
                          static_cast<int>(detector.getState()));

    // Lift and return with finite extreme weight where difference overflows float to +inf.
    detector.update(sample(0.0f, 0.0f, true), 300);
    detector.update(sample(huge, huge, false), 400);
    detector.update(sample(huge, -huge, true), 500);
    TEST_ASSERT_EQUAL_INT(0, sink.drinkEvents);
    TEST_ASSERT_EQUAL_INT(0, sink.refillEvents);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(DrinkDetectorState::CUP_STABLE),
                          static_cast<int>(detector.getState()));
}

void test_extreme_float_refill_overflow_does_not_emit_false_event() {
    DrinkDetectorCore detector;
    RecordingSink sink;
    DrinkDetectorConfig cfg;
    detector.init(cfg, &sink);

    // Establish huge negative finite reference weight so returning at +huge overflows refillDelta to +inf.
    const float huge = std::numeric_limits<float>::max() * 0.75f;
    detector.update(sample(huge, -huge, true), 100);
    detector.update(sample(huge, -huge, true), 200);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(DrinkDetectorState::CUP_STABLE),
                          static_cast<int>(detector.getState()));

    detector.update(sample(0.0f, 0.0f, true), 300);
    detector.update(sample(huge, huge, false), 400);
    detector.update(sample(huge, huge, true), 500);
    TEST_ASSERT_EQUAL_INT(0, sink.drinkEvents);
    TEST_ASSERT_EQUAL_INT(0, sink.refillEvents);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(DrinkDetectorState::CUP_STABLE),
                          static_cast<int>(detector.getState()));
}

void test_deterministic_full_day_replay_multi_segment_series() {
    struct Step {
        uint32_t nowMs;
        float weightG;
        float stableG;
        bool stable;
        DrinkDetectorState expectedState;
    };

    const Step trace[] = {
        // Segment 1: idle -> cup placed (450g) -> settles.
        {1000,   0.0f,   0.0f, true,  DrinkDetectorState::NO_CUP},
        {1200, 450.0f, 450.0f, false, DrinkDetectorState::CUP_UNSTABLE},
        {2500, 450.0f, 450.0f, true,  DrinkDetectorState::CUP_STABLE},

        // Segment 2: lift -> drink 120ml (450g -> 330g) -> put back & settle.
        {5000,  10.0f,  10.0f, false, DrinkDetectorState::NO_CUP},
        {6500, 332.0f, 332.0f, false, DrinkDetectorState::CUP_UNSTABLE},
        {8000, 330.0f, 330.0f, true,  DrinkDetectorState::DRINK_CONFIRMED},
        {8500, 330.0f, 330.0f, true,  DrinkDetectorState::CUP_STABLE},

        // Segment 3: abnormal NaN/Inf spike & micro-jitter on table (no lift, no event).
        {9000, std::numeric_limits<float>::quiet_NaN(), 330.0f, true, DrinkDetectorState::CUP_STABLE},
        {9100, std::numeric_limits<float>::infinity(),  330.0f, true, DrinkDetectorState::CUP_STABLE},
        {9200, 331.0f, 331.0f, false, DrinkDetectorState::POSSIBLE_DRINK},
        {9800, 329.0f, 329.0f, true,  DrinkDetectorState::CUP_STABLE},

        // Segment 4: lift -> tiny sip 8ml (< minDrinkDeltaMl=20) -> ignored, ref updated to 321g.
        {12000,   5.0f,   5.0f, false, DrinkDetectorState::NO_CUP},
        {13000, 321.0f, 321.0f, false, DrinkDetectorState::CUP_UNSTABLE},
        {14500, 321.0f, 321.0f, true,  DrinkDetectorState::CUP_STABLE},

        // Segment 5: lift -> refill +280g (321g -> 601g) -> REFILL_DETECTED.
        {20000,   0.0f,   0.0f, true,  DrinkDetectorState::NO_CUP},
        {23000, 601.0f, 601.0f, false, DrinkDetectorState::CUP_UNSTABLE},
        {25000, 601.0f, 601.0f, true,  DrinkDetectorState::REFILL_DETECTED},
        {25500, 601.0f, 601.0f, true,  DrinkDetectorState::CUP_STABLE},

        // Segment 6: lift -> second drink 210ml (601g -> 391g) -> DRINK_CONFIRMED.
        {30000,  20.0f,  20.0f, false, DrinkDetectorState::NO_CUP},
        {32000, 391.0f, 391.0f, false, DrinkDetectorState::CUP_UNSTABLE},
        {34000, 391.0f, 391.0f, true,  DrinkDetectorState::DRINK_CONFIRMED},

        // Segment 7: immediate lift right from DRINK_CONFIRMED -> timeout (>120s) -> return at 200g (no drink).
        {35000,   0.0f,   0.0f, true,  DrinkDetectorState::NO_CUP},
        {160000,  0.0f,   0.0f, true,  DrinkDetectorState::NO_CUP},
        {161000, 200.0f, 200.0f, false, DrinkDetectorState::CUP_UNSTABLE},
        {162500, 200.0f, 200.0f, true,  DrinkDetectorState::CUP_STABLE},
    };

    struct RunResult {
        int drinks = 0;
        int refills = 0;
        float totalMl = 0.0f;
        float lastDrinkMl = 0.0f;
        uint32_t handlerCount = 0;
    };

    auto executeReplay = [&](RunResult& out) {
        DrinkDetectorCore detector;
        DrinkDetectorEventHandler handler;
        RecordingPersistence persistence;
        RecordingEffects effects;
        handler.init(&persistence, &effects);
        handler.restore("2027-01-02");

        struct Bridge : DrinkDetectorEventSink {
            DrinkDetectorEventHandler* handler = nullptr;
            int drinks = 0;
            int refills = 0;
            void onDrinkConfirmed(float amountMl) override {
                ++drinks;
                handler->onDrinkConfirmed(amountMl, "2027-01-02", "2027-01-02T10:00:00+08:00");
            }
            void onRefillDetected(float amountMl) override {
                ++refills;
                handler->onRefillDetected(amountMl);
            }
        } bridge;
        bridge.handler = &handler;

        DrinkDetectorConfig cfg;
        detector.init(cfg, &bridge);
        for (const auto& step : trace) {
            detector.update(sample(step.weightG, step.stableG, step.stable), step.nowMs);
            TEST_ASSERT_EQUAL_INT(static_cast<int>(step.expectedState),
                                  static_cast<int>(detector.getState()));
        }
        out = {
            bridge.drinks,
            bridge.refills,
            handler.getTodayTotalMl(),
            handler.getLastDrinkMl(),
            handler.getDrinkCountToday()
        };
    };

    RunResult run1;
    RunResult run2;
    executeReplay(run1);
    executeReplay(run2);

    TEST_ASSERT_EQUAL_INT(2, run1.drinks);
    TEST_ASSERT_EQUAL_INT(1, run1.refills);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 330.0f, run1.totalMl);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 210.0f, run1.lastDrinkMl);
    TEST_ASSERT_EQUAL_UINT32(2u, run1.handlerCount);

    // 100% deterministic across independent replays.
    TEST_ASSERT_EQUAL_INT(run1.drinks, run2.drinks);
    TEST_ASSERT_EQUAL_INT(run1.refills, run2.refills);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, run1.totalMl, run2.totalMl);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, run1.lastDrinkMl, run2.lastDrinkMl);
    TEST_ASSERT_EQUAL_UINT32(run1.handlerCount, run2.handlerCount);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_initial_cup_path_reaches_stable);
    RUN_TEST(test_weight_change_without_lift_does_not_create_event);
    RUN_TEST(test_lift_and_valid_delta_confirms_drink);
    RUN_TEST(test_delta_above_maximum_is_ignored);
    RUN_TEST(test_delta_below_minimum_is_ignored);
    RUN_TEST(test_lift_and_increased_weight_reports_refill);
    RUN_TEST(test_lift_timeout_clears_pending_lift);
    RUN_TEST(test_lift_timeout_handles_uint32_wraparound);
    RUN_TEST(test_lift_timeout_is_strictly_greater_than_boundary);
    RUN_TEST(test_event_handler_restores_and_dispatches_drink_effects);
    RUN_TEST(test_event_handler_previous_restore_and_reset_save);
    RUN_TEST(test_event_handler_empty_restore_initializes_persistence);
    RUN_TEST(test_event_handler_load_failure_preserves_ram_counters);
    RUN_TEST(test_event_handler_merges_pre_restore_snapshot);
    RUN_TEST(test_event_handler_refill_only_publishes_status);
    RUN_TEST(test_refill_above_drink_maximum_keeps_existing_refill_rule);
    RUN_TEST(test_immediate_lift_after_drink_confirmed_tracks_next_drink);
    RUN_TEST(test_immediate_instability_after_refill_preserves_reference_weight);
    RUN_TEST(test_nan_and_inf_weight_observations_do_not_poison_state);
    RUN_TEST(test_nan_stable_weight_during_settlement_preserves_reference);
    RUN_TEST(test_invalid_config_is_sanitized_on_init);
    RUN_TEST(test_event_handler_ignores_non_finite_and_non_positive_drink);
    RUN_TEST(test_event_handler_sanitizes_corrupted_restore_and_merge_snapshots);
    RUN_TEST(test_extreme_sensor_jitter_recovery_still_detects_subsequent_drink);
    RUN_TEST(test_extreme_float_subtraction_overflow_does_not_emit_false_event);
    RUN_TEST(test_extreme_float_refill_overflow_does_not_emit_false_event);
    RUN_TEST(test_deterministic_full_day_replay_multi_segment_series);
    return UNITY_END();
}

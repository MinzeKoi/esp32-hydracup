#include <unity.h>

#include "ReminderCore.h"

void setUp() {}
void tearDown() {}

namespace {

void test_waits_for_stable_cup_before_starting() {
    ReminderCore core;
    core.init(60000, true, 1000);

    core.update(61000, false);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(ReminderState::WAITING_FOR_CUP),
                          static_cast<int>(core.state()));
    TEST_ASSERT_EQUAL_UINT32(0, core.remainingMs(61000));

    core.update(62000, true);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(ReminderState::COUNTING),
                          static_cast<int>(core.state()));
    TEST_ASSERT_EQUAL_UINT32(60000, core.remainingMs(62000));
}

void test_cup_away_pauses_and_return_resumes_remaining_time() {
    ReminderCore core;
    core.init(60000, true, 0);
    core.update(1000, true);
    core.update(21000, true);
    core.update(22000, false);

    TEST_ASSERT_EQUAL_INT(static_cast<int>(ReminderState::PAUSED_CUP_AWAY),
                          static_cast<int>(core.state()));
    TEST_ASSERT_EQUAL_UINT32(39000, core.remainingMs(122000));

    core.update(222000, true);
    core.update(260999, true);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(ReminderState::COUNTING),
                          static_cast<int>(core.state()));
    core.update(261000, true);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(ReminderState::ALERTED),
                          static_cast<int>(core.state()));
    TEST_ASSERT_TRUE(core.consumeAlertStarted());
    TEST_ASSERT_FALSE(core.consumeAlertStarted());
}

void test_alert_remains_until_valid_drink() {
    ReminderCore core;
    core.init(10000, true, 0);
    core.update(100, true);
    core.update(10100, true);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(ReminderState::ALERTED),
                          static_cast<int>(core.state()));

    core.update(600000, false);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(ReminderState::ALERTED),
                          static_cast<int>(core.state()));

    core.onDrinkConfirmed(601000, true);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(ReminderState::COUNTING),
                          static_cast<int>(core.state()));
    TEST_ASSERT_EQUAL_UINT32(10000, core.remainingMs(601000));
}

void test_refill_or_invalid_delta_cannot_reset_core() {
    ReminderCore core;
    core.init(10000, true, 0);
    core.update(100, true);
    core.update(5100, true);

    // ReminderCore deliberately exposes no refill/weight-change reset API.
    core.update(10100, true);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(ReminderState::ALERTED),
                          static_cast<int>(core.state()));
}

void test_snooze_counts_only_stable_cup_time() {
    ReminderCore core;
    core.init(60000, true, 0);
    core.update(100, true);
    core.update(60100, true);
    core.snooze(20000, 61000, true);

    core.update(71000, true);
    core.update(72000, false);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(ReminderState::PAUSED_CUP_AWAY),
                          static_cast<int>(core.state()));
    TEST_ASSERT_EQUAL_UINT32(9000, core.remainingMs(172000));

    core.update(180000, true);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(ReminderState::SNOOZED),
                          static_cast<int>(core.state()));
    core.update(189000, true);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(ReminderState::ALERTED),
                          static_cast<int>(core.state()));
}

void test_pause_today_requires_explicit_resume() {
    ReminderCore core;
    core.init(60000, true, 0);
    core.update(100, true);
    core.setPausedToday(true, 1000, true);
    core.update(1000000, true);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(ReminderState::PAUSED_TODAY),
                          static_cast<int>(core.state()));

    core.setPausedToday(false, 1000001, true);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(ReminderState::COUNTING),
                          static_cast<int>(core.state()));
    TEST_ASSERT_EQUAL_UINT32(60000, core.remainingMs(1000001));
}

void test_pause_today_survives_interval_and_enable_updates() {
    ReminderCore core;
    core.init(60000, true, 0);
    core.update(100, true);
    core.setPausedToday(true, 1000, true);
    core.setIntervalMs(120000, 2000, true);
    core.setEnabled(true, 3000);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(ReminderState::PAUSED_TODAY),
                          static_cast<int>(core.state()));
}

void test_cup_away_at_expiry_waits_for_stable_return() {
    ReminderCore core;
    core.init(10000, true, 0);
    core.update(100, true);
    core.update(10100, false);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(ReminderState::PAUSED_CUP_AWAY),
                          static_cast<int>(core.state()));
    core.update(20000, true);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(ReminderState::COUNTING),
                          static_cast<int>(core.state()));
    core.update(20001, true);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(ReminderState::ALERTED),
                          static_cast<int>(core.state()));
}

void test_pause_today_survives_disabled_state_and_drink() {
    ReminderCore core;
    core.init(60000, false, 0);
    core.setPausedToday(true, 1, true);
    TEST_ASSERT_EQUAL(ReminderState::DISABLED, core.state());
    core.setEnabled(true, 2);
    TEST_ASSERT_EQUAL(ReminderState::PAUSED_TODAY, core.state());
    core.onDrinkConfirmed(3, true);
    TEST_ASSERT_EQUAL(ReminderState::PAUSED_TODAY, core.state());
    core.setEnabled(false, 4);
    core.setEnabled(true, 5);
    TEST_ASSERT_EQUAL(ReminderState::PAUSED_TODAY, core.state());
    core.setPausedToday(false, 6, true);
    TEST_ASSERT_EQUAL(ReminderState::COUNTING, core.state());
}

void test_wraparound_elapsed_is_supported() {
    ReminderCore core;
    core.init(1000, true, 0xFFFFFF00u);
    core.update(0xFFFFFF00u, true);
    core.update(0x000002E8u, true);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(ReminderState::ALERTED),
                          static_cast<int>(core.state()));
}


void test_zero_interval_and_zero_snooze_guards() {
    ReminderCore core;
    core.init(0, true, 100);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(ReminderState::DISABLED),
                          static_cast<int>(core.state()));
    core.update(200, true);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(ReminderState::DISABLED),
                          static_cast<int>(core.state()));

    core.init(60000, true, 0);
    core.update(100, true);
    core.snooze(0, 200, true);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(ReminderState::COUNTING),
                          static_cast<int>(core.state()));
}

void test_remaining_ms_handles_uint32_wraparound_without_underflow() {
    ReminderCore core;
    core.init(5000, true, 0xFFFFF000u);
    core.update(0xFFFFF000u, true);
    TEST_ASSERT_EQUAL_UINT32(3000, core.remainingMs(0xFFFFF000u + 2000u));
    // Across 32-bit wraparound: elapsed = 0x00000388 - 0xFFFFF000 = 0x1388 = 5000ms.
    TEST_ASSERT_EQUAL_UINT32(0, core.remainingMs(0x00000388u));
}


void test_deterministic_reminder_lifecycle_replay() {
    auto runScenario = [](uint32_t& outRem) {
        ReminderCore core;
        core.init(60000, true, 1000);
        // 1. Wait for stable cup.
        core.update(2000, false);
        TEST_ASSERT_EQUAL_INT(static_cast<int>(ReminderState::WAITING_FOR_CUP),
                              static_cast<int>(core.state()));
        // 2. Cup arrives and stabilizes -> starts 60s countdown.
        core.update(5000, true);
        TEST_ASSERT_EQUAL_INT(static_cast<int>(ReminderState::COUNTING),
                              static_cast<int>(core.state()));
        TEST_ASSERT_EQUAL_UINT32(60000u, core.remainingMs(5000));
        // 3. 25s elapse -> 35s left -> cup lifted (paused).
        core.update(30000, false);
        TEST_ASSERT_EQUAL_INT(static_cast<int>(ReminderState::PAUSED_CUP_AWAY),
                              static_cast<int>(core.state()));
        TEST_ASSERT_EQUAL_UINT32(35000u, core.remainingMs(45000));
        // 4. Cup returns at 50s -> resumes 35s -> expires at 85s -> ALERTED.
        core.update(50000, true);
        core.update(85000, true);
        TEST_ASSERT_EQUAL_INT(static_cast<int>(ReminderState::ALERTED),
                              static_cast<int>(core.state()));
        TEST_ASSERT_TRUE(core.consumeAlertStarted());
        TEST_ASSERT_FALSE(core.consumeAlertStarted());
        // 5. Snooze 15s -> cup away -> cup returns -> expires -> ALERTED again.
        core.snooze(15000, 86000, true);
        TEST_ASSERT_EQUAL_INT(static_cast<int>(ReminderState::SNOOZED),
                              static_cast<int>(core.state()));
        core.update(91000, false);
        TEST_ASSERT_EQUAL_UINT32(10000u, core.remainingMs(100000));
        core.update(100000, true);
        core.update(110000, true);
        TEST_ASSERT_EQUAL_INT(static_cast<int>(ReminderState::ALERTED),
                              static_cast<int>(core.state()));
        TEST_ASSERT_TRUE(core.consumeAlertStarted());
        // 6. Drink confirmed -> resets to fresh 60s countdown.
        core.onDrinkConfirmed(111000, true);
        TEST_ASSERT_EQUAL_INT(static_cast<int>(ReminderState::COUNTING),
                              static_cast<int>(core.state()));
        TEST_ASSERT_EQUAL_UINT32(60000u, core.remainingMs(111000));
        // 7. Pause today -> remains paused even after cup moves -> resume next day.
        core.setPausedToday(true, 120000, true);
        core.update(130000, false);
        TEST_ASSERT_EQUAL_INT(static_cast<int>(ReminderState::PAUSED_TODAY),
                              static_cast<int>(core.state()));
        core.setPausedToday(false, 200000, true);
        TEST_ASSERT_EQUAL_INT(static_cast<int>(ReminderState::COUNTING),
                              static_cast<int>(core.state()));
        outRem = core.remainingMs(210000);
    };

    uint32_t rem1 = 0;
    uint32_t rem2 = 0;
    runScenario(rem1);
    runScenario(rem2);
    TEST_ASSERT_EQUAL_UINT32(50000u, rem1);
    TEST_ASSERT_EQUAL_UINT32(rem1, rem2);
}

}  // namespace

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_waits_for_stable_cup_before_starting);
    RUN_TEST(test_cup_away_pauses_and_return_resumes_remaining_time);
    RUN_TEST(test_alert_remains_until_valid_drink);
    RUN_TEST(test_refill_or_invalid_delta_cannot_reset_core);
    RUN_TEST(test_snooze_counts_only_stable_cup_time);
    RUN_TEST(test_pause_today_requires_explicit_resume);
    RUN_TEST(test_pause_today_survives_interval_and_enable_updates);
    RUN_TEST(test_cup_away_at_expiry_waits_for_stable_return);
    RUN_TEST(test_pause_today_survives_disabled_state_and_drink);
    RUN_TEST(test_wraparound_elapsed_is_supported);
    RUN_TEST(test_zero_interval_and_zero_snooze_guards);
    RUN_TEST(test_remaining_ms_handles_uint32_wraparound_without_underflow);
    RUN_TEST(test_deterministic_reminder_lifecycle_replay);
    return UNITY_END();
}

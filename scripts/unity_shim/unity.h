#pragma once

// Minimal zero-dependency Unity-compatible test shim for standalone host-side CI
// when PlatformIO's Unity package is not installed. PlatformIO (`pio test -e native`)
// continues to use its own Unity package untouched.

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

extern void setUp(void);
extern void tearDown(void);

namespace unity_shim {
inline int g_tests_run = 0;
inline int g_tests_failed = 0;
inline bool g_current_failed = false;
inline const char* g_current_test = "";

inline void fail(const char* file, int line, const char* msg) {
    if (!g_current_failed) {
        std::fprintf(stderr, "%s:%d:%s:FAIL: %s\n", file, line, g_current_test, msg);
        g_current_failed = true;
    }
}
}  // namespace unity_shim

#define UNITY_BEGIN() \
    do { \
        unity_shim::g_tests_run = 0; \
        unity_shim::g_tests_failed = 0; \
    } while (0)

#define RUN_TEST(func) \
    do { \
        unity_shim::g_tests_run++; \
        unity_shim::g_current_failed = false; \
        unity_shim::g_current_test = #func; \
        setUp(); \
        func(); \
        tearDown(); \
        if (unity_shim::g_current_failed) { \
            unity_shim::g_tests_failed++; \
        } else { \
            std::printf("%s:PASS\n", #func); \
        } \
    } while (0)

#define UNITY_END() \
    ([&]() -> int { \
        std::printf("-----------------------\n%d Tests %d Failures 0 Ignored\n%s\n", \
                    unity_shim::g_tests_run, unity_shim::g_tests_failed, \
                    unity_shim::g_tests_failed == 0 ? "OK" : "FAIL"); \
        return unity_shim::g_tests_failed == 0 ? 0 : 1; \
    }())

#define TEST_ASSERT_TRUE(cond) \
    do { if (!(cond)) { unity_shim::fail(__FILE__, __LINE__, "Expected TRUE: " #cond); return; } } while (0)

#define TEST_ASSERT_FALSE(cond) \
    do { if ((cond)) { unity_shim::fail(__FILE__, __LINE__, "Expected FALSE: " #cond); return; } } while (0)

#define TEST_ASSERT_EQUAL(expected, actual) \
    do { if (!((expected) == (actual))) { unity_shim::fail(__FILE__, __LINE__, "Values not equal"); return; } } while (0)

#define TEST_ASSERT_EQUAL_INT(expected, actual) \
    do { \
        const int _e = (expected); \
        const int _a = (actual); \
        if (_e != _a) { \
            char _buf[128]; \
            std::snprintf(_buf, sizeof(_buf), "Expected %d Was %d", _e, _a); \
            unity_shim::fail(__FILE__, __LINE__, _buf); \
            return; \
        } \
    } while (0)

#define TEST_ASSERT_EQUAL_UINT32(expected, actual) \
    do { \
        const uint32_t _e = static_cast<uint32_t>(expected); \
        const uint32_t _a = static_cast<uint32_t>(actual); \
        if (_e != _a) { \
            char _buf[128]; \
            std::snprintf(_buf, sizeof(_buf), "Expected %u Was %u", _e, _a); \
            unity_shim::fail(__FILE__, __LINE__, _buf); \
            return; \
        } \
    } while (0)

#define TEST_ASSERT_FLOAT_WITHIN(delta, expected, actual) \
    do { \
        const float _d = std::fabs(static_cast<float>(delta)); \
        const float _e = static_cast<float>(expected); \
        const float _a = static_cast<float>(actual); \
        if (!std::isfinite(_a) || std::fabs(_a - _e) > _d) { \
            char _buf[128]; \
            std::snprintf(_buf, sizeof(_buf), "Expected %.4f (+/- %.4f) Was %.4f", _e, _d, _a); \
            unity_shim::fail(__FILE__, __LINE__, _buf); \
            return; \
        } \
    } while (0)

#define TEST_ASSERT_EQUAL_STRING(expected, actual) \
    do { \
        const char* _e = (expected); \
        const char* _a = (actual); \
        if (!_e || !_a || std::strcmp(_e, _a) != 0) { \
            char _buf[256]; \
            std::snprintf(_buf, sizeof(_buf), "Expected '%s' Was '%s'", _e ? _e : "(null)", _a ? _a : "(null)"); \
            unity_shim::fail(__FILE__, __LINE__, _buf); \
            return; \
        } \
    } while (0)

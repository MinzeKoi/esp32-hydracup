#include <unity.h>

#include <cmath>
#include <string>

#include "HttpValidation.h"

void setUp() {}
void tearDown() {}

namespace {

void test_valid_log_months_are_accepted() {
    TEST_ASSERT_TRUE(http_is_valid_log_month("unsynced"));
    TEST_ASSERT_TRUE(http_is_valid_log_month("2025-01"));
    TEST_ASSERT_TRUE(http_is_valid_log_month("2026-09"));
    TEST_ASSERT_TRUE(http_is_valid_log_month("2026-10"));
    TEST_ASSERT_TRUE(http_is_valid_log_month("2026-12"));
}

void test_invalid_log_months_and_path_traversal_are_rejected() {
    TEST_ASSERT_FALSE(http_is_valid_log_month(""));
    TEST_ASSERT_FALSE(http_is_valid_log_month("2026-00"));
    TEST_ASSERT_FALSE(http_is_valid_log_month("2026-13"));
    TEST_ASSERT_FALSE(http_is_valid_log_month("2026-19"));
    TEST_ASSERT_FALSE(http_is_valid_log_month("2026-1"));
    TEST_ASSERT_FALSE(http_is_valid_log_month("2026-011"));
    TEST_ASSERT_FALSE(http_is_valid_log_month("../.-01"));
    TEST_ASSERT_FALSE(http_is_valid_log_month("abcd-05"));
    TEST_ASSERT_FALSE(http_is_valid_log_month("2026/05"));
}

void test_cloud_origin_normalization_accepts_valid_https_origins() {
    std::string out;
    TEST_ASSERT_TRUE(http_normalize_cloud_origin("", out));
    TEST_ASSERT_EQUAL_STRING("", out.c_str());

    TEST_ASSERT_TRUE(http_normalize_cloud_origin("  https://" "hydracup.example.com///  ", out));
    TEST_ASSERT_EQUAL_STRING("https://" "hydracup.example.com", out.c_str());

    TEST_ASSERT_TRUE(http_normalize_cloud_origin("https://" "sync.example.com:8443/", out));
    TEST_ASSERT_EQUAL_STRING("https://" "sync.example.com:8443", out.c_str());
}

void test_cloud_origin_normalization_rejects_invalid_inputs() {
    std::string out;
    TEST_ASSERT_FALSE(http_normalize_cloud_origin("http://" "hydracup.example.com", out));
    TEST_ASSERT_FALSE(http_normalize_cloud_origin("https://", out));
    TEST_ASSERT_FALSE(http_normalize_cloud_origin("https://" "example.com/path", out));
    TEST_ASSERT_FALSE(http_normalize_cloud_origin("https://" "user@example.com", out));
    TEST_ASSERT_FALSE(http_normalize_cloud_origin("https://" "example.com:0", out));
    TEST_ASSERT_FALSE(http_normalize_cloud_origin("https://" "example.com:70000", out));
    TEST_ASSERT_FALSE(http_normalize_cloud_origin("https://" "-bad.example.com", out));
    TEST_ASSERT_FALSE(http_normalize_cloud_origin("https://" "bad..example.com", out));
}

void test_drink_delta_range_validation() {
    TEST_ASSERT_TRUE(http_is_valid_drink_delta_range(20.0f, 500.0f));
    TEST_ASSERT_TRUE(http_is_valid_drink_delta_range(50.0f, 50.0f));
    TEST_ASSERT_FALSE(http_is_valid_drink_delta_range(80.0f, 60.0f));
    TEST_ASSERT_FALSE(http_is_valid_drink_delta_range(0.0f, 100.0f));
    TEST_ASSERT_FALSE(http_is_valid_drink_delta_range(-10.0f, 100.0f));
    TEST_ASSERT_FALSE(http_is_valid_drink_delta_range(NAN, 100.0f));
}


void test_cloud_origin_port_and_length_boundaries() {
    std::string out;
    TEST_ASSERT_TRUE(http_normalize_cloud_origin("   ", out));
    TEST_ASSERT_EQUAL_STRING("", out.c_str());

    TEST_ASSERT_TRUE(http_normalize_cloud_origin("https://" "a.example.com:1", out));
    TEST_ASSERT_EQUAL_STRING("https://" "a.example.com:1", out.c_str());

    TEST_ASSERT_TRUE(http_normalize_cloud_origin("https://" "a-b.example.com:65535", out));
    TEST_ASSERT_EQUAL_STRING("https://" "a-b.example.com:65535", out.c_str());

    TEST_ASSERT_FALSE(http_normalize_cloud_origin("https://" "a.example.com:65536", out));
    TEST_ASSERT_FALSE(http_normalize_cloud_origin("https://" "a.example.com:", out));
    TEST_ASSERT_FALSE(http_normalize_cloud_origin("https://" "a.example.com:1:2", out));
    TEST_ASSERT_FALSE(http_normalize_cloud_origin("https://" "bad-.example.com", out));
    TEST_ASSERT_FALSE(http_normalize_cloud_origin("https://" + std::string(190, 'a') + ".com", out));
}

void test_drink_delta_range_handles_inf_and_negatives() {
    TEST_ASSERT_FALSE(http_is_valid_drink_delta_range(INFINITY, 100.0f));
    TEST_ASSERT_FALSE(http_is_valid_drink_delta_range(10.0f, INFINITY));
    TEST_ASSERT_FALSE(http_is_valid_drink_delta_range(-INFINITY, 100.0f));
    TEST_ASSERT_FALSE(http_is_valid_drink_delta_range(10.0f, NAN));
}


void test_cloud_origin_rejects_query_fragment_control_and_exact_limit() {
    std::string out;
    // Query, fragment, embedded whitespace, uppercase scheme, trailing dot.
    TEST_ASSERT_FALSE(http_normalize_cloud_origin("https://" "example.com?a=1", out));
    TEST_ASSERT_FALSE(http_normalize_cloud_origin("https://" "example.com#frag", out));
    TEST_ASSERT_FALSE(http_normalize_cloud_origin("https://" "exa mple.com", out));
    TEST_ASSERT_FALSE(http_normalize_cloud_origin("HTTPS://" "example.com", out));
    TEST_ASSERT_FALSE(http_normalize_cloud_origin("https://" "example.com.", out));
    TEST_ASSERT_FALSE(http_normalize_cloud_origin("https://" ".example.com", out));
    TEST_ASSERT_FALSE(http_normalize_cloud_origin("https://" "example.com:abc", out));
    TEST_ASSERT_FALSE(http_normalize_cloud_origin("https://" "example.com:-1", out));
    TEST_ASSERT_FALSE(http_normalize_cloud_origin("https://" "example.com\x01", out));
    TEST_ASSERT_FALSE(http_normalize_cloud_origin("https://" "exa\x01mple.com", out));
    TEST_ASSERT_FALSE(http_normalize_cloud_origin("https://" "example.com:44\x01", out));
    TEST_ASSERT_FALSE(http_normalize_cloud_origin("\x01https://" "example.com", out));
    TEST_ASSERT_FALSE(http_normalize_cloud_origin("https://" "example.com\nfoo", out));

    // Exact boundary: 191 chars allowed, 192 chars rejected.
    const std::string maxOk = "https://" + std::string(60, 'a') + "." +
                              std::string(60, 'b') + "." + std::string(57, 'c') + ".com";
    TEST_ASSERT_EQUAL_UINT32(191u, static_cast<uint32_t>(maxOk.size()));
    TEST_ASSERT_TRUE(http_normalize_cloud_origin(maxOk, out));
    TEST_ASSERT_EQUAL_STRING(maxOk.c_str(), out.c_str());

    const std::string tooLong = "https://" + std::string(60, 'a') + "." +
                                std::string(60, 'b') + "." + std::string(58, 'c') + ".com";
    TEST_ASSERT_EQUAL_UINT32(192u, static_cast<uint32_t>(tooLong.size()));
    TEST_ASSERT_FALSE(http_normalize_cloud_origin(tooLong, out));
}

}  // namespace

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_valid_log_months_are_accepted);
    RUN_TEST(test_invalid_log_months_and_path_traversal_are_rejected);
    RUN_TEST(test_cloud_origin_normalization_accepts_valid_https_origins);
    RUN_TEST(test_cloud_origin_normalization_rejects_invalid_inputs);
    RUN_TEST(test_drink_delta_range_validation);
    RUN_TEST(test_cloud_origin_port_and_length_boundaries);
    RUN_TEST(test_drink_delta_range_handles_inf_and_negatives);
    RUN_TEST(test_cloud_origin_rejects_query_fragment_control_and_exact_limit);
    return UNITY_END();
}

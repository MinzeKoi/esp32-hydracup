#pragma once

#include <string>

bool http_is_valid_log_month(const std::string& month);
bool http_normalize_cloud_origin(const std::string& input, std::string& output);
bool http_is_valid_drink_delta_range(float minMl, float maxMl);

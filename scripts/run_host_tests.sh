#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
CXX="${CXX:-g++}"
ENABLE_SANITIZERS="${ENABLE_SANITIZERS:-0}"
BUILD_DIR="$(mktemp -d)"
trap 'rm -rf "$BUILD_DIR"' EXIT

COMMON_FLAGS=(-std=c++17 -Wall -Wextra -Werror)
if [[ "$ENABLE_SANITIZERS" == "1" ]]; then
    COMMON_FLAGS+=(-fsanitize=address,undefined -fno-omit-frame-pointer -g)
fi

UNITY_SRCS=()
UNITY_INC=()
if [[ -n "${UNITY_DIR:-}" && -f "${UNITY_DIR}/unity.h" && -f "${UNITY_DIR}/unity.c" ]]; then
    UNITY_INC=(-I"${UNITY_DIR}")
    UNITY_SRCS=("${UNITY_DIR}/unity.c")
    echo "Using Unity from UNITY_DIR=${UNITY_DIR}"
elif [[ -f "${ROOT_DIR}/.pio/libdeps/native/Unity/src/unity.h" ]]; then
    UNITY_INC=(-I"${ROOT_DIR}/.pio/libdeps/native/Unity/src")
    UNITY_SRCS=("${ROOT_DIR}/.pio/libdeps/native/Unity/src/unity.c")
    echo "Using Unity from .pio/libdeps/native/Unity/src"
else
    UNITY_INC=(-I"${ROOT_DIR}/scripts/unity_shim")
    echo "Using bundled zero-dependency unity_shim"
fi

compile_and_run() {
    local name="$1"
    shift
    local bin="${BUILD_DIR}/${name}"
    echo "=== Running ${name} ==="
    if [[ ${#UNITY_SRCS[@]} -gt 0 ]]; then
        local unity_obj="${BUILD_DIR}/unity.o"
        if [[ ! -f "$unity_obj" ]]; then
            local cc_bin="${CC:-$(dirname "$CXX")/gcc}"
            if [[ ! -x "$cc_bin" ]]; then cc_bin="gcc"; fi
            "$cc_bin" -c "${UNITY_SRCS[0]}" "${UNITY_INC[@]}" -o "$unity_obj"
        fi
        "$CXX" "${COMMON_FLAGS[@]}" "${UNITY_INC[@]}" "$@" "$unity_obj" -o "$bin"
    else
        "$CXX" "${COMMON_FLAGS[@]}" "${UNITY_INC[@]}" "$@" -o "$bin"
    fi
    "$bin"
}

compile_and_run test_drink_detector_core \
    -I"${ROOT_DIR}/lib/DrinkDetectorCore" \
    "${ROOT_DIR}/lib/DrinkDetectorCore/DrinkDetectorCore.cpp" \
    "${ROOT_DIR}/test/test_drink_detector_core/test_main.cpp"

compile_and_run test_reminder_core \
    -I"${ROOT_DIR}/lib/ReminderCore" \
    "${ROOT_DIR}/lib/ReminderCore/ReminderCore.cpp" \
    "${ROOT_DIR}/test/test_reminder_core/test_main.cpp"

compile_and_run test_http_validation \
    -I"${ROOT_DIR}/lib/HttpValidation" \
    "${ROOT_DIR}/lib/HttpValidation/HttpValidation.cpp" \
    "${ROOT_DIR}/test/test_http_validation/test_main.cpp"

compile_and_run test_protocol_core \
    -I"${ROOT_DIR}/lib/ProtocolCore" \
    "${ROOT_DIR}/lib/ProtocolCore/ProtocolCore.cpp" \
    "${ROOT_DIR}/test/test_protocol_core/test_main.cpp"

if command -v node >/dev/null 2>&1; then
    echo "=== Checking data/ui.js syntax ==="
    node --check "${ROOT_DIR}/data/ui.js"
    echo "data/ui.js: OK"
fi

echo "All host-side checks passed."

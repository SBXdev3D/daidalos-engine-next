// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <gtest/gtest.h>

#include <cstdlib>
#include <string_view>

namespace daidalos::gpu_tests {

/// Whether this machine is meant to run the GPU tests: continuous integration sets DAI_REQUIRE_GPU=1, so that a
/// missing loader, driver, display or validation layer fails there instead of passing unseen (ADR-0201).
inline bool GpuRequired() {
    const char* value = std::getenv("DAI_REQUIRE_GPU");
    return value != nullptr && std::string_view(value) == "1";
}

} // namespace daidalos::gpu_tests

/// Ends the test where there is no suitable GPU: skipped, or failed where one is required. For a feature that a
/// suitable GPU may lack, use GTEST_SKIP.
#define DAI_SKIP_WITHOUT_GPU(reason)                                                                                   \
    do {                                                                                                               \
        if (daidalos::gpu_tests::GpuRequired()) {                                                                      \
            FAIL() << "DAI_REQUIRE_GPU is set, but: " << (reason);                                                     \
        }                                                                                                              \
        GTEST_SKIP() << (reason);                                                                                      \
    } while (false)

// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/rhi/Device.hpp>

#include <gtest/gtest.h>

#include <optional>

#include "GpuRequirement.hpp"

namespace daidalos::gpu_tests {

/// Creates a headless device with validation, or skips the test on machines without a suitable Vulkan 1.4 device.
/// Any validation error fails the test.
class GpuTest : public ::testing::Test {
protected:
    void SetUp() override {
        rhi::DeviceConfig config;
        config.validation = true;
        config.synchronizationValidation = true;
        core::Result<rhi::Device> created = rhi::Device::Create(config);
        if (!created) {
            ASSERT_EQ(created.error().code, core::ErrorCode::NotSupported) << core::Format(created.error());
            DAI_SKIP_WITHOUT_GPU(core::Format(created.error()));
        }
        m_device.emplace(std::move(*created));
        if (GpuRequired()) {
            ASSERT_TRUE(m_device->Info().validationEnabled) << "DAI_REQUIRE_GPU is set, but nothing validates";
        }
    }

    void TearDown() override {
        if (m_device.has_value()) {
            EXPECT_EQ(m_device->ValidationErrorCount(), 0U);
        }
    }

    [[nodiscard]] rhi::Device& Device() { return *m_device; }

private:
    std::optional<rhi::Device> m_device;
};

} // namespace daidalos::gpu_tests

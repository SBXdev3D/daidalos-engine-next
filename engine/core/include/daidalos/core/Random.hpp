// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <cstdint>

namespace daidalos::core {

/// Seeds for the generators of what happens in a game (ADR-0205): the same first seed gives the same ones after it, in
/// the same order. A generator starts from one of these, never from std::random_device, so that a run recorded is the
/// same when played again.
class SeedSequence {
public:
    explicit SeedSequence(std::uint32_t seed) : m_state(seed) {}

    [[nodiscard]] std::uint32_t Next();

private:
    std::uint64_t m_state;
};

/// A seed that nothing foretells, for a SeedSequence.
[[nodiscard]] std::uint32_t ChanceSeed();

} // namespace daidalos::core

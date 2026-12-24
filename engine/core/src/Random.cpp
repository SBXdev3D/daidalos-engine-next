// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/core/Random.hpp>

#include <random>

namespace daidalos::core {

std::uint32_t SeedSequence::Next() {
    // SplitMix64: any two first seeds, even 1 and 2, give sequences that have nothing in common.
    m_state += 0x9e3779b97f4a7c15ULL;
    std::uint64_t mixed = m_state;
    mixed = (mixed ^ (mixed >> 30U)) * 0xbf58476d1ce4e5b9ULL;
    mixed = (mixed ^ (mixed >> 27U)) * 0x94d049bb133111ebULL;
    return static_cast<std::uint32_t>((mixed ^ (mixed >> 31U)) >> 32U);
}

std::uint32_t ChanceSeed() {
    return std::random_device{}();
}

} // namespace daidalos::core

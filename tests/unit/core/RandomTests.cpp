// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/core/Random.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <set>
#include <vector>

using namespace daidalos;

namespace {

std::vector<std::uint32_t> SeedsAfter(std::uint32_t seed) {
    core::SeedSequence sequence(seed);
    std::vector<std::uint32_t> seeds(100);
    for (std::uint32_t& next : seeds) {
        next = sequence.Next();
    }
    return seeds;
}

} // namespace

TEST(RandomTest, TheSameSeedGivesTheSameSeedsAfterIt) {
    const std::vector<std::uint32_t> first = SeedsAfter(7);
    EXPECT_NE(first, SeedsAfter(8));
    EXPECT_EQ(first, SeedsAfter(7));
}

TEST(RandomTest, NoTwoSeedsInARowAreTheSame) {
    const std::vector<std::uint32_t> seeds = SeedsAfter(0);
    EXPECT_EQ(std::set<std::uint32_t>(seeds.begin(), seeds.end()).size(), seeds.size());
}

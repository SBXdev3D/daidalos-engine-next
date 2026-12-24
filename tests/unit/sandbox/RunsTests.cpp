// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/app/Application.hpp>

#include <gtest/gtest.h>

#include <memory>

#include "Game.hpp"

TEST(FactoryRunsTest, TheGameSaysItsStateToARecordedRun) {
    // ADR-0205: the factory's program passes each call on to the shell by hand. Without this one, a run played again
    // was compared by where things are alone, and nothing said so.
    daidalos::app::Application app({});
    const std::unique_ptr<sandbox::Game> game = sandbox::Game::Create();
    daidalos::app::RunState state;
    game->OnDescribeState(app, state);
    EXPECT_EQ(state["game"], "sandbox");
}

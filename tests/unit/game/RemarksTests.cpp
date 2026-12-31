// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <game/Remarks.hpp>
#include <gtest/gtest.h>

TEST(RemarksTest, SheSpeaksOfWhatHappenedAfterItsDelayAndOnce) {
    game::Remarks remarks;
    remarks.Ask(game::Remark::Slam, 1.5f);
    EXPECT_FALSE(remarks.Update(1.0f, true).has_value());
    EXPECT_EQ(remarks.Update(1.0f, true), game::Remark::Slam);
    EXPECT_FALSE(remarks.Update(1.0f, true).has_value());
}

TEST(RemarksTest, InDangerSheSaysNothingOfItAndNotLaterEither) {
    game::Remarks remarks;
    remarks.Ask(game::Remark::House, 1.0f);
    EXPECT_FALSE(remarks.Update(0.5f, false).has_value());
    EXPECT_FALSE(remarks.Update(5.0f, true).has_value());
}

TEST(RemarksTest, SheRestsBetweenTwoAndLongerBetweenTwoOfAKind) {
    game::Remarks remarks;
    remarks.Ask(game::Remark::Locked);
    EXPECT_TRUE(remarks.Update(0.1f, true).has_value());
    remarks.Ask(game::Remark::Hears);
    EXPECT_FALSE(remarks.Update(1.0f, true).has_value());
    static_cast<void>(remarks.Update(30.0f, true));
    remarks.Ask(game::Remark::Locked);
    EXPECT_FALSE(remarks.Update(0.1f, true).has_value());
    remarks.Ask(game::Remark::Hears);
    EXPECT_EQ(remarks.Update(0.1f, true), game::Remark::Hears);
}

TEST(RemarksTest, EachHasTheNameOfItsFiles) {
    EXPECT_EQ(game::NameOf(game::Remark::Slam), "slam");
    EXPECT_EQ(game::NameOf(game::Remark::LastMagazine), "last_magazine");
    EXPECT_EQ(game::NameOf(game::Remark::Silence), "silence");
}

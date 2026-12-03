// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <gtest/gtest.h>

#include <string>
#include <string_view>
#include <vector>

#include "Files.hpp"

namespace {

// A font whose every character is one unit wide.
float Width(std::string_view piece) {
    return static_cast<float>(piece.size());
}

} // namespace

TEST(FilesTest, ATextBreaksAtItsSpacesToTheWidth) {
    // ADR-0166: a note's text is one string; the sheet it is read on breaks it.
    const std::vector<std::string> lines = sandbox::WrapText("the dogs would not eat today", 12.0f, Width);
    ASSERT_EQ(lines.size(), 3U);
    EXPECT_EQ(lines[0], "the dogs");
    EXPECT_EQ(lines[1], "would not");
    EXPECT_EQ(lines[2], "eat today");
    for (const std::string& line : lines) {
        EXPECT_LE(Width(line), 12.0f);
    }
    // A text that fits is one line, and so is an empty one.
    EXPECT_EQ(sandbox::WrapText("the dogs", 12.0f, Width), std::vector<std::string>{"the dogs"});
    EXPECT_EQ(sandbox::WrapText("", 12.0f, Width), std::vector<std::string>{""});
    // Exactly the width fits.
    EXPECT_EQ(sandbox::WrapText("abcde fghijk", 12.0f, Width), std::vector<std::string>{"abcde fghijk"});
    // Spaces in a row are one.
    EXPECT_EQ(sandbox::WrapText("the  dogs ", 12.0f, Width), std::vector<std::string>{"the dogs"});
}

TEST(FilesTest, ALineFeedEndsAParagraphAndTwoLeaveAnEmptyLine) {
    const std::vector<std::string> lines = sandbox::WrapText("12 June\n\nthe dogs would not eat\nA.", 12.0f, Width);
    const std::vector<std::string> expected{"12 June", "", "the dogs", "would not", "eat", "A."};
    EXPECT_EQ(lines, expected);
}

TEST(FilesTest, AWordWiderThanTheSheetStaysWhole) {
    const std::vector<std::string> lines = sandbox::WrapText("a extraordinarily long b", 8.0f, Width);
    const std::vector<std::string> expected{"a", "extraordinarily", "long b"};
    EXPECT_EQ(lines, expected);
}

TEST(FilesTest, LinesMakeWholePages) {
    EXPECT_EQ(sandbox::PageCount(0, 14), 1U);
    EXPECT_EQ(sandbox::PageCount(1, 14), 1U);
    EXPECT_EQ(sandbox::PageCount(14, 14), 1U);
    EXPECT_EQ(sandbox::PageCount(15, 14), 2U);
    EXPECT_EQ(sandbox::PageCount(28, 14), 2U);
    EXPECT_EQ(sandbox::PageCount(29, 14), 3U);
    EXPECT_EQ(sandbox::PageCount(5, 0), 1U);
}

TEST(FilesTest, AFileIsKeptOnceInTheOrderFound) {
    std::vector<std::string> files;
    EXPECT_TRUE(sandbox::AddFile(files, "letter"));
    EXPECT_TRUE(sandbox::AddFile(files, "kennel_log"));
    EXPECT_FALSE(sandbox::AddFile(files, "letter"));
    EXPECT_FALSE(sandbox::AddFile(files, ""));
    const std::vector<std::string> expected{"letter", "kennel_log"};
    EXPECT_EQ(files, expected);
    EXPECT_EQ(sandbox::FileTitleKey("letter"), "file.letter.title");
    EXPECT_EQ(sandbox::FileBodyKey("letter"), "file.letter.body");
}

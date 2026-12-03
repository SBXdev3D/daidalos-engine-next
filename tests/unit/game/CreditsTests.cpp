// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/scene/Text.hpp>

#include <game/Credits.hpp>
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <regex>
#include <string>
#include <vector>

using namespace daidalos;

namespace {

const std::filesystem::path kAssets = DAI_PROJECT_ASSET_DIR;

std::string ReadAll(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

// Every line of the credits, as one text to look names up in.
std::string Lines(const game::Credits& credits) {
    std::string all;
    for (const game::CreditsSection& section : credits.sections) {
        for (const std::string& line : section.lines) {
            all += line;
            all += '\n';
        }
    }
    return all;
}

} // namespace

TEST(GameCreditsTest, ATextIsPartsUnderHeadings) {
    // ADR-0166: "[key]" starts a part; comments and empty lines are left out; lines are trimmed.
    const game::Credits credits = game::ParseCredits("# who made it\n"
                                                     "\n"
                                                     "[credits.game]\r\n"
                                                     "  SBX  \r\n"
                                                     "\n"
                                                     "[ credits.models ]\n"
                                                     "\"A Dog\" - Someone\n"
                                                     "# not this\n"
                                                     "Someone else\n");
    ASSERT_EQ(credits.sections.size(), 2U);
    EXPECT_EQ(credits.sections[0].title, "credits.game");
    EXPECT_EQ(credits.sections[0].lines, std::vector<std::string>{"SBX"});
    EXPECT_EQ(credits.sections[1].title, "credits.models");
    const std::vector<std::string> expected{"\"A Dog\" - Someone", "Someone else"};
    EXPECT_EQ(credits.sections[1].lines, expected);
}

TEST(GameCreditsTest, LinesBeforeAHeadingMakeAPartWithoutOne) {
    const game::Credits credits = game::ParseCredits("\xEF\xBB\xBFSBX\n[credits.tools]\nBlender");
    ASSERT_EQ(credits.sections.size(), 2U);
    EXPECT_TRUE(credits.sections[0].title.empty());
    EXPECT_EQ(credits.sections[0].lines, std::vector<std::string>{"SBX"});
    EXPECT_EQ(credits.sections[1].lines, std::vector<std::string>{"Blender"});
    EXPECT_TRUE(game::ParseCredits("").sections.empty());
    // Brackets alone are a line, not a heading without a name.
    EXPECT_EQ(game::ParseCredits("[]").sections.at(0).lines, std::vector<std::string>{"[]"});
}

TEST(GameCreditsTest, CreditsThatFitStandStillAndTallerOnesRollThenComeAgain) {
    EXPECT_FLOAT_EQ(game::CreditsRoll(300.0f, 650.0f, 0.0f), 0.0f);
    EXPECT_FLOAT_EQ(game::CreditsRoll(300.0f, 650.0f, 100.0f), 0.0f);
    EXPECT_FLOAT_EQ(game::CreditsRoll(650.0f, 650.0f, 100.0f), 0.0f);

    const float height = 1500.0f;
    const float view = 650.0f;
    // They stand first, then roll up, never back, until the last line has left.
    EXPECT_FLOAT_EQ(game::CreditsRoll(height, view, 0.0f), 0.0f);
    EXPECT_FLOAT_EQ(game::CreditsRoll(height, view, 1.0f), 0.0f);
    float previous = 0.0f;
    float seconds = 0.0f;
    // To within a step of the end: the step after it is the first of the next round.
    while (previous < height - 10.0f && seconds < 600.0f) {
        seconds += 0.1f;
        const float roll = game::CreditsRoll(height, view, seconds);
        ASSERT_GE(roll, previous) << seconds;
        ASSERT_LE(roll - previous, 10.0f) << seconds;
        previous = roll;
    }
    ASSERT_LT(seconds, 600.0f);
    // Then they come up again from under the view, and go round for as long as the screen stays.
    bool cameAgain = false;
    for (float later = seconds; later < seconds + 120.0f; later += 0.1f) {
        const float roll = game::CreditsRoll(height, view, later);
        EXPECT_GE(roll, -view - 0.01f);
        EXPECT_LE(roll, height + 0.01f);
        cameAgain = cameAgain || roll < 0.0f;
    }
    EXPECT_TRUE(cameAgain);
}

TEST(GameCreditsTest, TheGamesCreditsHaveAHeadingInEachLanguageForEachPart) {
    const game::Credits credits = game::LoadCredits(kAssets);
    ASSERT_FALSE(credits.sections.empty());
    EXPECT_GT(game::CreditsHeight(credits), 0.0f);
    for (const std::string& language : scene::TextTable::Languages(kAssets)) {
        const scene::TextTable text = scene::TextTable::Load(kAssets, language);
        for (const game::CreditsSection& section : credits.sections) {
            ASSERT_FALSE(section.title.empty());
            EXPECT_FALSE(section.lines.empty()) << section.title;
            // A key the table lacks comes back as itself.
            EXPECT_NE(text.Get(section.title), section.title) << language;
        }
        for (const char* key : {"menu.credits", "credits.title", "credits.back"}) {
            EXPECT_NE(text.Get(key), key) << language;
        }
    }
}

TEST(GameCreditsTest, EveryAuthorWhoseLicenceAsksForCreditIsNamed) {
    // CC BY asks that the work's author be credited wherever it is shown (ADR-0166). The assets' licence files
    // give that credit as: This work is based on "<work>" (<link>) by <author> (<link>), licensed under CC-BY-4.0.
    const std::string named = Lines(game::LoadCredits(kAssets));
    const std::regex credit(R"re(based on "([^"]+)" \([^)]*\) by ([^ (]+) \([^)]*\),? licensed under CC-BY)re");
    std::size_t asked = 0;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(kAssets)) {
        if (!entry.is_regular_file() || entry.path().filename() != "LICENSE.md") {
            continue;
        }
        const std::string text = ReadAll(entry.path());
        for (std::sregex_iterator found(text.begin(), text.end(), credit); found != std::sregex_iterator(); ++found) {
            ++asked;
            const std::string work = (*found)[1].str();
            const std::string author = (*found)[2].str();
            EXPECT_NE(named.find('"' + work + '"'), std::string::npos)
                << work << ", in " << entry.path().generic_string();
            EXPECT_NE(named.find(author), std::string::npos) << author << ", in " << entry.path().generic_string();
        }
        // A licence file whose table has a model under CC BY gives its credit in that form, so that it is found here.
        if (text.find("Model: [CC BY") != std::string::npos || text.find("Model: [CC-BY") != std::string::npos) {
            EXPECT_TRUE(std::regex_search(text, credit)) << entry.path().generic_string();
        }
    }
    // The dog and the factory's zombie.
    EXPECT_GE(asked, 2U);
    // And where the licence is read.
    EXPECT_NE(named.find("creativecommons.org/licenses/by/4.0"), std::string::npos);
}

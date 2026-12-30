// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/core/Result.hpp>
#include <daidalos/scene/Level.hpp>
#include <daidalos/scene/Sequence.hpp>
#include <daidalos/scene/Text.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Manor.hpp"

using namespace daidalos;

namespace {

const std::filesystem::path kAssets = DAI_PROJECT_ASSET_DIR;
const std::filesystem::path kManor = kAssets / "Manor";

std::string ReadAll(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

scene::Level TheHouse() {
    core::Result<scene::Level> level = scene::LoadLevelFile(kManor / "Manor.level.json");
    if (!level) {
        ADD_FAILURE() << core::Format(level.error());
        return {};
    }
    return std::move(*level);
}

// A sequence under the assets' root, or none with a failure.
scene::Sequence SequenceAt(const std::string& path) {
    const std::string text = ReadAll(kAssets / path);
    EXPECT_FALSE(text.empty()) << path;
    core::Result<scene::Sequence> sequence = scene::ParseSequence(text, path);
    if (!sequence) {
        ADD_FAILURE() << core::Format(sequence.error());
        return {};
    }
    return std::move(*sequence);
}

std::size_t Count(const scene::Sequence& sequence, scene::Cue::Kind kind) {
    return static_cast<std::size_t>(
        std::ranges::count_if(sequence.cues, [kind](const scene::Cue& cue) { return cue.kind == kind; }));
}

// What is said in a scene has its words in English and in French, and they differ.
void ExpectSpoken(const scene::Sequence& sequence, const std::string& path) {
    const scene::TextTable english = scene::TextTable::Load(kManor, "en");
    const scene::TextTable french = scene::TextTable::Load(kManor, "fr");
    for (const scene::Cue& cue : sequence.cues) {
        if (cue.kind != scene::Cue::Kind::Subtitle) {
            continue;
        }
        EXPECT_NE(english.Get(cue.caption), cue.caption) << path;
        EXPECT_NE(french.Get(cue.caption), english.Get(cue.caption)) << path << ": " << cue.caption;
    }
}

} // namespace

TEST(ManorStoryTest, EveryFileTheHouseGivesToReadHasItsWordsInBothLanguages) {
    // ADR-0166: a sheet in the level names its file; its title and its body are the text keys file.<name>.title
    // and file.<name>.body. One that lacks them would show its keys.
    const scene::Level level = TheHouse();
    const scene::TextTable english = scene::TextTable::Load(kManor, "en");
    const scene::TextTable french = scene::TextTable::Load(kManor, "fr");
    std::set<std::string> files;
    std::size_t carried = 0;
    for (const scene::LevelEntity& entity : level.entities) {
        if (!entity.game) {
            continue;
        }
        if (entity.game->kind == "examine" && entity.game->Has("file")) {
            // Each file lies in one place.
            EXPECT_TRUE(files.insert(std::string(entity.game->Value("file"))).second) << entity.name;
        }
        if (entity.game->kind == "player" && entity.game->Has("files")) {
            // What she comes with: names between spaces.
            std::string_view names = entity.game->Value("files");
            while (!names.empty()) {
                const std::size_t end = names.find(' ');
                if (end != 0) {
                    EXPECT_TRUE(files.insert(std::string(names.substr(0, end))).second) << names;
                    ++carried;
                }
                names.remove_prefix(end == std::string_view::npos ? names.size() : end + 1);
            }
        }
    }
    // The letter that hired her, and what the house's people left.
    EXPECT_EQ(carried, 1U);
    EXPECT_GE(files.size(), 15U);
    for (const std::string& name : files) {
        for (const char* part : {".title", ".body"}) {
            const std::string key = "file." + name + part;
            EXPECT_NE(english.Get(key), key);
            EXPECT_NE(french.Get(key), english.Get(key)) << key << " is not in French";
        }
        // A body is read on a sheet, a page or two: not a line, not a book.
        const std::size_t length = english.Get("file." + name + ".body").size();
        EXPECT_GT(length, 80U) << name;
        EXPECT_LT(length, 1200U) << name;
    }
}

TEST(ManorStoryTest, TheFourScenesHaveACameraAndWordsInBothLanguages) {
    // ADR-0166: the arrival (the game's opening, which the menu's "New game" plays), the first of the dead, the
    // boss appearing and the escape. The last three are played by triggers of the level.
    const scene::Level level = TheHouse();
    std::set<std::string, std::less<>> triggered;
    for (const scene::LevelEntity& entity : level.entities) {
        if (entity.trigger) {
            triggered.insert("Manor/" + entity.trigger->sequence);
        }
    }
    const std::string opening = manor::Identity().opening;
    EXPECT_EQ(opening, "Manor/Sequences/arrival.sequence.json");
    EXPECT_FALSE(triggered.contains(opening));
    for (const std::string& path :
         {opening, std::string("Manor/Sequences/first.sequence.json"),
          std::string("Manor/Sequences/boss.sequence.json"), std::string("Manor/Sequences/escape.sequence.json")}) {
        const scene::Sequence sequence = SequenceAt(path);
        // The hall's has two: the front door shutting, then who lies there (ADR-0188).
        EXPECT_GE(Count(sequence, scene::Cue::Kind::Camera), 1U) << path;
        EXPECT_GE(Count(sequence, scene::Cue::Kind::Subtitle), 2U) << path;
        ExpectSpoken(sequence, path);
        if (path != opening) {
            EXPECT_TRUE(triggered.contains(path)) << path << " has no trigger in the house";
        }
    }
    // The escape ends the game, after its last word and under a fade.
    const scene::Sequence escape = SequenceAt("Manor/Sequences/escape.sequence.json");
    ASSERT_FALSE(escape.cues.empty());
    const auto last =
        std::ranges::max_element(escape.cues, [](const scene::Cue& a, const scene::Cue& b) { return a.at < b.at; });
    EXPECT_EQ(last->kind, scene::Cue::Kind::Event);
    EXPECT_EQ(last->name, "exit");
    EXPECT_EQ(Count(escape, scene::Cue::Kind::Fade), 1U);
}

TEST(ManorStoryTest, WhoASceneWakesIsThereAndWhoLiesCanGetUp) {
    // ADR-0166: some of the house's dead lie on the floor until someone comes near, or until a scene says "wake"
    // and their name. A name nobody has would wake nobody; one that lies needs the clip that gets it up.
    const scene::Level level = TheHouse();
    std::set<std::string, std::less<>> wakes;
    std::size_t lying = 0;
    for (const scene::LevelEntity& entity : level.entities) {
        if (!entity.game || entity.game->kind != "zombie") {
            continue;
        }
        if (entity.game->Has("wakes")) {
            wakes.insert(std::string(entity.game->Value("wakes")));
        }
        if (entity.game->Value("lies") != "true") {
            continue;
        }
        ++lying;
        // Woken by a scene, or by who comes near: one that neither could wake would lie there for ever.
        EXPECT_TRUE(entity.game->Has("wakes") || entity.game->Has("rises_within")) << entity.name;
        ASSERT_FALSE(entity.model.empty()) << entity.name;
        const std::string model = ReadAll(kManor / entity.model);
        EXPECT_NE(model.find("\"get_up\""), std::string::npos)
            << entity.name << ": " << entity.model << " has no get_up clip";
        EXPECT_NE(model.find("\"name\": \"lie"), std::string::npos)
            << entity.name << ": " << entity.model << " has no clip to lie as dead";
    }
    EXPECT_GE(lying, 1U);
    std::size_t woken = 0;
    for (const scene::LevelEntity& entity : level.entities) {
        // Those of its triggers, and those its puzzles play once solved.
        std::string path;
        if (entity.trigger) {
            path = "Manor/" + entity.trigger->sequence;
        } else if (entity.game && entity.game->kind == "puzzle") {
            path = std::string(entity.game->Value("sequence"));
        }
        if (path.empty()) {
            continue;
        }
        const scene::Sequence sequence = SequenceAt(path);
        for (const scene::Cue& cue : sequence.cues) {
            constexpr std::string_view kWake = "wake ";
            if (cue.kind == scene::Cue::Kind::Event && cue.name.starts_with(kWake)) {
                ++woken;
                EXPECT_TRUE(wakes.contains(std::string_view(cue.name).substr(kWake.size())))
                    << path << " wakes '" << cue.name << "', whom the house does not have";
            }
        }
    }
    // The hound through the window, the first of the dead in the hall, the boss, the two of the west wing.
    EXPECT_GE(woken, 4U);
}

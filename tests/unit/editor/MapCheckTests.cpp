// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <gtest/gtest.h>

#include <algorithm>
#include <set>
#include <string>

#include "MapCheck.hpp"

using namespace daidalos;
using namespace editor;

namespace {

/// Files that exist, and one sequence naming an entity.
CheckSources Files(std::set<std::string> files) {
    return CheckSources{.exists = [files](const std::string& path) { return files.contains(path); },
                        .sequence = [](const std::string& /*path*/) -> std::optional<scene::Sequence> {
                            scene::Sequence sequence;
                            sequence.cues.push_back(scene::Cue{.kind = scene::Cue::Kind::Light, .name = "Ghost lamp"});
                            return sequence;
                        }};
}

bool Says(const std::vector<Problem>& problems, std::uint64_t entity, std::string_view words) {
    return std::ranges::any_of(problems, [&](const Problem& problem) {
        return problem.entity == entity && problem.message.find(words) != std::string::npos;
    });
}

scene::LevelEntity Player(std::uint64_t id) {
    scene::LevelEntity player{.id = id, .name = "Start"};
    player.game = scene::Tags{.kind = "player"};
    return player;
}

} // namespace

TEST(MapCheckTest, AGoodLevelHasNoProblems) {
    scene::Level level;
    level.entities.push_back(Player(1));
    level.entities.push_back(scene::LevelEntity{.id = 2, .name = "Crate", .model = "Props/crate.gltf"});
    EXPECT_TRUE(CheckLevel(level, "Factory/Factory.level.json", Files({"Factory/Props/crate.gltf"})).empty());
}

TEST(MapCheckTest, MissingFilesAreErrorsNamedUnderTheRoot) {
    scene::Level level;
    level.entities.push_back(Player(1));
    level.entities.push_back(scene::LevelEntity{.id = 2, .name = "Crate", .model = "../Props/crate.gltf"});
    const std::vector<Problem> problems = CheckLevel(level, "Factory/Factory.level.json", Files({}));
    ASSERT_FALSE(problems.empty());
    EXPECT_EQ(problems.front().severity, Problem::Severity::Error);
    EXPECT_TRUE(Says(problems, 2, "Props/crate.gltf"));
    EXPECT_EQ(UnderRoot("Factory/Factory.level.json", "../Props/crate.gltf"), "Props/crate.gltf");
}

TEST(MapCheckTest, BrokenLinksAreFound) {
    scene::Level level;
    level.entities.push_back(Player(1));
    level.entities.push_back(scene::LevelEntity{.id = 2, .name = "Lost", .parent = 99});
    level.entities.push_back(scene::LevelEntity{.id = 3, .name = "Twin"});
    level.entities.push_back(scene::LevelEntity{.id = 3, .name = "Twin again"});
    const std::vector<Problem> problems = CheckLevel(level, "Level.level.json", Files({}));
    EXPECT_TRUE(Says(problems, 2, "not in the level"));
    EXPECT_TRUE(Says(problems, 3, "more than one entity"));
}

TEST(MapCheckTest, TriggersAndTheirSequencesAreChecked) {
    scene::Level level;
    level.entities.push_back(Player(1));
    scene::LevelEntity silent{.id = 2, .name = "Silent"};
    silent.trigger = scene::Trigger{};
    level.entities.push_back(silent);
    scene::LevelEntity scare{.id = 3, .name = "Scare"};
    scare.trigger = scene::Trigger{.sequence = "Sequences/scare.sequence.json"};
    level.entities.push_back(scare);
    const std::vector<Problem> problems = CheckLevel(level, "L.level.json", Files({"Sequences/scare.sequence.json"}));
    EXPECT_TRUE(Says(problems, 2, "plays no sequence"));
    EXPECT_TRUE(Says(problems, 3, "\"Ghost lamp\""));
}

TEST(MapCheckTest, AThingThatAnActorTakesIsInTheLevel) {
    scene::Level level;
    level.entities.push_back(Player(1));
    scene::LevelEntity scene{.id = 2, .name = "Scene"};
    scene.trigger = scene::Trigger{.sequence = "a.sequence.json"};
    level.entities.push_back(scene);
    CheckSources sources = Files({"a.sequence.json"});
    sources.sequence = [](const std::string&) -> std::optional<scene::Sequence> {
        scene::Sequence sequence;
        sequence.cues.push_back(scene::Cue{.kind = scene::Cue::Kind::Take, .name = "her", .target = "Lost key"});
        return sequence;
    };
    const std::vector<Problem> problems = CheckLevel(level, "L.level.json", sources);
    EXPECT_TRUE(Says(problems, 2, "\"Lost key\""));
    EXPECT_FALSE(Says(problems, 2, "\"her\"")); // The game's own, by a name that no level has.
}

TEST(MapCheckTest, PlacementMistakesAreWarned) {
    scene::Level level;
    level.entities.push_back(Player(1));
    level.entities.push_back(Player(2));
    level.entities.push_back(scene::LevelEntity{.id = 3, .name = "Crate", .model = "crate.gltf"});
    level.entities.push_back(scene::LevelEntity{.id = 4, .name = "Crate copy", .model = "crate.gltf"});
    scene::LevelEntity flat{.id = 5, .name = "Flat"};
    flat.transform.scale.y = 0.0f;
    level.entities.push_back(flat);
    const std::vector<Problem> problems = CheckLevel(level, "L.level.json", Files({"crate.gltf"}));
    EXPECT_TRUE(Says(problems, 2, "More than one player start"));
    EXPECT_TRUE(Says(problems, 4, "lies exactly on"));
    EXPECT_TRUE(Says(problems, 5, "scale of 0"));
    EXPECT_TRUE(Says(CheckLevel(scene::Level{}, "L.level.json", Files({})), 0, "No player start"));
}

TEST(MapCheckTest, WithRoomsWhatLiesOutsideIsWarned) {
    scene::Level level;
    level.entities.push_back(Player(1));
    scene::LevelEntity room{.id = 2, .name = "Hall"};
    room.cell = scene::VisibilityCell{};
    room.transform.scale = glm::vec3(10.0f);
    level.entities.push_back(room);
    scene::LevelEntity inside{.id = 3, .name = "Inside", .model = "crate.gltf"};
    scene::LevelEntity outside{.id = 4, .name = "Outside", .model = "crate.gltf"};
    outside.transform.translation = glm::vec3(20.0f, 0.0f, 0.0f);
    level.entities.push_back(inside);
    level.entities.push_back(outside);
    const std::vector<Problem> problems = CheckLevel(level, "L.level.json", Files({"crate.gltf"}));
    EXPECT_FALSE(Says(problems, 3, "outside every room"));
    EXPECT_TRUE(Says(problems, 4, "outside every room"));
    EXPECT_EQ(problems.back().severity, Problem::Severity::Note);
}

TEST(MapCheckTest, MoversGoSomewhereAndCarryNoLooseObjectsInTheHierarchy) {
    scene::Level level;
    level.entities.push_back(Player(1));
    scene::LevelEntity still{.id = 2, .name = "Still"};
    still.mover = scene::Mover{};
    scene::LevelEntity lift{.id = 3, .name = "Lift"};
    lift.mover = scene::Mover{.stops = {{.offset = {0.0f, 3.0f, 0.0f}}}};
    scene::LevelEntity floor{.id = 4, .name = "Floor", .parent = 3};
    floor.body = scene::Body{.mass = 0.0f};
    scene::LevelEntity crate{.id = 5, .name = "Crate", .parent = 4};
    crate.body = scene::Body{.mass = 10.0f};
    level.entities.insert(level.entities.end(), {still, lift, floor, crate});
    const std::vector<Problem> problems = CheckLevel(level, "Level.level.json", Files({}));
    EXPECT_TRUE(Says(problems, 2, "moves nowhere"));
    EXPECT_FALSE(Says(problems, 3, "mover"));
    EXPECT_FALSE(Says(problems, 4, "mover"));
    EXPECT_TRUE(Says(problems, 5, "hangs from a mover"));
}

TEST(MapCheckTest, ALinkIsOneThatTheDeadCanTake) {
    scene::Level level;
    level.entities.push_back(Player(1));
    scene::LevelEntity good{.id = 2, .name = "Good"};
    good.link = scene::Link{};
    scene::LevelEntity wide{.id = 3, .name = "Wide"};
    wide.link = scene::Link{.to = {0.0f, 0.0f, -4.0f}};
    scene::LevelEntity up{.id = 4, .name = "Up"};
    up.link = scene::Link{.way = navigation::NavWay::Drop, .to = {0.0f, 1.0f, -1.0f}, .both = false};
    scene::LevelEntity high{.id = 5, .name = "High"};
    high.link = scene::Link{.sill = 1.6f};
    scene::LevelEntity still{.id = 6, .name = "Still"};
    still.body = scene::Body{.mass = 0.0f, .blocks = true};
    level.entities.insert(level.entities.end(), {good, wide, up, high, still});
    const std::vector<Problem> problems = CheckLevel(level, "Level.level.json", Files({}));
    EXPECT_FALSE(Says(problems, 2, "window"));
    EXPECT_TRUE(Says(problems, 3, "too far for a climb"));
    EXPECT_TRUE(Says(problems, 4, "is a drop that leads"));
    EXPECT_TRUE(Says(problems, 5, "too high to climb over"));
    EXPECT_TRUE(Says(problems, 6, "never moves"));
}

TEST(MapCheckTest, ALadderIsOneThatPeopleCanClimb) {
    scene::Level level;
    level.entities.push_back(Player(1));
    scene::LevelEntity good{.id = 2, .name = "Good"};
    good.ladder = scene::Ladder{.floor = 3.1f};
    scene::LevelEntity high{.id = 3, .name = "High"};
    high.ladder = scene::Ladder{.first = 1.2f};
    scene::LevelEntity far{.id = 4, .name = "Far"};
    far.ladder = scene::Ladder{.spacing = 0.6f};
    scene::LevelEntity narrow{.id = 5, .name = "Narrow"};
    narrow.ladder = scene::Ladder{.width = 0.2f};
    scene::LevelEntity shortOne{.id = 6, .name = "Short"};
    shortOne.ladder = scene::Ladder{.rungs = 5, .floor = 4.0f};
    level.entities.insert(level.entities.end(), {good, high, far, narrow, shortOne});
    const std::vector<Problem> problems = CheckLevel(level, "Level.level.json", Files({}));
    EXPECT_FALSE(Says(problems, 2, "rung"));
    EXPECT_FALSE(Says(problems, 2, "floor"));
    EXPECT_TRUE(Says(problems, 3, "first rung"));
    EXPECT_TRUE(Says(problems, 4, "between its rungs"));
    EXPECT_TRUE(Says(problems, 5, "between its rails"));
    EXPECT_TRUE(Says(problems, 6, "far from its floor"));
}

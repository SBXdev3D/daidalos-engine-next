// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/scene/Level.hpp>

#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>
#include <gtest/gtest.h>

#include <filesystem>
#include <limits>
#include <string>

using namespace daidalos;
using scene::Level;
using scene::LevelEntity;
using scene::ParseLevel;
using scene::WriteLevel;

namespace {

std::string ErrorOf(std::string_view json) {
    const core::Result<Level> parsed = ParseLevel(json);
    EXPECT_FALSE(parsed.has_value());
    if (parsed.has_value()) {
        return {};
    }
    EXPECT_EQ(parsed.error().code, core::ErrorCode::ParseError);
    return parsed.error().message;
}

Level Everything() {
    Level level;
    level.environment = {.skyFaces = "Sky/sky1",
                         .skyIntensity = 9.6f,
                         .skyYaw = 180.0f,
                         .fogDensity = 0.01f,
                         .fogAlbedo = {0.8f, 0.82f, 0.85f},
                         .fogAnisotropy = 0.1f,
                         .ev100 = 3.0f,
                         .autoExposure = true,
                         .exposureMin = 0.5f,
                         .exposureMax = 2.5f,
                         .wind = {1.0f, 0.0f, 0.5f}};
    LevelEntity factory{.id = 1, .name = "Factory", .model = "Factory.gltf"};
    LevelEntity alarm{.id = 2, .name = "Alarm \"west\"", .model = "Props/alarm.gltf"};
    alarm.transform.translation = {-10.5f, 8.4f, -47.25f};
    alarm.transform.rotation = glm::angleAxis(0.3f, glm::vec3(0.0f, 1.0f, 0.0f));
    alarm.game = scene::Tags{.kind = "alarm", .values = {{"rotation_speed", "-60"}}};
    LevelEntity beam{.id = 3, .name = "Beam", .parent = 2};
    beam.light = scene::Light{.type = renderer::LightType::Spot,
                              .color = {1.0f, 0.0f, 0.0f},
                              .intensity = 965.0f,
                              .range = 28.0f,
                              .innerAngle = glm::radians(16.0f),
                              .outerAngle = glm::radians(20.0f)};
    LevelEntity steam{.id = 4, .parent = 5};
    steam.transform.scale = {1.6f, 1.6f, 4.0f};
    steam.fog = scene::FogVolume{.density = 0.8f, .noise = 0.8f, .noiseVelocity = {0.0f, 0.1f, -0.5f}};
    LevelEntity leak{.id = 5, .name = "Leak"};
    leak.particles = scene::LevelParticles{.effect = "Effects/smoke_leak.effect.json",
                                           .burst = scene::ParticleBurst{.count = 3, .interval = 2.0f},
                                           .surface = scene::LevelNodeRef{.entity = 1, .node = "pit"}};
    leak.wind = scene::WindVolume{.velocity = {0.0f, 0.0f, -1.0f}, .gust = 0.5f};
    leak.grade = scene::ColorGradeVolume{.grade = {.temperature = 0.25f,
                                                   .lift = {0.0f, 0.01f, 0.0f},
                                                   .gamma = {0.9f, 1.0f, 1.1f},
                                                   .saturation = 0.6f,
                                                   .keepWarm = 0.8f,
                                                   .shadows = {0.9f, 1.0f, 0.95f},
                                                   .black = 0.02f,
                                                   .grain = 1.5f},
                                         .blend = 2.0f,
                                         .overlay = true,
                                         .weight = 0.5f};
    leak.attractor = scene::LevelAttractor{.effect = "Effects/flies.effect.json", .strength = 3.0f, .vortex = 2.0f};
    leak.weather = scene::LevelWeather{.effect = "Effects/rain.effect.json", .rate = 60.0f};
    leak.ribbon = scene::LevelRibbon{.effect = "Effects/arc.ribbon.json", .target = 2};
    leak.lightning =
        scene::LevelLightning{.bolt = "Effects/lightning.ribbon.json", .light = 3, .interval = {4.0f, 9.0f}};
    level.entities = {factory, alarm, beam, steam, leak};
    return level;
}

} // namespace

TEST(LevelFileTest, WritesAndReadsBackTheSameLevel) {
    const Level level = Everything();
    const core::Result<Level> parsed = ParseLevel(WriteLevel(level));
    ASSERT_TRUE(parsed.has_value()) << parsed.error().message;
    EXPECT_EQ(parsed->environment, level.environment);
    ASSERT_EQ(parsed->entities.size(), level.entities.size());
    for (std::size_t index = 0; index < level.entities.size(); ++index) {
        // Angles go through degrees: compare them close, then the rest exactly.
        LevelEntity read = parsed->entities[index];
        const LevelEntity& written = level.entities[index];
        if (read.light && written.light) {
            EXPECT_NEAR(read.light->innerAngle, written.light->innerAngle, 1e-6f);
            EXPECT_NEAR(read.light->outerAngle, written.light->outerAngle, 1e-6f);
            read.light->innerAngle = written.light->innerAngle;
            read.light->outerAngle = written.light->outerAngle;
        }
        EXPECT_NEAR(glm::dot(read.transform.rotation, written.transform.rotation), 1.0f, 1e-6f);
        read.transform.rotation = written.transform.rotation;
        EXPECT_EQ(read, written) << "entity " << written.id;
    }
}

TEST(LevelFileTest, WritingTwiceGivesTheSameText) {
    const std::string first = WriteLevel(Everything());
    const core::Result<Level> parsed = ParseLevel(first);
    ASSERT_TRUE(parsed.has_value()) << parsed.error().message;
    EXPECT_EQ(WriteLevel(*parsed), first);
}

TEST(LevelFileTest, LeavesDefaultsOut) {
    Level level;
    level.entities.push_back(LevelEntity{.id = 1});
    const std::string text = WriteLevel(level);
    EXPECT_EQ(text.find("transform"), std::string::npos) << text;
    EXPECT_EQ(text.find("environment\": {}"), text.find("environment")) << text;
}

TEST(LevelFileTest, ReadsAnglesInDegrees) {
    const core::Result<Level> parsed = ParseLevel(R"({"format": "daidalos-level", "version": 1, "entities": [
        {"id": 1, "light": {"type": "spot", "outer_angle": 45}}]})");
    ASSERT_TRUE(parsed.has_value()) << parsed.error().message;
    EXPECT_NEAR(parsed->entities[0].light->outerAngle, glm::radians(45.0f), 1e-6f);
}

TEST(LevelFileTest, ReadsGameTags) {
    const core::Result<Level> parsed = ParseLevel(R"({"format": "daidalos-level", "version": 1, "entities": [
        {"id": 1, "game": {"kind": "zombie", "patrol": "1:0:0|2:0:0"}}]})");
    ASSERT_TRUE(parsed.has_value()) << parsed.error().message;
    ASSERT_TRUE(parsed->entities[0].game.has_value());
    EXPECT_EQ(parsed->entities[0].game->kind, "zombie");
    EXPECT_EQ(parsed->entities[0].game->Value("patrol"), "1:0:0|2:0:0");
}

TEST(LevelFileTest, RefusesWhatItDoesNotKnow) {
    EXPECT_NE(ErrorOf(R"({"format": "daidalos-level", "version": 1, "entites": []})").find("entites"),
              std::string::npos);
    EXPECT_NE(ErrorOf(R"({"format": "daidalos-level", "version": 1, "entities": [
        {"id": 1, "light": {"intensty": 3}}]})")
                  .find("entities[0].light.intensty"),
              std::string::npos);
    EXPECT_NE(ErrorOf(R"({"format": "daidalos-level", "version": 2})").find("version"), std::string::npos);
    EXPECT_NE(ErrorOf(R"({"format": "something", "version": 1})").find("format"), std::string::npos);
    EXPECT_NE(ErrorOf("[1, 2").find("JSON"), std::string::npos);
}

TEST(LevelFileTest, RefusesBadIds) {
    EXPECT_NE(
        ErrorOf(R"({"format": "daidalos-level", "version": 1, "entities": [{"id": 1}, {"id": 1}]})").find("twice"),
        std::string::npos);
    EXPECT_NE(
        ErrorOf(R"({"format": "daidalos-level", "version": 1, "entities": [{"id": 1, "parent": 7}]})").find("parent 7"),
        std::string::npos);
    EXPECT_NE(ErrorOf(R"({"format": "daidalos-level", "version": 1, "entities": [
        {"id": 1, "parent": 2}, {"id": 2, "parent": 1}]})")
                  .find("ancestor"),
              std::string::npos);
    EXPECT_NE(ErrorOf(R"({"format": "daidalos-level", "version": 1, "entities": [{"id": 0}]})").find("id"),
              std::string::npos);
    EXPECT_NE(ErrorOf(R"({"format": "daidalos-level", "version": 1, "entities": [{"id": 1.5}]})").find("id"),
              std::string::npos);
}

TEST(LevelFileTest, ParsesTagsFromNodeNames) {
    const scene::Tags tags = scene::ParseTags("zombie;health=50;model=zombie.gltf");
    EXPECT_EQ(tags.kind, "zombie");
    EXPECT_EQ(tags.Value("health"), "50");
    EXPECT_EQ(tags.Value("model"), "zombie.gltf");
    EXPECT_FALSE(tags.Has("patrol"));
    EXPECT_EQ(scene::ParseTags("level").kind, "level");
    EXPECT_TRUE(scene::ParseTags("level").values.empty());
}

TEST(LevelFileTest, ListsEachModelOnce) {
    Level level = Everything();
    level.entities.push_back(LevelEntity{.id = 9, .model = "Props/alarm.gltf"});
    const std::vector<std::string> models = scene::LevelModels(level, "Factory/Factory.level.json");
    EXPECT_EQ(models, (std::vector<std::string>{"Factory/Factory.gltf", "Factory/Props/alarm.gltf"}));
}

TEST(LevelFileTest, MakesALevelOfABareModel) {
    const Level level = scene::LevelOfModel("Lantern/Lantern.gltf");
    ASSERT_EQ(level.entities.size(), 1u);
    EXPECT_EQ(level.entities[0].model, "Lantern.gltf");
    EXPECT_EQ(scene::LevelModels(level, "Lantern/Lantern.gltf"), (std::vector<std::string>{"Lantern/Lantern.gltf"}));
}

TEST(LevelFileTest, RelocateKeepsPathsOnTheSameFiles) {
    Level level;
    level.environment.skyFaces = "Sky/sky1";
    LevelEntity entity{.id = 1, .model = "Factory.gltf"};
    entity.particles = scene::LevelParticles{.effect = "Effects/dust.effect.json"};
    level.entities.push_back(entity);

    Level moved = level;
    scene::Relocate(moved, "Factory/Factory.level.json", "Levels/Test/Copy.level.json");
    EXPECT_EQ(moved.environment.skyFaces, "../../Factory/Sky/sky1");
    EXPECT_EQ(moved.entities[0].model, "../../Factory/Factory.gltf");
    EXPECT_EQ(moved.entities[0].particles->effect, "../../Factory/Effects/dust.effect.json");

    scene::Relocate(moved, "Levels/Test/Copy.level.json", "Root.level.json");
    EXPECT_EQ(moved.entities[0].model, "Factory/Factory.gltf");

    Level same = level;
    scene::Relocate(same, "Factory/Factory.level.json", "Factory/Other.level.json");
    EXPECT_EQ(same, level);
}

TEST(LevelFileTest, LightsKeepTheirProfileCookieAndAnimation) {
    Level level;
    LevelEntity entity{.id = 1, .name = "Tube"};
    entity.light = scene::Light{.type = renderer::LightType::Spot,
                                .profile = "Lights/downlight.ies",
                                .cookie = "Lights/fan_cookie.png",
                                .animation = {.pattern = scene::LightPattern::Buzz, .rate = 2.0f, .circuit = "hall"}};
    level.entities.push_back(entity);
    const core::Result<Level> read = ParseLevel(WriteLevel(level));
    ASSERT_TRUE(read.has_value()) << core::Format(read.error());
    EXPECT_EQ(*read, level);

    scene::Level moved = level;
    scene::Relocate(moved, "Factory/Factory.level.json", "Other/Copy.level.json");
    EXPECT_EQ(moved.entities[0].light->profile, "../Factory/Lights/downlight.ies");
    EXPECT_EQ(moved.entities[0].light->cookie, "../Factory/Lights/fan_cookie.png");
}

TEST(LevelFileTest, AnUnknownLightPatternIsAnError) {
    const std::string message = ErrorOf(R"({"format": "daidalos-level", "version": 1, "entities": [
        {"id": 1, "light": {"animation": {"pattern": "disco"}}}]})");
    EXPECT_NE(message.find("disco"), std::string::npos) << message;
}

TEST(LevelFileTest, EntitiesKeepWhichRaysSeeThem) {
    Level level;
    LevelEntity entity{.id = 1, .name = "Figure in the mirror"};
    entity.visibility = scene::RayVisibility{.camera = false, .indirect = false};
    level.entities.push_back(entity);
    const std::string text = WriteLevel(level);
    EXPECT_NE(text.find("\"camera\": false"), std::string::npos) << text;
    EXPECT_EQ(text.find("\"shadows\""), std::string::npos) << "Defaults are left out";
    const core::Result<Level> read = ParseLevel(text);
    ASSERT_TRUE(read.has_value()) << core::Format(read.error());
    EXPECT_EQ(*read, level);
}

TEST(LevelFileTest, DecalsKeepTheirImagesAndLook) {
    Level level;
    LevelEntity entity{.id = 1, .name = "Blood"};
    entity.decal =
        scene::Decal{.texture = "Decals/blood_splatter.png", .color = {0.9f, 0.8f, 0.8f}, .roughness = 0.25f};
    level.entities.push_back(entity);
    const core::Result<Level> read = ParseLevel(WriteLevel(level));
    ASSERT_TRUE(read.has_value()) << core::Format(read.error());
    EXPECT_EQ(*read, level);
    const std::string message = ErrorOf(R"({"format": "daidalos-level", "version": 1, "entities": [
        {"id": 1, "decal": {"opacity": 0.5}}]})");
    EXPECT_NE(message.find("texture"), std::string::npos) << message;
}

TEST(LevelFileTest, ADecalThatFlowsAndWhatHangsKeepHow) {
    Level level;
    LevelEntity blood{.id = 1, .name = "Blood"};
    blood.decal = scene::Decal{
        .texture = "blood.png", .flow = "blood_flow.png", .flowSeconds = 25.0f, .drySeconds = 90.0f, .enabled = false};
    level.entities.push_back(blood);
    LevelEntity lamp{.id = 2, .name = "Chandelier"};
    lamp.body = scene::Body{.mass = 12.0f};
    lamp.joints.push_back({.limited = true, .highest = glm::radians(20.0f), .friction = 0.2f});
    level.entities.push_back(lamp);
    const std::string written = WriteLevel(level);
    EXPECT_NE(written.find("20"), std::string::npos) << "Degrees in the file";
    const core::Result<Level> read = ParseLevel(written);
    ASSERT_TRUE(read.has_value()) << core::Format(read.error());
    EXPECT_EQ(read->entities[0], level.entities[0]);
    EXPECT_NEAR(read->entities[1].joints[0].highest, glm::radians(20.0f), 1e-5f);
    const std::string message = ErrorOf(R"({"format": "daidalos-level", "version": 1, "entities": [
        {"id": 1, "decal": {"texture": "a.png", "flow_seconds": 0}}]})");
    EXPECT_NE(message.find("flow_seconds"), std::string::npos) << message;
}

TEST(LevelFileTest, WetAreasKeepTheirWater) {
    Level level;
    LevelEntity entity{.id = 1, .name = "Flooded"};
    entity.wet = scene::WetVolume{
        .wetness = 0.8f, .puddles = 0.4f, .puddleHeight = 0.3f, .rain = 40.0f, .streaks = 0.5f, .dryingRate = 0.1f};
    level.entities.push_back(entity);
    const core::Result<Level> read = ParseLevel(WriteLevel(level));
    ASSERT_TRUE(read.has_value()) << core::Format(read.error());
    EXPECT_EQ(*read, level);
}

TEST(LevelFileTest, TriggersKeepTheirSequence) {
    Level level;
    LevelEntity entity{.id = 1, .name = "Scare"};
    entity.trigger = scene::Trigger{.sequence = "Sequences/boo.sequence.json", .once = false};
    level.entities.push_back(entity);
    const core::Result<Level> read = ParseLevel(WriteLevel(level));
    ASSERT_TRUE(read.has_value()) << core::Format(read.error());
    EXPECT_EQ(*read, level);
}

TEST(LevelFileTest, LooseObjectsKeepTheirBody) {
    Level level;
    LevelEntity entity{.id = 1, .name = "Crate", .model = "Props/crate.gltf"};
    entity.body = scene::Body{.size = {0.6f, 0.6f, 0.6f}, .center = {0.0f, 0.3f, 0.0f}, .mass = 15.0f};
    level.entities.push_back(entity);
    const core::Result<Level> read = ParseLevel(WriteLevel(level));
    ASSERT_TRUE(read.has_value()) << core::Format(read.error());
    EXPECT_EQ(*read, level);
}

TEST(LevelFileTest, LooseObjectsKeepTheirShapeAndSurface) {
    // ADR-0125: a drum that rolls, of its own friction, and a fast scrap of rubber.
    Level level;
    LevelEntity drum{.id = 1, .name = "Drum", .model = "Showcase/barrel_03/barrel_03.gltf"};
    drum.body = scene::Body{.shape = physics::ShapeKind::Cylinder,
                            .size = {0.64f, 0.93f, 0.64f},
                            .center = {0.0f, 0.465f, 0.0f},
                            .mass = 20.0f,
                            .surface = "metal",
                            .friction = 0.3f};
    LevelEntity scrap{.id = 2, .name = "Scrap"};
    scrap.body = scene::Body{.shape = physics::ShapeKind::Hull, .mass = 0.5f, .restitution = 0.7f, .fast = true};
    scrap.body->group = "chain"; // ADR-0128.
    level.entities.push_back(drum);
    level.entities.push_back(scrap);
    const std::string text = WriteLevel(level);
    const core::Result<Level> read = ParseLevel(text);
    ASSERT_TRUE(read.has_value()) << core::Format(read.error());
    EXPECT_EQ(*read, level);
    EXPECT_NE(text.find("\"cylinder\""), std::string::npos);
}

TEST(LevelFileTest, LooseObjectsKeepTheirJoints) {
    // ADR-0126: a door on a hinge of 0 to 100 degrees with a motor, and a crate on a rope to entity 7 that breaks.
    Level level;
    LevelEntity door{.id = 1, .name = "Door"};
    door.body = scene::Body{.mass = 30.0f};
    door.joints.push_back(
        {.kind = physics::JointKind::Hinge,
         .anchor = {-0.5f, 1.0f, 0.0f},
         .axis = {0.0f, 1.0f, 0.0f},
         .limited = true,
         .lowest = 0.0f,
         .highest = glm::radians(100.0f),
         .friction = 5.0f,
         .motor = {.mode = physics::MotorMode::Speed, .target = glm::radians(45.0f), .strength = 200.0f}});
    LevelEntity crate{.id = 2, .name = "Crate"};
    crate.body = scene::Body{};
    crate.joints.push_back({.kind = physics::JointKind::Distance,
                            .to = 7,
                            .toAnchor = {0.0f, -0.2f, 0.0f},
                            .limited = true,
                            .lowest = 0.0f,
                            .highest = 2.5f,
                            .breakForce = 800.0f});
    crate.joints.push_back({.kind = physics::JointKind::Fixed});
    level.entities = {door, crate};
    const std::string text = WriteLevel(level);
    const core::Result<Level> read = ParseLevel(text);
    ASSERT_TRUE(read.has_value()) << core::Format(read.error());
    ASSERT_EQ(read->entities.size(), 2u);
    // Degrees in the file come back as the same radians, to float precision.
    const scene::LevelJoint& hinge = read->entities[0].joints.at(0);
    EXPECT_NEAR(hinge.highest, glm::radians(100.0f), 1e-5f);
    EXPECT_NEAR(hinge.motor.target, glm::radians(45.0f), 1e-5f);
    EXPECT_NE(text.find("\"highest\": 100"), std::string::npos) << text;
    EXPECT_EQ(read->entities[1], level.entities[1]);
}

TEST(LevelFileTest, BadJointsAreErrors) {
    EXPECT_NE(ErrorOf(R"({"format": "daidalos-level", "version": 1, "entities": [
        {"id": 1, "name": "A", "joints": [{"kind": "glue"}]}]})")
                  .find("glue"),
              std::string::npos);
    EXPECT_NE(ErrorOf(R"({"format": "daidalos-level", "version": 1, "entities": [
        {"id": 1, "name": "A", "joints": [{"kind": "slider", "limits": {"lowest": 1, "highest": -1}}]}]})")
                  .find("lowest"),
              std::string::npos);
    EXPECT_NE(ErrorOf(R"({"format": "daidalos-level", "version": 1, "entities": [
        {"id": 1, "name": "A", "joints": {"kind": "point"}}]})")
                  .find("array"),
              std::string::npos);
}

TEST(LevelFileTest, ABodyWithoutAShapeIsABox) {
    // Levels written before ADR-0125 load unchanged.
    const core::Result<Level> read = ParseLevel(R"({"format": "daidalos-level", "version": 1, "entities": [
        {"id": 1, "name": "Crate", "body": {"size": [0.6, 0.6, 0.6], "mass": 15}}]})");
    ASSERT_TRUE(read.has_value()) << core::Format(read.error());
    ASSERT_TRUE(read->entities.front().body.has_value());
    const scene::Body& body = *read->entities.front().body;
    EXPECT_EQ(body.shape, physics::ShapeKind::Box);
    EXPECT_TRUE(body.surface.empty());
    EXPECT_FALSE(body.friction.has_value());
    EXPECT_FALSE(body.fast);
    // And are written as they were.
    EXPECT_EQ(WriteLevel(*read).find("shape"), std::string::npos);
}

TEST(LevelFileTest, AnUnknownBodyShapeIsAnError) {
    const std::string message = ErrorOf(R"({"format": "daidalos-level", "version": 1, "entities": [
        {"id": 1, "name": "Crate", "body": {"shape": "cone"}}]})");
    EXPECT_NE(message.find("cone"), std::string::npos) << message;
    EXPECT_NE(message.find("cylinder"), std::string::npos) << message;
}

TEST(LevelFileTest, EntitiesKeepWhatTheEditorKeeps) {
    Level level;
    LevelEntity entity{.id = 1, .name = "Lamp"};
    entity.editing = scene::LevelEditing{.folder = "Lights/Hall", .hidden = true, .locked = true};
    level.entities.push_back(entity);
    level.entities.push_back(LevelEntity{.id = 2, .name = "Plain"});
    const std::string text = WriteLevel(level);
    const core::Result<Level> read = ParseLevel(text);
    ASSERT_TRUE(read.has_value()) << core::Format(read.error());
    EXPECT_EQ(*read, level);
    // Written only where it is not the default.
    EXPECT_EQ(text.find("\"editor\""), text.rfind("\"editor\""));
}

TEST(LevelFileTest, EntitiesKeepTheirPrefab) {
    Level level;
    level.entities.push_back(LevelEntity{.id = 1, .name = "Alarm", .prefab = "Prefabs/alarm_beams.prefab.json"});
    const core::Result<Level> read = ParseLevel(WriteLevel(level));
    ASSERT_TRUE(read.has_value()) << core::Format(read.error());
    EXPECT_EQ(*read, level);
    EXPECT_TRUE(scene::IsPrefabPath("Prefabs/alarm_beams.prefab.json"));
    EXPECT_FALSE(scene::IsPrefabPath("Factory.level.json"));
    EXPECT_FALSE(scene::IsPrefabPath(".prefab.json"));
}

TEST(LevelFileTest, RelocateMovesPrefabsAndSequences) {
    Level level;
    LevelEntity entity{.id = 1, .prefab = "Prefabs/alarm_beams.prefab.json"};
    entity.trigger = scene::Trigger{.sequence = "Sequences/boo.sequence.json"};
    level.entities.push_back(entity);
    scene::Relocate(level, "Factory/Factory.level.json", "Levels/Copy.level.json");
    EXPECT_EQ(level.entities[0].prefab, "../Factory/Prefabs/alarm_beams.prefab.json");
    EXPECT_EQ(level.entities[0].trigger->sequence, "../Factory/Sequences/boo.sequence.json");
}

TEST(LevelFileTest, VisibilityCellsKeepTheirBox) {
    Level level;
    LevelEntity room{.id = 1, .name = "Cell hall"};
    room.transform.scale = {40.0f, 8.0f, 37.0f};
    room.cell = scene::VisibilityCell{};
    LevelEntity off{.id = 2, .name = "Cell off"};
    off.cell = scene::VisibilityCell{.enabled = false};
    level.entities = {room, off};
    const core::Result<Level> read = ParseLevel(WriteLevel(level));
    ASSERT_TRUE(read.has_value()) << core::Format(read.error());
    EXPECT_EQ(*read, level);
}

TEST(LevelFileTest, PrefabCopiesKeepTheirOverrides) {
    Level level;
    LevelEntity placer{.id = 1, .name = "Lamp", .prefab = "Prefabs/lamp.prefab.json"};
    math::Transform moved;
    moved.translation = glm::vec3(0.0f, 2.0f, 0.0f);
    placer.overrides.push_back(scene::PrefabOverride{.part = 2, .transform = moved});
    placer.overrides.push_back(scene::PrefabOverride{.part = 3, .removed = true});
    placer.overrides.push_back(scene::PrefabOverride{.part = 4, .light = scene::Light{.intensity = 3.0f}});
    placer.overrides.push_back(scene::PrefabOverride{.part = 5, .model = "other.gltf"});
    level.entities.push_back(placer);
    const core::Result<Level> read = ParseLevel(WriteLevel(level));
    ASSERT_TRUE(read.has_value()) << core::Format(read.error());
    EXPECT_EQ(*read, level);
}

TEST(LevelFileTest, OverridesChangeOnlyWhatTheySay) {
    Level prefab;
    prefab.entities.push_back(LevelEntity{.id = 1, .name = "Base", .model = "base.gltf"});
    prefab.entities.push_back(LevelEntity{.id = 2, .name = "Arm", .parent = 1, .model = "arm.gltf"});
    prefab.entities.push_back(LevelEntity{.id = 3, .name = "Bulb", .parent = 2});
    prefab.entities.back().light = scene::Light{.intensity = 10.0f};
    prefab.entities.push_back(LevelEntity{.id = 4, .name = "Sign", .model = "sign.gltf"});

    math::Transform raised;
    raised.translation = glm::vec3(0.0f, 1.0f, 0.0f);
    const std::vector<scene::PrefabOverride> overrides{
        {.part = 1, .transform = raised},
        {.part = 2, .removed = true},
        {.part = 4, .model = "warning.gltf"},
        {.part = 99, .removed = true}, // A part the prefab no longer has.
    };
    const Level placed = scene::ApplyOverrides(prefab, overrides);
    ASSERT_EQ(placed.entities.size(), 2U); // The arm went with its bulb.
    EXPECT_EQ(placed.Find(1)->transform.translation, raised.translation);
    EXPECT_EQ(placed.Find(1)->model, "base.gltf");
    EXPECT_EQ(placed.Find(4)->model, "warning.gltf");

    LevelEntity edited = prefab.entities[2];
    edited.light->intensity = 20.0f;
    const std::optional<scene::PrefabOverride> change = scene::OverrideOf(prefab.entities[2], edited);
    ASSERT_TRUE(change.has_value());
    EXPECT_EQ(change->part, 3U);
    EXPECT_FLOAT_EQ(change->light->intensity, 20.0f);
    EXPECT_FALSE(change->transform.has_value());
    EXPECT_FALSE(scene::OverrideOf(prefab.entities[2], prefab.entities[2]).has_value());
}

TEST(LevelFileTest, AmbientSoundsKeepTheirClipAndReach) {
    Level level;
    LevelEntity hum{.id = 1, .name = "Hum"};
    hum.sound = scene::LevelSound{.clip = "Sounds/hum.wav", .volume = 0.4f, .maxDistance = 12.0f, .followsLight = true};
    level.entities.push_back(hum);
    // Rain that fills a garden and the yard beside it (ADR-0234).
    LevelEntity rain{.id = 2, .name = "Rain"};
    rain.sound = scene::LevelSound{
        .clip = "Sounds/rain.wav",
        .area = {{.size = {22.0f, 14.0f, 18.0f}}, {.center = {5.0f, 1.0f, 15.0f}, .size = {12.0f, 14.0f, 14.0f}}}};
    level.entities.push_back(rain);
    const core::Result<Level> read = ParseLevel(WriteLevel(level));
    ASSERT_TRUE(read.has_value()) << core::Format(read.error());
    EXPECT_EQ(*read, level);
    Level moved = level;
    scene::Relocate(moved, "Factory/Factory.level.json", "Other/Copy.level.json");
    EXPECT_EQ(moved.entities[0].sound->clip, "../Factory/Sounds/hum.wav");
}

TEST(LevelFileTest, ClothsKeepTheirSizeWeightAndLook) {
    // ADR-0186: a velvet curtain in folds, and a net one with the defaults but its size.
    Level level;
    LevelEntity velvet{.id = 1, .name = "Curtain"};
    velvet.cloth = scene::LevelCloth{.size = {1.4f, 3.1f},
                                     .gather = 0.55f,
                                     .folds = 5,
                                     .weight = 0.4f,
                                     .limp = 0.45f,
                                     .color = {0.3f, 0.04f, 0.05f},
                                     .material = "Kit/Materials/velvet",
                                     .tile = 0.5f,
                                     .sheen = 0.9f};
    LevelEntity net{.id = 2, .name = "Net"};
    net.cloth = scene::LevelCloth{.size = {1.0f, 2.2f}};
    level.entities = {velvet, net};
    const std::string text = WriteLevel(level);
    const core::Result<Level> read = ParseLevel(text);
    ASSERT_TRUE(read.has_value()) << core::Format(read.error());
    EXPECT_EQ(*read, level);
    EXPECT_EQ(WriteLevel(*read), text);
    // Its textures are the level's, and follow it when it is saved elsewhere; a block's too.
    level.entities[1].block = scene::LevelBlock{.material = "Kit/Materials/plaster"};
    scene::Relocate(level, "Manor/Manor.level.json", "Other/Copy.level.json");
    EXPECT_EQ(level.entities[0].cloth->material, "../Manor/Kit/Materials/velvet");
    EXPECT_EQ(level.entities[1].block->material, "../Manor/Kit/Materials/plaster");
}

TEST(LevelFileTest, AClothOfNoSizeOrWeightIsAnError) {
    const auto error = [](std::string_view cloth) {
        return ErrorOf(std::string(R"({"format": "daidalos-level", "version": 1, "entities": [{"id": 1, "cloth": )") +
                       std::string(cloth) + "}]}");
    };
    EXPECT_NE(error(R"({"size": [0, 2]})").find("entities[0].cloth.size"), std::string::npos);
    EXPECT_NE(error(R"({"size": [1, 2], "gather": 0.1})").find("entities[0].cloth.gather"), std::string::npos);
    EXPECT_NE(error(R"({"size": [1, 2], "weight": 0})").find("entities[0].cloth.weight"), std::string::npos);
    EXPECT_NE(error(R"({"size": [1, 2], "limp": 1.5})").find("entities[0].cloth.limp"), std::string::npos);
    EXPECT_NE(error(R"({"size": [1, 2], "tile": -1})").find("entities[0].cloth.tile"), std::string::npos);
    EXPECT_NE(error(R"({"size": [1, 2], "wieght": 0.3})").find("entities[0].cloth.wieght"), std::string::npos);
    // Its size alone is enough.
    const core::Result<Level> read = ParseLevel(R"({"format": "daidalos-level", "version": 1, "entities": [
        {"id": 1, "cloth": {"size": [1.2, 2.5]}}]})");
    ASSERT_TRUE(read.has_value()) << core::Format(read.error());
    EXPECT_EQ(read->entities[0].cloth, (scene::LevelCloth{.size = {1.2f, 2.5f}}));
}

TEST(LevelFileTest, ALevelWithABrokenTransformIsNotSaved) {
    // A rotation that is not a number cannot be written as JSON: the save is refused, names the entity, and the
    // file keeps what it had.
    const std::filesystem::path file = std::filesystem::temp_directory_path() / "daidalos-broken.level.json";
    Level good;
    good.entities.push_back(LevelEntity{.id = 1, .name = "Lamp"});
    ASSERT_TRUE(scene::SaveLevelFile(file, good).has_value());
    EXPECT_EQ(scene::FindBrokenTransform(good), nullptr);

    Level broken = good;
    broken.entities[0].transform.rotation.x = std::numeric_limits<float>::quiet_NaN();
    ASSERT_EQ(scene::FindBrokenTransform(broken), &broken.entities[0]);
    const core::Result<void> saved = scene::SaveLevelFile(file, broken);
    ASSERT_FALSE(saved.has_value());
    EXPECT_NE(core::Format(saved.error()).find("Lamp"), std::string::npos);
    const core::Result<Level> kept = scene::LoadLevelFile(file);
    ASSERT_TRUE(kept.has_value()) << core::Format(kept.error());
    EXPECT_EQ(*kept, good);
    std::filesystem::remove(file);
}

TEST(LevelFileTest, ANumberTooLargeForTheEngineIsRefused) {
    // As a float it would be infinite, and the level saved again a file that cannot be read (ADR-0205).
    const auto level = [](std::string_view x) {
        return std::format(R"({{"format": "daidalos-level", "version": 1, "entities": [
            {{"id": 1, "name": "Lamp", "transform": {{"translation": [{}, 0, 0]}}}}]}})",
                           x);
    };
    EXPECT_TRUE(scene::ParseLevel(level("1000")).has_value());
    const core::Result<scene::Level> refused = scene::ParseLevel(level("1e39"));
    ASSERT_FALSE(refused.has_value());
    EXPECT_NE(refused.error().message.find("out of range"), std::string::npos) << refused.error().message;
}

TEST(LevelFileTest, AMoverComesBackAsItWent) {
    scene::Level level;
    scene::LevelEntity lift{.id = 1, .name = "lift"};
    lift.mover = scene::Mover{
        .stops = {{.offset = {0.0f, 3.0f, 0.0f}}, {.offset = {0.0f, 3.0f, 0.0f}, .turn = {0.0f, 0.0f, 1.0f, 0.0f}}},
        .speed = 0.8f,
        .wait = 5.0f,
        .cycle = true};
    level.entities = {lift};
    const std::string text = scene::WriteLevel(level);
    const core::Result<scene::Level> read = scene::ParseLevel(text);
    ASSERT_TRUE(read.has_value()) << core::Format(read.error());
    EXPECT_EQ(*read, level);
    EXPECT_EQ(scene::WriteLevel(*read), text);
    for (const char* wrong : {R"({"speed": 0})", R"({"acceleration": -1})", R"({"wait": -1})", R"({"stops": 3})",
                              R"({"stops": [{"ofset": [0, 1, 0]}]})", R"({"stops": [{"turn": [0, 0, 0, 0]}]})"}) {
        const std::string file =
            std::string(R"({"format": "daidalos-level", "version": 1, "entities": [{"id": 1, "mover": )") + wrong +
            "}]}";
        const core::Result<scene::Level> refused = scene::ParseLevel(file);
        ASSERT_FALSE(refused.has_value()) << wrong;
        EXPECT_NE(core::Format(refused.error()).find("entities[0].mover"), std::string::npos)
            << core::Format(refused.error());
    }
}

TEST(LevelFileTest, ALinkComesBackAsItWent) {
    using navigation::NavWay;
    scene::Level level;
    scene::LevelEntity window{.id = 1, .name = "window", .link = scene::Link{}};
    scene::LevelEntity drop{.id = 2, .name = "drop"};
    drop.link = scene::Link{.way = NavWay::Drop, .to = {0.0f, -3.0f, -1.2f}, .both = false, .sill = 1.0f};
    scene::LevelEntity vent{.id = 3, .name = "vent"};
    vent.link = scene::Link{.way = NavWay::Crawl, .to = {0.0f, 0.0f, -2.5f}, .both = true, .sill = 0.0f};
    scene::LevelEntity shelf{.id = 4, .name = "bookcase", .body = scene::Body{.mass = 90.0f, .blocks = true}};
    level.entities = {window, drop, vent, shelf};
    const std::string text = scene::WriteLevel(level);
    const core::Result<scene::Level> read = scene::ParseLevel(text);
    ASSERT_TRUE(read.has_value()) << core::Format(read.error());
    EXPECT_EQ(*read, level);
    EXPECT_EQ(scene::WriteLevel(*read), text);
    for (const char* wrong : {R"({"way": "ladder"})", R"({"way": "door"})", R"({"to": [0, 0, 0]})", R"({"sill": -1})",
                              R"({"way": "drop", "both": true})", R"({"wey": "drop"})"}) {
        const std::string file =
            std::string(R"({"format": "daidalos-level", "version": 1, "entities": [{"id": 1, "link": )") + wrong +
            "}]}";
        const core::Result<scene::Level> refused = scene::ParseLevel(file);
        ASSERT_FALSE(refused.has_value()) << wrong;
        EXPECT_NE(core::Format(refused.error()).find("entities[0].link"), std::string::npos)
            << core::Format(refused.error());
    }
}

TEST(LevelFileTest, ALadderComesBackAsItWent) {
    scene::Level level;
    scene::LevelEntity shelf{.id = 1, .name = "shelf ladder"};
    shelf.ladder = scene::Ladder{.foot = {0.0f, 0.0f, 0.67f},
                                 .lean = glm::radians(11.0f),
                                 .first = 0.28f,
                                 .spacing = 0.28f,
                                 .rungs = 10,
                                 .floor = 0.0f,
                                 .treads = true,
                                 .surface = "metal"};
    level.entities = {shelf, scene::LevelEntity{.id = 2, .name = "plain", .ladder = scene::Ladder{}}};
    const std::string text = scene::WriteLevel(level);
    const core::Result<scene::Level> read = scene::ParseLevel(text);
    ASSERT_TRUE(read.has_value()) << core::Format(read.error());
    ASSERT_TRUE(read->entities[0].ladder.has_value());
    EXPECT_EQ(read->entities[0].ladder->floor, 0.0f);
    EXPECT_NEAR(read->entities[0].ladder->lean, glm::radians(11.0f), 1e-5f);
    EXPECT_EQ(read->entities[1], level.entities[1]);
    EXPECT_EQ(scene::WriteLevel(*read), text);
    for (const char* wrong : {R"({"spacing": 0})", R"({"rungs": 1})", R"({"rungs": 2.5})", R"({"width": 0})",
                              R"({"first": -1})", R"({"lean": 60})", R"({"rung": 3})"}) {
        const std::string file =
            std::string(R"({"format": "daidalos-level", "version": 1, "entities": [{"id": 1, "ladder": )") + wrong +
            "}]}";
        const core::Result<scene::Level> refused = scene::ParseLevel(file);
        ASSERT_FALSE(refused.has_value()) << wrong;
        EXPECT_NE(core::Format(refused.error()).find("entities[0].ladder"), std::string::npos)
            << core::Format(refused.error());
    }
}

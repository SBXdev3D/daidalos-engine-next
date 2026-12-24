// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/math/Transform.hpp>
#include <daidalos/resources/ModelData.hpp>
#include <daidalos/scene/Blocks.hpp>
#include <daidalos/scene/Level.hpp>
#include <daidalos/scene/Sequence.hpp>

#include <glm/geometric.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

using namespace daidalos;
using scene::BlockShape;
using scene::LevelBlock;

namespace {

/// Every triangle's winding agrees with its vertices' normals, and the mesh stands on y = 0 within its size.
void ExpectWellMade(const resources::ModelData& model, const glm::vec3& size) {
    ASSERT_EQ(model.primitives.size(), 1U);
    ASSERT_EQ(model.nodes.size(), 1U);
    EXPECT_EQ(model.nodes[0].name, "level"); // The game takes it as level geometry.
    const resources::MeshData& mesh = model.primitives[0].mesh;
    ASSERT_EQ(mesh.indices.size() % 3, 0U);
    glm::vec3 low(1e9f);
    glm::vec3 high(-1e9f);
    for (const resources::Vertex& vertex : mesh.vertices) {
        low = glm::min(low, vertex.position);
        high = glm::max(high, vertex.position);
    }
    EXPECT_NEAR(low.y, 0.0f, 1e-5f);
    EXPECT_NEAR(high.y, size.y, 1e-4f);
    EXPECT_NEAR(high.x - low.x, size.x, 1e-3f);
    EXPECT_NEAR(high.z - low.z, size.z, 1e-3f);
    for (std::size_t index = 0; index < mesh.indices.size(); index += 3) {
        const resources::Vertex& a = mesh.vertices[mesh.indices[index]];
        const resources::Vertex& b = mesh.vertices[mesh.indices[index + 1]];
        const resources::Vertex& c = mesh.vertices[mesh.indices[index + 2]];
        const glm::vec3 face = glm::cross(b.position - a.position, c.position - a.position);
        EXPECT_GT(glm::dot(face, a.normal + b.normal + c.normal), 0.0f) << "triangle " << index / 3;
    }
}

} // namespace

TEST(BlocksTest, EveryShapeIsWellMade) {
    for (const BlockShape shape : {BlockShape::Box, BlockShape::Stairs, BlockShape::Ramp, BlockShape::Cylinder}) {
        const LevelBlock block{.shape = shape, .size = {3.0f, 1.5f, 4.0f}, .steps = 6, .sides = 12};
        SCOPED_TRACE(static_cast<int>(shape));
        ExpectWellMade(scene::MakeBlockModel(block), block.size);
    }
}

TEST(BlocksTest, StairsHaveTheirStepsAndTheColorIsTheMaterials) {
    const LevelBlock stairs{.shape = BlockShape::Stairs, .steps = 5, .color = {1.0f, 0.0f, 0.0f}};
    const resources::ModelData model = scene::MakeBlockModel(stairs);
    EXPECT_EQ(model.primitives[0].mesh.indices.size(), 5U * 6U * 6U); // Five boxes of six quads.
    EXPECT_EQ(model.materials[0].baseColorFactor, glm::vec4(1.0f, 0.0f, 0.0f, 1.0f));
    EXPECT_NE(scene::BlockKey(stairs), scene::BlockKey(LevelBlock{.shape = BlockShape::Stairs, .steps = 6}));
}

TEST(BlocksTest, ABlockIsMadeOfItsSurface) {
    // ADR-0153: what a block is made of is its sound and what shots throw up; concrete unless said.
    EXPECT_EQ(scene::MakeBlockModel(LevelBlock{}).materials[0].surface, "concrete");
    const LevelBlock stone{.surface = "stone"};
    EXPECT_EQ(scene::MakeBlockModel(stone).materials[0].surface, "stone");
    EXPECT_NE(scene::BlockKey(stone), scene::BlockKey(LevelBlock{}));
}

TEST(BlocksTest, ABlockCoveredWithATextureSetTilesIt) {
    // ADR-0159: a set's three textures, from the level's folder, laid every tile meters; its color tints them,
    // and its relief makes the set's alpha a height.
    const LevelBlock plain{.size = {4.0f, 1.0f, 2.0f}};
    const LevelBlock floor{.size = {4.0f, 1.0f, 2.0f},
                           .color = {0.8f, 0.7f, 0.6f},
                           .material = "Kit/Materials/wood_floor",
                           .tile = 2.0f,
                           .relief = 0.003f};
    const resources::ModelData model = scene::MakeBlockModel(floor, "Manor");
    ASSERT_EQ(model.images.size(), 3U);
    EXPECT_EQ(model.images[0].file, std::filesystem::path("Manor/Kit/Materials/wood_floor_d.ktx2"));
    EXPECT_EQ(model.images[0].use, resources::TextureUse::Color);
    EXPECT_EQ(model.images[1].use, resources::TextureUse::Normal);
    EXPECT_EQ(model.images[2].use, resources::TextureUse::Data);
    const resources::MaterialData& material = model.materials[0];
    EXPECT_EQ(material.baseColorFactor, glm::vec4(0.8f, 0.7f, 0.6f, 1.0f));
    EXPECT_EQ(material.metallicRoughnessImage, 2U);
    EXPECT_FLOAT_EQ(material.heightScale, 0.003f);
    // Half the texture coordinates of the plain block's: a texture every two meters.
    const resources::ModelData without = scene::MakeBlockModel(plain);
    ASSERT_EQ(model.primitives[0].mesh.vertices.size(), without.primitives[0].mesh.vertices.size());
    for (std::size_t index = 0; index < without.primitives[0].mesh.vertices.size(); ++index) {
        EXPECT_EQ(model.primitives[0].mesh.vertices[index].uv, without.primitives[0].mesh.vertices[index].uv * 0.5f);
    }
    EXPECT_TRUE(without.images.empty());
    EXPECT_NE(scene::BlockKey(floor), scene::BlockKey(LevelBlock{.size = {4.0f, 1.0f, 2.0f}, .color = floor.color}));

    scene::Level level;
    scene::LevelEntity entity{.id = 1, .name = "Floor"};
    entity.block = floor;
    level.entities.push_back(entity);
    const core::Result<scene::Level> read = scene::ParseLevel(scene::WriteLevel(level));
    ASSERT_TRUE(read.has_value()) << core::Format(read.error());
    EXPECT_EQ(*read, level);
}

TEST(BlocksTest, TheManorsLevelsFindEveryFile) {
    // ADR-0159, ADR-0160: the kit's and the props' models load, and every texture they, the textured blocks and the
    // decals name is there. (The first kit's own room went with its pieces, ADR-0176.)
    const std::filesystem::path manor = std::filesystem::path(DAI_PROJECT_ASSET_DIR) / "Manor";
    for (const char* name : {"Manor.level.json", "TestRoom.level.json"}) {
        const core::Result<scene::Level> level = scene::LoadLevelFile(manor / name);
        ASSERT_TRUE(level.has_value()) << name << ": " << core::Format(level.error());
        for (const scene::LevelEntity& entity : level->entities) {
            if (!entity.model.empty()) {
                const std::filesystem::path file = manor / entity.model;
                const core::Result<resources::ModelData> model = resources::LoadModelFile(file);
                ASSERT_TRUE(model.has_value()) << entity.name << ": " << core::Format(model.error());
                for (const resources::ImageSource& image : model->images) {
                    EXPECT_TRUE(image.file.empty() || std::filesystem::exists(image.file))
                        << entity.name << ": " << image.file.string();
                }
            }
            if (entity.block && !entity.block->material.empty()) {
                for (const char* ending : {"_d.ktx2", "_n.ktx2", "_mr.ktx2"}) {
                    EXPECT_TRUE(std::filesystem::exists(manor / (entity.block->material + ending)))
                        << entity.name << ": " << entity.block->material << ending;
                }
            }
            if (entity.decal) {
                EXPECT_TRUE(std::filesystem::exists(manor / entity.decal->texture)) << entity.name;
            }
        }
    }
}

TEST(BlocksTest, AHiddenBlockKeepsItsFlagInTheLevelFile) {
    // ADR-0170: a block hidden in the game is still its level's walls and floors, under a model drawn in its
    // place. A block that is drawn does not say so in its file.
    scene::Level level;
    scene::LevelEntity entity{.id = 1, .name = "Stairs"};
    entity.block = LevelBlock{.shape = BlockShape::Stairs, .size = {4.0f, 4.0f, 8.0f}, .steps = 22, .hidden = true};
    level.entities.push_back(entity);
    const std::string written = scene::WriteLevel(level);
    EXPECT_NE(written.find("\"hidden\""), std::string::npos);
    const core::Result<scene::Level> read = scene::ParseLevel(written);
    ASSERT_TRUE(read.has_value()) << core::Format(read.error());
    EXPECT_EQ(*read, level);
    ASSERT_TRUE(read->entities[0].block.has_value());
    EXPECT_TRUE(read->entities[0].block->hidden);
    level.entities[0].block->hidden = false;
    EXPECT_EQ(scene::WriteLevel(level).find("\"hidden\""), std::string::npos);
}

TEST(BlocksTest, TheManorsDoorsFillTheirDoorways) {
    // ADR-0170: a leaf hung in a doorway leaves no more than its lining and its clearance (33 mm) between itself
    // and the wall beside and over it, and no more than its clearance over the floor. The grey box's doorways were
    // 10 cm higher than their doors. ADR-0179: a pair's leaves leave nothing between them, each reaching across
    // the clearance and into the other's stile with a tongue; the room behind showed there as a bright hair.
    struct Box {
        glm::vec3 low{0.0f};
        glm::vec3 high{0.0f};
    };
    const std::filesystem::path manor = std::filesystem::path(DAI_PROJECT_ASSET_DIR) / "Manor";
    const core::Result<scene::Level> level = scene::LoadLevelFile(manor / "Manor.level.json");
    ASSERT_TRUE(level.has_value()) << core::Format(level.error());
    std::vector<Box> walls;
    for (const scene::LevelEntity& entity : level->entities) {
        if (entity.block && entity.block->shape == BlockShape::Box) {
            const glm::vec3 half(entity.block->size.x * 0.5f, 0.0f, entity.block->size.z * 0.5f);
            walls.push_back({entity.transform.translation - half,
                             entity.transform.translation + half + glm::vec3(0.0f, entity.block->size.y, 0.0f)});
        }
    }
    std::map<std::string, Box, std::less<>> bounds;
    std::vector<std::pair<std::string, Box>> leaves;
    for (const scene::LevelEntity& entity : level->entities) {
        if (!entity.game || (entity.game->kind != "door" && entity.game->kind != "door_leaf") || entity.model.empty()) {
            continue;
        }
        if (!bounds.contains(entity.model)) {
            const core::Result<resources::ModelData> model = resources::LoadModelFile(manor / entity.model);
            ASSERT_TRUE(model.has_value()) << entity.name << ": " << core::Format(model.error());
            Box box{glm::vec3(1e9f), glm::vec3(-1e9f)};
            for (const resources::ModelPrimitive& primitive : model->primitives) {
                for (const resources::Vertex& vertex : primitive.mesh.vertices) {
                    box.low = glm::min(box.low, vertex.position);
                    box.high = glm::max(box.high, vertex.position);
                }
            }
            bounds.emplace(entity.model, box);
        }
        const Box& own = bounds.find(entity.model)->second;
        const glm::mat4 placed = math::ToMatrix(entity.transform);
        Box box{glm::vec3(1e9f), glm::vec3(-1e9f)};
        for (int corner = 0; corner < 8; ++corner) {
            const glm::vec3 at = math::TransformPoint(placed, glm::vec3((corner & 1) != 0 ? own.high.x : own.low.x,
                                                                        (corner & 2) != 0 ? own.high.y : own.low.y,
                                                                        (corner & 4) != 0 ? own.high.z : own.low.z));
            box.low = glm::min(box.low, at);
            box.high = glm::max(box.high, at);
        }
        leaves.emplace_back(entity.name, box);
    }
    EXPECT_GE(leaves.size(), 29U);
    std::size_t paired = 0;
    constexpr float kLining = 0.034f;
    constexpr float kFloor = 0.012f;
    constexpr float kTongues = 0.016f; // What two tongues reach into one another, and a little.
    for (const auto& [name, leaf] : leaves) {
        // The leaf's width runs along x or z; its thickness is across.
        const int along = leaf.high.x - leaf.low.x > leaf.high.z - leaf.low.z ? 0 : 2;
        const int across = 2 - along;
        const glm::vec3 middle = (leaf.low + leaf.high) * 0.5f;
        float over = 1e9f;
        float under = 1e9f;
        float before = 1e9f;
        float after = 1e9f;
        float pair = 1e9f;
        for (const Box& wall : walls) {
            const bool above = wall.low[along] < middle[along] && middle[along] < wall.high[along] &&
                               wall.low[across] <= middle[across] + 0.01f &&
                               middle[across] - 0.01f <= wall.high[across];
            if (above && wall.low.y >= leaf.high.y - 0.001f) {
                over = std::min(over, wall.low.y - leaf.high.y);
            }
            if (above && wall.high.y <= leaf.low.y + 0.001f) {
                under = std::min(under, leaf.low.y - wall.high.y);
            }
        }
        // What stands beside the leaf, which may reach into it by so much.
        const auto stands = [&](const Box& wall, float into, bool leafOfThePair) {
            const bool levelWith = wall.low.y < middle.y && middle.y < wall.high.y &&
                                   wall.low[across] <= middle[across] + 0.05f &&
                                   middle[across] - 0.05f <= wall.high[across];
            if (levelWith && wall.high[along] <= leaf.low[along] + into && wall.low[along] < leaf.low[along]) {
                const float gap = leaf.low[along] - wall.high[along];
                before = std::min(before, gap);
                pair = leafOfThePair && gap < kLining ? std::min(pair, gap) : pair;
            }
            if (levelWith && wall.low[along] >= leaf.high[along] - into && wall.high[along] > leaf.high[along]) {
                const float gap = wall.low[along] - leaf.high[along];
                after = std::min(after, gap);
                pair = leafOfThePair && gap < kLining ? std::min(pair, gap) : pair;
            }
        };
        for (const Box& wall : walls) {
            stands(wall, 0.001f, false);
        }
        for (const auto& [other, box] : leaves) {
            if (other != name) {
                stands(box, kTongues, true);
            }
        }
        EXPECT_LE(over, kLining) << name << ": the gap over it";
        EXPECT_LE(before, kLining) << name << ": the gap beside it";
        EXPECT_LE(after, kLining) << name << ": the gap beside it";
        EXPECT_LE(under, kFloor) << name << ": the gap under it";
        EXPECT_GT(under, 0.0f) << name << ": it drags on the floor";
        if (pair < 1e8f) {
            EXPECT_LE(pair, 0.0f) << name << ": the room behind shows between it and its pair's other leaf";
            ++paired;
        }
    }
    EXPECT_EQ(paired, 16U); // Eight pairs.
}

TEST(BlocksTest, WhatSleepsInTheManorHasSomethingToWakeIt) {
    // ADR-0162: what waits for a name ("wakes") is nowhere until a sequence says "wake" and that name. Every such
    // name is said by a sequence that one of the level's triggers or puzzles plays, and none is said for nothing.
    const std::filesystem::path manor = std::filesystem::path(DAI_PROJECT_ASSET_DIR) / "Manor";
    const core::Result<scene::Level> level = scene::LoadLevelFile(manor / "Manor.level.json");
    ASSERT_TRUE(level.has_value()) << core::Format(level.error());
    std::map<std::string, int, std::less<>> waiting;
    std::map<std::string, int, std::less<>> woken;
    for (const scene::LevelEntity& entity : level->entities) {
        if (entity.game && entity.game->Has("wakes")) {
            ++waiting[std::string(entity.game->Value("wakes"))];
        }
        // A trigger's sequence, or the one a puzzle plays once solved (ADR-0208), whose path is the game's.
        std::filesystem::path played;
        if (entity.trigger) {
            played = manor / entity.trigger->sequence;
        } else if (entity.game && entity.game->kind == "puzzle" && entity.game->Has("sequence")) {
            played = manor.parent_path() / entity.game->Value("sequence");
        } else {
            continue;
        }
        std::ifstream file(played, std::ios::binary);
        ASSERT_TRUE(file.is_open()) << entity.name << ": " << played;
        const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        const core::Result<scene::Sequence> sequence = scene::ParseSequence(text, played.string());
        ASSERT_TRUE(sequence.has_value()) << entity.name << ": " << core::Format(sequence.error());
        for (const scene::Cue& cue : sequence->cues) {
            if (cue.kind == scene::Cue::Kind::Event && cue.name.starts_with("wake ")) {
                ++woken[cue.name.substr(5)];
            }
        }
    }
    EXPECT_FALSE(waiting.empty());
    for (const auto& [name, count] : waiting) {
        EXPECT_TRUE(woken.contains(name)) << count << " wait for '" << name << "', which nothing says";
    }
    for (const auto& [name, count] : woken) {
        EXPECT_TRUE(waiting.contains(name)) << "'wake " << name << "' wakes nothing";
    }
}

TEST(BlocksTest, TheManorsTriggersNameWhatIsThere) {
    // ADR-0163: a trigger's sequence finds what it plays on by name (the wardrobe that opens, the sash that
    // breaks, where a sound comes from). A name the level does not have would do nothing, and say nothing.
    // ADR-0164: the same for the sequence a solved puzzle plays (the boiler's valves), and every clip and effect
    // a sequence names is a file under the assets' root. A trigger's sequence is a path beside its level; a
    // puzzle's is a tag the game hands to Scene::PlaySequenceFile as it is, a path under the assets' root.
    // ADR-0165: so is the sequence a creature's death plays (the boss's, which lets the chapel's door go).
    const std::filesystem::path assets = std::filesystem::path(DAI_PROJECT_ASSET_DIR);
    const std::filesystem::path manor = assets / "Manor";
    const core::Result<scene::Level> level = scene::LoadLevelFile(manor / "Manor.level.json");
    ASSERT_TRUE(level.has_value()) << core::Format(level.error());
    std::set<std::string, std::less<>> names;
    for (const scene::LevelEntity& entity : level->entities) {
        names.insert(entity.name);
    }
    int named = 0;
    int solved = 0;
    int deaths = 0;
    for (const scene::LevelEntity& entity : level->entities) {
        std::string played;
        std::filesystem::path folder = manor;
        if (entity.trigger) {
            played = entity.trigger->sequence;
        } else if (entity.game && entity.game->kind == "puzzle" && entity.game->Has("sequence")) {
            played = std::string(entity.game->Value("sequence"));
            folder = assets;
            ++solved;
        } else if (entity.game && entity.game->kind == "zombie" && entity.game->Has("dies")) {
            played = std::string(entity.game->Value("dies"));
            folder = assets;
            ++deaths;
        } else {
            continue;
        }
        std::ifstream file(folder / played, std::ios::binary);
        ASSERT_TRUE(file.is_open()) << entity.name << ": " << played;
        const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        const core::Result<scene::Sequence> sequence = scene::ParseSequence(text, played);
        ASSERT_TRUE(sequence.has_value()) << entity.name << ": " << core::Format(sequence.error());
        for (const scene::Cue& cue : sequence->cues) {
            if ((cue.kind == scene::Cue::Kind::Sound || cue.kind == scene::Cue::Kind::Particles) && !cue.path.empty()) {
                EXPECT_TRUE(std::filesystem::exists(assets / cue.path))
                    << played << " names " << cue.path << ", which is not there";
            }
            const bool onAnEntity = cue.kind == scene::Cue::Kind::Sound || cue.kind == scene::Cue::Kind::Particles ||
                                    cue.kind == scene::Cue::Kind::Visible || cue.kind == scene::Cue::Kind::Light ||
                                    cue.kind == scene::Cue::Kind::Move;
            if (!onAnEntity || cue.name.empty()) {
                continue;
            }
            ++named;
            EXPECT_TRUE(names.contains(cue.name))
                << played << " names '" << cue.name << "', which the level does not have";
        }
    }
    EXPECT_GT(named, 0);
    EXPECT_GT(solved, 0);
    EXPECT_GT(deaths, 0);
}

TEST(BlocksTest, ADoorTheManorHoldsShutIsLetGoByADeath) {
    // ADR-0165: a trigger's sequence that holds doors shut ("seal" and their key) wakes what must die for them
    // to open again: a creature whose death plays a sequence that lets the same doors go ("unseal"). Without
    // one, nobody would leave the room. What such a creature drops is a pickup the level has.
    const std::filesystem::path assets = std::filesystem::path(DAI_PROJECT_ASSET_DIR);
    const std::filesystem::path manor = assets / "Manor";
    const core::Result<scene::Level> level = scene::LoadLevelFile(manor / "Manor.level.json");
    ASSERT_TRUE(level.has_value()) << core::Format(level.error());
    const auto events = [](const std::filesystem::path& path, std::string_view prefix) {
        std::set<std::string, std::less<>> found;
        std::ifstream file(path, std::ios::binary);
        const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        if (const core::Result<scene::Sequence> sequence = scene::ParseSequence(text, path.string())) {
            for (const scene::Cue& cue : sequence->cues) {
                if (cue.kind == scene::Cue::Kind::Event && cue.name.starts_with(prefix)) {
                    found.insert(cue.name.substr(prefix.size()));
                }
            }
        }
        return found;
    };
    std::set<std::string, std::less<>> keys;
    std::set<std::string, std::less<>> doors;
    std::map<std::string, const scene::LevelEntity*, std::less<>> pickups;
    for (const scene::LevelEntity& entity : level->entities) {
        if (entity.game && entity.game->kind == "door" && entity.game->Has("key")) {
            // One name per lock (ADR-0208).
            std::istringstream locks{std::string(entity.game->Value("key"))};
            keys.insert(std::istream_iterator<std::string>(locks), std::istream_iterator<std::string>());
        }
        if (entity.game && entity.game->kind == "door" && !entity.game->Has("key")) {
            doors.insert(entity.name);
        }
        if (entity.game && entity.game->kind == "key") {
            pickups[entity.name] = &entity;
        }
    }
    int sealed = 0;
    for (const scene::LevelEntity& trigger : level->entities) {
        if (!trigger.trigger) {
            continue;
        }
        const std::filesystem::path played = manor / trigger.trigger->sequence;
        const std::set<std::string, std::less<>> woken = events(played, "wake ");
        for (const std::string& key : events(played, "seal ")) {
            ++sealed;
            // ADR-0188: a door no key opens is held by its name, for good: the front door, shut behind who came in.
            // It is one of the room's doors, so the others are the way on.
            if (doors.contains(key)) {
                EXPECT_FALSE(events(played, "unseal ").contains(key)) << trigger.name;
                continue;
            }
            EXPECT_TRUE(keys.contains(key)) << trigger.name << " holds the doors of '" << key << "', which no door has";
            bool letGo = false;
            for (const scene::LevelEntity& creature : level->entities) {
                if (!creature.game || creature.game->kind != "zombie" || !creature.game->Has("dies") ||
                    !woken.contains(creature.game->Value("wakes"))) {
                    continue;
                }
                letGo = letGo || events(assets / creature.game->Value("dies"), "unseal ").contains(key);
                // What it carries is a key of the level's, kept out of reach until then: under the floor it
                // wakes on.
                ASSERT_TRUE(creature.game->Has("drops")) << creature.name;
                const auto dropped = pickups.find(creature.game->Value("drops"));
                ASSERT_NE(dropped, pickups.end()) << creature.name << " drops '" << creature.game->Value("drops")
                                                  << "', which is no key of the level's";
                ASSERT_TRUE(creature.game->Has("wakes_at")) << creature.name;
                float floor = 0.0f;
                const std::string_view at = creature.game->Value("wakes_at");
                const std::size_t first = at.find(',');
                ASSERT_NE(first, std::string_view::npos);
                const std::string_view height = at.substr(first + 1, at.find(',', first + 1) - first - 1);
                ASSERT_EQ(std::from_chars(height.data(), height.data() + height.size(), floor).ec, std::errc{});
                EXPECT_LT(dropped->second->transform.translation.y, floor - 2.0f) << dropped->first;
                EXPECT_LT(creature.transform.translation.y, floor - 2.0f) << creature.name;
            }
            EXPECT_TRUE(letGo) << trigger.name << " holds the doors of '" << key << "', and no death lets them go";
        }
    }
    EXPECT_GT(sealed, 0);
}

TEST(BlocksTest, BlocksKeepTheirShapeInTheLevelFile) {
    scene::Level level;
    scene::LevelEntity entity{.id = 1, .name = "Ramp"};
    entity.block = LevelBlock{
        .shape = BlockShape::Ramp, .size = {2.0f, 0.5f, 3.0f}, .color = {0.2f, 0.4f, 0.6f}, .surface = "stone"};
    level.entities.push_back(entity);
    scene::LevelEntity cylinder{.id = 2, .name = "Pillar"};
    cylinder.block = LevelBlock{.shape = BlockShape::Cylinder, .sides = 24};
    level.entities.push_back(cylinder);
    const core::Result<scene::Level> read = scene::ParseLevel(scene::WriteLevel(level));
    ASSERT_TRUE(read.has_value()) << core::Format(read.error());
    EXPECT_EQ(*read, level);
    EXPECT_FALSE(scene::ParseLevel(R"({"entities": [{"id": 1, "block": {"shape": "dome"}}]})").has_value());
}

// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/resources/ModelData.hpp>
#include <daidalos/scene/Blocks.hpp>
#include <daidalos/scene/Level.hpp>

#include <glm/geometric.hpp>
#include <gtest/gtest.h>

#include <cstddef>
#include <filesystem>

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
    // decals name is there.
    const std::filesystem::path manor = std::filesystem::path(DAI_PROJECT_ASSET_DIR) / "Manor";
    for (const char* name : {"KitRoom.level.json", "Manor.level.json", "TestRoom.level.json"}) {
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

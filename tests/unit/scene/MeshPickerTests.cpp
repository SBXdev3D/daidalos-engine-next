// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/ecs/Transform.hpp>
#include <daidalos/ecs/World.hpp>
#include <daidalos/scene/AssetLibrary.hpp>
#include <daidalos/scene/Components.hpp>
#include <daidalos/scene/Level.hpp>
#include <daidalos/scene/MeshPicker.hpp>

#include <glm/ext/matrix_transform.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <gtest/gtest.h>

#include <cstdint>
#include <optional>

using namespace daidalos;

namespace {

// A box from -half to +half, as a model of one part.
scene::Model Box(std::uint32_t mesh, const glm::vec3& half) {
    scene::Model model;
    scene::Model::Part part;
    part.mesh = renderer::MeshHandle(mesh, 1);
    for (int corner = 0; corner < 8; ++corner) {
        part.positions.emplace_back((corner & 1) != 0 ? half.x : -half.x, (corner & 2) != 0 ? half.y : -half.y,
                                    (corner & 4) != 0 ? half.z : -half.z);
    }
    part.indices = {0, 1, 3, 0, 3, 2, 4, 6, 7, 4, 7, 5, 0, 4, 5, 0, 5, 1,
                    2, 3, 7, 2, 7, 6, 0, 2, 6, 0, 6, 4, 1, 5, 7, 1, 7, 3};
    model.parts.push_back(std::move(part));
    return model;
}

// Places a model with its middle at a point.
ecs::Entity Place(ecs::World& world, const scene::Model& model, const glm::vec3& middle) {
    const ecs::Entity entity = world.Create();
    world.Add<scene::ModelInstance>(entity, scene::ModelInstance{.model = &model, .root = entity});
    world.Add<scene::MeshRenderer>(entity, scene::MeshRenderer{.mesh = model.parts.front().mesh, .material = {}});
    world.Add<ecs::WorldTransform>(entity, ecs::WorldTransform{glm::translate(glm::mat4(1.0f), middle)});
    return entity;
}

struct Room {
    // A floor whose top is at 0, a table whose top is at 0.8, and a carton 10 cm high.
    scene::Model floor = Box(1, {5.0f, 0.1f, 5.0f});
    scene::Model table = Box(2, {0.5f, 0.4f, 0.5f});
    scene::Model carton = Box(3, {0.05f, 0.05f, 0.03f});
    ecs::World world;
    scene::MeshPicker picker;

    Room() {
        Place(world, floor, {0.0f, -0.1f, 0.0f});
        Place(world, table, {0.0f, 0.4f, 0.0f});
    }
    std::optional<float> Drop(const glm::vec3& middle) {
        const ecs::Entity thing = Place(world, carton, middle);
        picker.Rebuild(world);
        return picker.DropOnto(world, thing, 0.15f, 1.5f);
    }
};

TEST(MeshPicker, AThingOverATableComesDownOntoIt) {
    Room room;
    // Its lowest point is 0.25 over the table's top.
    const std::optional<float> drop = room.Drop({0.2f, 1.1f, 0.1f});
    ASSERT_TRUE(drop.has_value());
    EXPECT_NEAR(*drop, 0.25f, 1e-4f);
}

TEST(MeshPicker, AThingSunkIntoATableComesBackUp) {
    Room room;
    // Its lowest point is 4 cm under the table's top.
    const std::optional<float> drop = room.Drop({0.0f, 0.81f, 0.0f});
    ASSERT_TRUE(drop.has_value());
    EXPECT_NEAR(*drop, -0.04f, 1e-4f);
}

TEST(MeshPicker, AThingBesideTheTableGoesToTheFloor) {
    Room room;
    const std::optional<float> drop = room.Drop({2.0f, 0.35f, 0.0f});
    ASSERT_TRUE(drop.has_value());
    EXPECT_NEAR(*drop, 0.3f, 1e-4f);
}

TEST(MeshPicker, AThingWithNothingNearUnderItStaysWhereItIs) {
    Room room;
    // Too high over the floor, and over nothing at all.
    EXPECT_FALSE(room.Drop({2.0f, 2.5f, 0.0f}).has_value());
    EXPECT_FALSE(room.Drop({9.0f, 0.5f, 0.0f}).has_value());
}

TEST(MeshPicker, WhatIsSkippedIsPassedThrough) {
    Room room;
    const ecs::Entity other = Place(room.world, room.carton, {0.0f, 0.85f, 0.0f});
    const ecs::Entity thing = Place(room.world, room.carton, {0.0f, 1.0f, 0.0f});
    room.picker.Rebuild(room.world);
    // Onto the other carton, 5 cm under it; and through it, onto the table.
    const std::optional<float> onto = room.picker.DropOnto(room.world, thing, 0.15f, 1.5f);
    ASSERT_TRUE(onto.has_value());
    EXPECT_NEAR(*onto, 0.05f, 1e-4f);
    const std::optional<float> through =
        room.picker.DropOnto(room.world, thing, 0.15f, 1.5f, [other](ecs::Entity drawn) { return drawn == other; });
    ASSERT_TRUE(through.has_value());
    EXPECT_NEAR(*through, 0.15f, 1e-4f);
}

TEST(MeshPicker, ARayFindsTheNearestOfWhatIsDrawn) {
    Room room;
    room.picker.Rebuild(room.world);
    const std::optional<scene::PickHit> hit = room.picker.Cast(room.world, {0.0f, 3.0f, 0.0f}, {0.0f, -1.0f, 0.0f});
    ASSERT_TRUE(hit.has_value());
    EXPECT_NEAR(hit->distance, 2.2f, 1e-4f);
    EXPECT_NEAR(hit->normal.y, 1.0f, 1e-4f);
    // The box around the table, in the world.
    const scene::Bounds bounds = room.picker.WorldBounds(room.world, hit->entity);
    EXPECT_NEAR(bounds.min.y, 0.0f, 1e-5f);
    EXPECT_NEAR(bounds.max.y, 0.8f, 1e-5f);
}

} // namespace

// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/ecs/Transform.hpp>
#include <daidalos/scene/RunState.hpp>
#include <daidalos/scene/SaveGame.hpp>
#include <daidalos/scene/Scene.hpp>

#include <array>
#include <bit>
#include <cstdint>
#include <format>
#include <utility>

namespace daidalos::scene {

namespace {

constexpr std::uint64_t kOffset = 0xcbf29ce484222325ULL;

/// FNV-1a over the numbers' bits: the same run gives the same bits, not nearly the same number.
void Mix(std::uint64_t& hash, std::uint32_t bits) {
    for (int byte = 0; byte < 4; ++byte) {
        hash = (hash ^ (bits & 0xffU)) * 0x100000001b3ULL;
        bits >>= 8U;
    }
}

} // namespace

void DescribeState(Scene& scene, std::map<std::string, std::string, std::less<>>& state) {
    ecs::World& world = scene.World();
    std::map<std::uint32_t, std::pair<ecs::Entity, std::uint64_t>> tops;
    world.Each<ecs::LocalTransform>([&](ecs::Entity entity, const ecs::LocalTransform& transform) {
        ecs::Entity top = entity;
        for (ecs::Entity above = world.Parent(top); !above.IsNull(); above = world.Parent(top)) {
            top = above;
        }
        std::uint64_t& hash = tops.try_emplace(top.Index(), top, kOffset).first->second.second;
        const std::array numbers{transform.translation.x, transform.translation.y, transform.translation.z,
                                 transform.rotation.x,    transform.rotation.y,    transform.rotation.z,
                                 transform.rotation.w,    transform.scale.x,       transform.scale.y,
                                 transform.scale.z};
        Mix(hash, entity.Index());
        for (const float number : numbers) {
            Mix(hash, std::bit_cast<std::uint32_t>(number));
        }
    });
    for (const auto& [index, top] : tops) {
        const SaveKey* key = world.TryGet<SaveKey>(top.first);
        state.insert_or_assign(key != nullptr ? std::format("entity.{}.{}", index, key->value)
                                              : std::format("entity.{}", index),
                               std::format("{:016x}", top.second));
    }
}

} // namespace daidalos::scene

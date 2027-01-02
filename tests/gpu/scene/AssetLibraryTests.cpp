// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/animation/Animation.hpp>
#include <daidalos/ecs/Transform.hpp>
#include <daidalos/platform/Platform.hpp>
#include <daidalos/scene/AssetLibrary.hpp>
#include <daidalos/scene/Components.hpp>
#include <daidalos/scene/Ragdolls.hpp>
#include <daidalos/scene/Systems.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "GpuRequirement.hpp"

using namespace daidalos;
using scene::AssetLibrary;
using scene::kRagdollLongestFall;
using scene::Model;
using scene::NodeName;
using scene::ParseRagdoll;
using scene::Ragdoll;
using scene::RagdollFile;
using scene::StartRagdoll;
using scene::UpdateRagdolls;

namespace {

class AssetLibraryTest : public ::testing::Test {
protected:
    void SetUp() override {
        core::Result<platform::Platform> created = platform::Platform::Create();
        if (!created) {
            DAI_SKIP_WITHOUT_GPU(core::Format(created.error()));
        }
        m_platform.emplace(std::move(*created));
        platform::WindowConfig config;
        config.width = 64;
        config.height = 64;
        config.vulkan = true;
        core::Result<platform::Window> window = platform::Window::Create(*m_platform, config);
        if (!window) {
            DAI_SKIP_WITHOUT_GPU(core::Format(window.error()));
        }
        m_window.emplace(std::move(*window));
        core::Result<renderer::Renderer> target =
            renderer::Renderer::Create(*m_window, {.validation = true, .synchronizationValidation = true});
        if (!target) {
            ASSERT_EQ(target.error().code, core::ErrorCode::NotSupported) << core::Format(target.error());
            DAI_SKIP_WITHOUT_GPU(core::Format(target.error()));
        }
        m_renderer.emplace(std::move(*target));
    }

    void TearDown() override {
        if (m_renderer.has_value()) {
            EXPECT_EQ(m_renderer->Device().ValidationErrorCount(), 0U);
        }
    }

    std::optional<platform::Platform> m_platform;
    std::optional<platform::Window> m_window;
    std::optional<renderer::Renderer> m_renderer;
};

constexpr const char* kAssets = DAI_TEST_ASSET_DIR;

} // namespace

TEST_F(AssetLibraryTest, RepeatedRequestsReturnTheSameModel) {
    AssetLibrary library(*m_renderer, kAssets);
    const core::Result<const Model*> first = library.LoadModel("quad.gltf");
    ASSERT_TRUE(first.has_value()) << core::Format(first.error());
    const core::Result<const Model*> second = library.LoadModel("./sub/../quad.gltf");
    ASSERT_TRUE(second.has_value());
    EXPECT_EQ(*first, *second);
    EXPECT_EQ(library.ModelCount(), 1U);
}

TEST_F(AssetLibraryTest, DescribesWhatItHoldsByPath) {
    AssetLibrary library(*m_renderer, kAssets);
    ASSERT_TRUE(library.LoadModel("quad.gltf").has_value());
    const std::vector<AssetLibrary::AssetInfo> assets = library.Describe();
    ASSERT_FALSE(assets.empty());
    EXPECT_EQ(assets.front().kind, AssetLibrary::AssetInfo::Kind::Model);
    EXPECT_EQ(assets.front().path, "quad.gltf");
    EXPECT_EQ(assets.size(), 1 + library.TextureCount());
    EXPECT_EQ(library.PendingLoadCount(), 0U);
}

TEST_F(AssetLibraryTest, TextureSharedByTwoModelsIsLoadedOnce) {
    AssetLibrary library(*m_renderer, kAssets);
    ASSERT_TRUE(library.LoadModel("quad.gltf").has_value());
    ASSERT_TRUE(library.LoadModel("second-quad.gltf").has_value());
    EXPECT_EQ(library.ModelCount(), 2U);
    EXPECT_EQ(library.TextureCount(), 1U);
}

TEST_F(AssetLibraryTest, AReleasedModelTakesOnlyItsOwnTextures) {
    AssetLibrary library(*m_renderer, kAssets);
    const core::Result<const Model*> second = library.LoadModel("second-quad.gltf");
    ASSERT_TRUE(library.LoadModel("quad.gltf").has_value());
    ASSERT_TRUE(second.has_value());
    library.Release("quad.gltf");
    EXPECT_EQ(library.ModelCount(), 1U);
    EXPECT_EQ(library.TextureCount(), 1U); // The other's too.
    library.Release("never-loaded.gltf");
    EXPECT_EQ(library.ModelCount(), 1U);

    // It can be loaded again, and what is left is drawn.
    ASSERT_TRUE(library.LoadModel("quad.gltf").has_value());
    library.Release("quad.gltf");
    ecs::World world;
    const ecs::Entity camera = world.Create();
    world.Add<ecs::LocalTransform>(camera).translation = {0.0f, 0.0f, 5.0f};
    world.Add<scene::Camera>(camera);
    ASSERT_TRUE(scene::Instantiate(world, **second).has_value());
    renderer::SceneView view;
    ecs::PropagateTransforms(world);
    scene::ExtractScene(world, view);
    EXPECT_EQ(view.draws.size(), 1U);
    for (int frame = 0; frame < 3; ++frame) {
        ASSERT_TRUE(m_renderer->Render(view).has_value());
    }
    library.Release("second-quad.gltf");
    EXPECT_EQ(library.ModelCount(), 0U);
    EXPECT_EQ(library.TextureCount(), 0U);
}

TEST_F(AssetLibraryTest, MissingTextureFailsTheModelAndNamesTheFile) {
    AssetLibrary library(*m_renderer, kAssets);
    const core::Result<const Model*> model = library.LoadModel("missing-texture.gltf");
    ASSERT_FALSE(model.has_value());
    EXPECT_EQ(model.error().code, core::ErrorCode::NotFound);
    EXPECT_NE(model.error().message.find("no-such-image.png"), std::string::npos);
    EXPECT_EQ(library.ModelCount(), 0U);
}

TEST_F(AssetLibraryTest, EveryFactoryEffectFileLoads) {
    AssetLibrary library(*m_renderer, DAI_PROJECT_ASSET_DIR);
    std::size_t count = 0;
    for (const auto& entry :
         std::filesystem::directory_iterator(std::filesystem::path(DAI_PROJECT_ASSET_DIR) / "Shared" / "Effects")) {
        const std::string name = entry.path().filename().string();
        if (!name.ends_with(".effect.json")) {
            continue; // The effects' images.
        }
        const core::Result<scene::ParticleEffectAsset> effect = library.LoadParticleEffect("Shared/Effects/" + name);
        EXPECT_TRUE(effect.has_value()) << name << ": " << core::Format(effect.error());
        ++count;
    }
    EXPECT_GE(count, 14U);
}

TEST_F(AssetLibraryTest, EveryFactoryRibbonFileLoads) {
    AssetLibrary library(*m_renderer, DAI_PROJECT_ASSET_DIR);
    std::size_t count = 0;
    for (const auto& entry :
         std::filesystem::directory_iterator(std::filesystem::path(DAI_PROJECT_ASSET_DIR) / "Shared" / "Effects")) {
        const std::string name = entry.path().filename().string();
        if (!name.ends_with(".ribbon.json")) {
            continue;
        }
        const core::Result<std::shared_ptr<const scene::RibbonEffect>> ribbon =
            library.LoadRibbonEffect("Shared/Effects/" + name);
        EXPECT_TRUE(ribbon.has_value()) << name << ": " << core::Format(ribbon.error());
        ++count;
    }
    EXPECT_GE(count, 4U);
}

TEST_F(AssetLibraryTest, AMeshEffectDrawsItsModelsFirstPart) {
    AssetLibrary library(*m_renderer, DAI_PROJECT_ASSET_DIR);
    const core::Result<scene::ParticleEffectAsset> casings =
        library.LoadParticleEffect("Shared/Effects/shell_casings.effect.json");
    ASSERT_TRUE(casings.has_value()) << core::Format(casings.error());
    const core::Result<const scene::Model*> model = library.LoadModel("Shared/Effects/Meshes/casing.glb");
    ASSERT_TRUE(model.has_value());
    ASSERT_FALSE((*model)->parts.empty());
    EXPECT_EQ(library.ModelCount(), 1U) << "the effect loaded it once";
}

TEST_F(AssetLibraryTest, EditedRibbonFileChangesItsEmittersRibbon) {
    const std::filesystem::path root = std::filesystem::temp_directory_path() / "daidalos-ribbon-reload";
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root);
    const auto write = [&](float length) {
        std::ofstream(root / "beam.ribbon.json") << R"({"length": )" << length << "}";
    };
    write(2.0f);
    AssetLibrary library(*m_renderer, root);
    const core::Result<std::shared_ptr<const scene::RibbonEffect>> ribbon =
        library.LoadRibbonEffect("beam.ribbon.json");
    ASSERT_TRUE(ribbon.has_value()) << core::Format(ribbon.error());
    EXPECT_EQ(library.LoadRibbonEffect("beam.ribbon.json")->get(), ribbon->get()) << "shared";
    // File times can be coarse: the edit is dated later for sure.
    write(5.0f);
    std::filesystem::last_write_time(root / "beam.ribbon.json",
                                     std::filesystem::last_write_time(root / "beam.ribbon.json") +
                                         std::chrono::seconds(2));
    library.ReloadChangedParticleEffects();
    EXPECT_FLOAT_EQ((*ribbon)->length, 5.0f) << "changed in place";
    std::filesystem::remove_all(root);
}

TEST_F(AssetLibraryTest, EditedEffectFileIsReloadedInPlace) {
    const std::filesystem::path root = std::filesystem::temp_directory_path() / "daidalos-effect-reload";
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root / "Effects");
    std::filesystem::copy_file(std::filesystem::path(kAssets) / "checker.png", root / "checker.png");
    const auto write = [&](float rate) {
        std::ofstream(root / "Effects" / "puff.effect.json")
            << R"({"texture": "../checker.png", "emitter": {"rate": )" << rate << "}}";
    };
    write(5.0f);
    AssetLibrary library(*m_renderer, root);
    const core::Result<scene::ParticleEffectAsset> loaded = library.LoadParticleEffect("Effects/puff.effect.json");
    ASSERT_TRUE(loaded.has_value()) << core::Format(loaded.error());
    EXPECT_FLOAT_EQ(loaded->emission.rate, 5.0f);
    EXPECT_TRUE(library.ReloadChangedParticleEffects().empty()) << "nothing changed yet";

    write(7.0f);
    // File systems keep coarse times: make sure this one moves.
    std::filesystem::last_write_time(root / "Effects" / "puff.effect.json",
                                     std::filesystem::file_time_type::clock::now() + std::chrono::seconds(2));
    const std::vector<scene::ParticleEffectAsset> reloaded = library.ReloadChangedParticleEffects();
    ASSERT_EQ(reloaded.size(), 1U);
    EXPECT_EQ(reloaded[0].effect, loaded->effect) << "the same effect, changed in place";
    EXPECT_FLOAT_EQ(reloaded[0].emission.rate, 7.0f);

    // A broken file keeps the effect as it was.
    std::ofstream(root / "Effects" / "puff.effect.json") << R"({"texture": )";
    std::filesystem::last_write_time(root / "Effects" / "puff.effect.json",
                                     std::filesystem::file_time_type::clock::now() + std::chrono::seconds(4));
    EXPECT_TRUE(library.ReloadChangedParticleEffects().empty());
    EXPECT_FLOAT_EQ(library.LoadParticleEffect("Effects/puff.effect.json")->emission.rate, 7.0f);
}

TEST_F(AssetLibraryTest, SubEmittersLoadTheEffectsTheyName) {
    const std::filesystem::path root = std::filesystem::temp_directory_path() / "daidalos-effect-sub";
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root / "Effects");
    std::filesystem::copy_file(std::filesystem::path(kAssets) / "checker.png", root / "checker.png");
    std::ofstream(root / "Effects" / "drop.effect.json")
        << R"({"texture": "../checker.png", "onHit": {"effect": "splash.effect.json", "count": 3}})";
    std::ofstream(root / "Effects" / "splash.effect.json") << R"({"texture": "../checker.png"})";
    std::ofstream(root / "Effects" / "loop.effect.json")
        << R"({"texture": "../checker.png", "onDeath": {"effect": "loop.effect.json", "count": 1}})";
    AssetLibrary library(*m_renderer, root);
    const core::Result<scene::ParticleEffectAsset> drop = library.LoadParticleEffect("Effects/drop.effect.json");
    ASSERT_TRUE(drop.has_value()) << core::Format(drop.error());
    const core::Result<scene::ParticleEffectAsset> splash = library.LoadParticleEffect("Effects/splash.effect.json");
    ASSERT_TRUE(splash.has_value());
    EXPECT_NE(drop->effect, splash->effect) << "the splash was loaded with the drop, and is found again";

    const core::Result<scene::ParticleEffectAsset> loop = library.LoadParticleEffect("Effects/loop.effect.json");
    ASSERT_FALSE(loop.has_value());
    EXPECT_NE(loop.error().message.find("leads back"), std::string::npos) << loop.error().message;
}

TEST_F(AssetLibraryTest, EffectFileWithAMissingTextureNamesBoth) {
    const std::filesystem::path root = std::filesystem::temp_directory_path() / "daidalos-effect-texture";
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root);
    std::ofstream(root / "lost.effect.json") << R"({"texture": "nowhere.png"})";
    AssetLibrary library(*m_renderer, root);
    const core::Result<scene::ParticleEffectAsset> effect = library.LoadParticleEffect("lost.effect.json");
    ASSERT_FALSE(effect.has_value());
    EXPECT_NE(effect.error().message.find("lost.effect.json"), std::string::npos);
    EXPECT_NE(effect.error().message.find("nowhere.png"), std::string::npos);
}

TEST_F(AssetLibraryTest, MissingModelIsNotFound) {
    AssetLibrary library(*m_renderer, kAssets);
    const core::Result<const Model*> model = library.LoadModel("no-such-model.gltf");
    ASSERT_FALSE(model.has_value());
    EXPECT_EQ(model.error().code, core::ErrorCode::NotFound);
}

TEST_F(AssetLibraryTest, FontIsBakedOnceAndUploaded) {
    AssetLibrary library(*m_renderer, DAI_PROJECT_ASSET_DIR);
    const core::Result<const ui::Font*> font = library.LoadFont("Fonts/Rajdhani-Medium.ttf");
    ASSERT_TRUE(font.has_value()) << core::Format(font.error());
    EXPECT_FALSE((*font)->atlas.IsNull());
    EXPECT_NE((*font)->data.Find(U'A'), nullptr);
    const core::Result<const ui::Font*> again = library.LoadFont("Fonts/Rajdhani-Medium.ttf");
    ASSERT_TRUE(again.has_value());
    EXPECT_EQ(*again, *font);
}

TEST_F(AssetLibraryTest, MissingFontIsNotFound) {
    AssetLibrary library(*m_renderer, kAssets);
    const core::Result<const ui::Font*> font = library.LoadFont("no-such-font.ttf");
    ASSERT_FALSE(font.has_value());
    EXPECT_EQ(font.error().code, core::ErrorCode::NotFound);
}

TEST_F(AssetLibraryTest, ReleasedAssetsAreSkippedByLaterFrames) {
    ecs::World world;
    const ecs::Entity camera = world.Create();
    ecs::LocalTransform transform;
    transform.translation = {0.0f, 0.0f, 5.0f};
    world.Add<ecs::LocalTransform>(camera, transform);
    world.Add<scene::Camera>(camera);

    renderer::SceneView view;
    const auto renderFrames = [&] {
        ecs::PropagateTransforms(world);
        scene::ExtractScene(world, view);
        for (int frame = 0; frame < 3; ++frame) {
            ASSERT_TRUE(m_renderer->Render(view).has_value());
        }
    };
    {
        AssetLibrary library(*m_renderer, kAssets);
        const core::Result<const Model*> model = library.LoadModel("quad.gltf");
        ASSERT_TRUE(model.has_value());
        ASSERT_TRUE(scene::Instantiate(world, **model).has_value());
        renderFrames();
        EXPECT_EQ(view.draws.size(), 1U);
    }
    renderFrames();
}

TEST(Instantiate, BuildsTheHierarchyWithOneEntityPerExtraPart) {
    Model model;
    model.parts = {{renderer::MeshHandle(1, 1), renderer::MaterialHandle(1, 1)},
                   {renderer::MeshHandle(2, 1), renderer::MaterialHandle(2, 1)}};
    Model::Node& parent = model.nodes.emplace_back();
    parent.local.translation = {1.0f, 0.0f, 0.0f};
    Model::Node& child = model.nodes.emplace_back();
    child.parent = 0;
    child.local.translation = {0.0f, 2.0f, 0.0f};
    child.parts = {0, 1};

    ecs::World world;
    const core::Result<ecs::Entity> root = scene::Instantiate(world, model);
    ASSERT_TRUE(root.has_value());
    ecs::PropagateTransforms(world);

    renderer::SceneView view;
    scene::ExtractScene(world, view);
    ASSERT_EQ(view.draws.size(), 2U);
    for (const renderer::DrawItem& draw : view.draws) {
        EXPECT_EQ(glm::vec3(draw.world[3]), glm::vec3(1.0f, 2.0f, 0.0f));
    }

    EXPECT_TRUE(world.Destroy(*root));
    EXPECT_EQ(world.Count<scene::MeshRenderer>(), 0U);
}

TEST_F(AssetLibraryTest, LightsOfAModelBecomeLightsOfItsEntities) {
    // KHR_lights_punctual (ADR-0043): a spot with its own range, and a point light without one, which gets
    // the range where it falls to 0.05 lux, 20 m for 20 candela.
    AssetLibrary library(*m_renderer, kAssets);
    const core::Result<const Model*> model = library.LoadModel("lamp.gltf");
    ASSERT_TRUE(model.has_value()) << core::Format(model.error());
    ecs::World world;
    ASSERT_TRUE(scene::Instantiate(world, **model).has_value());
    std::vector<scene::Light> lights;
    world.Each<scene::Light>([&](ecs::Entity /*entity*/, const scene::Light& light) { lights.push_back(light); });
    ASSERT_EQ(lights.size(), 2U);
    std::ranges::sort(lights, {}, &scene::Light::intensity);
    EXPECT_EQ(lights[0].type, renderer::LightType::Point);
    EXPECT_FLOAT_EQ(lights[0].intensity, 20.0f);
    EXPECT_NEAR(lights[0].range, 20.0f, 1e-4f);
    EXPECT_EQ(lights[1].type, renderer::LightType::Spot);
    EXPECT_FLOAT_EQ(lights[1].intensity, 250.0f);
    EXPECT_FLOAT_EQ(lights[1].range, 9.0f);
    EXPECT_FLOAT_EQ(lights[1].innerAngle, 0.2f);
    EXPECT_FLOAT_EQ(lights[1].outerAngle, 0.5f);
}

TEST_F(AssetLibraryTest, SkinnedModelIsAnimatedAndDrawn) {
    AssetLibrary library(*m_renderer, kAssets);
    const core::Result<const Model*> model = library.LoadModel("skinned.gltf");
    ASSERT_TRUE(model.has_value()) << core::Format(model.error());
    ASSERT_EQ((*model)->skins.size(), 1U);
    ASSERT_NE((*model)->clips, nullptr);
    EXPECT_EQ((*model)->clips->clips.size(), 3U);

    ecs::World world;
    const core::Result<ecs::Entity> root = scene::Instantiate(world, **model);
    ASSERT_TRUE(root.has_value());
    auto* animator = world.TryGet<animation::Animator>(*root);
    ASSERT_NE(animator, nullptr);
    ecs::Entity body;
    ecs::Entity hand;
    world.Each<scene::NodeName>([&](ecs::Entity entity, const scene::NodeName& name) {
        body = name.value == "Body" ? entity : body;
        hand = name.value == "Hand" ? entity : hand;
    });
    const auto* skinned = world.TryGet<scene::SkinnedMeshRenderer>(body);
    ASSERT_NE(skinned, nullptr);
    ASSERT_EQ(skinned->joints.size(), 2U);
    EXPECT_EQ(skinned->joints[1], hand);
    EXPECT_FALSE(world.Has<scene::MeshRenderer>(body));

    ASSERT_TRUE(animator->Play("lift"));
    animation::UpdateAnimators(world, 1.0f);
    EXPECT_EQ(world.Get<ecs::LocalTransform>(hand).translation, glm::vec3(0.0f, 2.0f, 0.0f));

    const ecs::Entity camera = world.Create();
    ecs::LocalTransform transform;
    transform.translation = {0.0f, 0.0f, 5.0f};
    world.Add<ecs::LocalTransform>(camera, transform);
    world.Add<scene::Camera>(camera);
    ecs::PropagateTransforms(world);
    renderer::SceneView view;
    scene::ExtractScene(world, view);
    EXPECT_EQ(view.jointMatrices.size(), 2U);
    for (int frame = 0; frame < 3; ++frame) {
        ASSERT_TRUE(m_renderer->Render(view).has_value());
    }
}

TEST_F(AssetLibraryTest, TheZombieFallsAsARagdollAndLiesOnTheFloor) {
    AssetLibrary library(*m_renderer, DAI_PROJECT_ASSET_DIR);
    const std::string model = "Factory/Monsters/zombie_hazmat/zombie_hazmat";
    const core::Result<const Model*> loaded = library.LoadModel(model + ".gltf");
    ASSERT_TRUE(loaded.has_value()) << core::Format(loaded.error());
    std::ifstream stream(std::filesystem::path(DAI_PROJECT_ASSET_DIR) / (model + ".ragdoll.json"), std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
    const core::Result<RagdollFile> file = ParseRagdoll(text, "zombie_hazmat.ragdoll.json");
    ASSERT_TRUE(file.has_value()) << core::Format(file.error());

    ecs::World world;
    physics::PhysicsWorld physics;
    const std::array<glm::vec3, 4> floor{glm::vec3(-20.0f, 0.0f, -20.0f), glm::vec3(-20.0f, 0.0f, 20.0f),
                                         glm::vec3(20.0f, 0.0f, 20.0f), glm::vec3(20.0f, 0.0f, -20.0f)};
    const std::array<std::uint32_t, 6> indices{0, 1, 2, 0, 2, 3};
    ASSERT_TRUE(physics.AddStaticMesh(floor, indices).has_value());
    const core::Result<ecs::Entity> zombie = Instantiate(world, **loaded);
    ASSERT_TRUE(zombie.has_value());
    world.Get<ecs::LocalTransform>(*zombie).translation = glm::vec3(1.0f, 0.0f, -2.0f);
    // Killed while walking.
    ASSERT_TRUE(world.Get<animation::Animator>(*zombie).Play("walk", {.fade = 0.0f}));
    animation::UpdateAnimators(world, 0.4f);
    ecs::PropagateTransforms(world);
    const auto bone = [&world](std::string_view name) {
        ecs::Entity found;
        world.Each<NodeName>([&](ecs::Entity entity, const NodeName& node) {
            if (node.value.find(name) != std::string::npos) {
                found = entity;
            }
        });
        return found;
    };
    const ecs::Entity hips = bone("Hips");
    const ecs::Entity head = bone("Head_");
    const auto at = [&world](ecs::Entity entity) {
        ecs::PropagateTransforms(world);
        return glm::vec3(world.Get<ecs::WorldTransform>(entity).matrix[3]);
    };
    const glm::vec3 standing = at(hips);
    EXPECT_GT(standing.y, 0.8f);

    const core::Result<void> started = StartRagdoll(world, physics, *zombie, *file, glm::vec3(0.0f, 0.0f, -1.2f));
    ASSERT_TRUE(started.has_value()) << core::Format(started.error());
    // Its hips start where they stood.
    UpdateRagdolls(world, physics, 0.0f);
    EXPECT_LT(glm::length(at(hips) - standing), 0.01f);
    int steps = 0;
    const auto start = std::chrono::steady_clock::now();
    while (!world.Get<Ragdoll>(*zombie).IsFrozen()) {
        physics.Step(1.0f / 60.0f);
        UpdateRagdolls(world, physics, 1.0f / 60.0f);
        ++steps;
    }
    const double milliseconds =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() / steps;
    std::printf("Zombie ragdoll: frozen after %.2f s, %.3f ms a step\n", steps / 60.0, milliseconds);
    EXPECT_LT(steps, static_cast<int>(kRagdollLongestFall * 60.0f)) << "it never came to rest";
    // Down on the floor, in one piece, not far from where it fell.
    const glm::vec3 lying = at(hips);
    const glm::vec3 skull = at(head);
    EXPECT_LT(lying.y, 0.45f);
    EXPECT_GT(lying.y, 0.0f);
    EXPECT_LT(skull.y, 0.5f);
    EXPECT_GT(skull.y, 0.0f);
    EXPECT_LT(glm::length(skull - lying), 0.9f);
    EXPECT_LT(glm::length(glm::vec2(lying.x - standing.x, lying.z - standing.z)), 2.0f);
}

TEST_F(AssetLibraryTest, TenZombiesFallTogether) {
    // ADR-0131: what ten corpses falling at once cost the physics, one thread.
    AssetLibrary library(*m_renderer, DAI_PROJECT_ASSET_DIR);
    const std::string model = "Factory/Monsters/zombie_hazmat/zombie_hazmat";
    const core::Result<const Model*> loaded = library.LoadModel(model + ".gltf");
    ASSERT_TRUE(loaded.has_value()) << core::Format(loaded.error());
    std::ifstream stream(std::filesystem::path(DAI_PROJECT_ASSET_DIR) / (model + ".ragdoll.json"), std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
    const core::Result<RagdollFile> file = ParseRagdoll(text);
    ASSERT_TRUE(file.has_value());

    ecs::World world;
    physics::PhysicsWorld physics;
    const std::array<glm::vec3, 4> floor{glm::vec3(-20.0f, 0.0f, -20.0f), glm::vec3(-20.0f, 0.0f, 20.0f),
                                         glm::vec3(20.0f, 0.0f, 20.0f), glm::vec3(20.0f, 0.0f, -20.0f)};
    const std::array<std::uint32_t, 6> indices{0, 1, 2, 0, 2, 3};
    ASSERT_TRUE(physics.AddStaticMesh(floor, indices).has_value());
    std::vector<ecs::Entity> zombies;
    for (int index = 0; index < 10; ++index) {
        const core::Result<ecs::Entity> zombie = Instantiate(world, **loaded);
        ASSERT_TRUE(zombie.has_value());
        // Close together, so that some fall on others.
        world.Get<ecs::LocalTransform>(*zombie).translation =
            glm::vec3(static_cast<float>(index % 5) * 0.7f, 0.0f, static_cast<float>(index / 5) * 0.9f);
        zombies.push_back(*zombie);
    }
    for (const ecs::Entity zombie : zombies) {
        ASSERT_TRUE(StartRagdoll(world, physics, zombie, *file, glm::vec3(0.3f, 0.0f, -1.0f)).has_value());
    }
    int steps = 0;
    double longest = 0.0;
    double total = 0.0;
    const auto falling = [&] {
        return std::ranges::any_of(zombies, [&](ecs::Entity zombie) { return !world.Get<Ragdoll>(zombie).IsFrozen(); });
    };
    while (falling()) {
        const auto start = std::chrono::steady_clock::now();
        physics.Step(1.0f / 60.0f);
        UpdateRagdolls(world, physics, 1.0f / 60.0f);
        const double milliseconds =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        longest = std::max(longest, milliseconds);
        total += milliseconds;
        ++steps;
    }
    std::printf("Ten zombie ragdolls: all frozen after %.2f s, %.3f ms a step on average, %.3f ms at most\n",
                steps / 60.0, total / steps, longest);
    EXPECT_LE(steps, static_cast<int>(kRagdollLongestFall * 60.0f) + 1);
    EXPECT_EQ(physics.RagdollCount(), 0u);
}

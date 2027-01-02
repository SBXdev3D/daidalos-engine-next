// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/animation/Face.hpp>
#include <daidalos/core/Error.hpp>
#include <daidalos/resources/LightProfile.hpp>
#include <daidalos/scene/Actors.hpp>
#include <daidalos/scene/EffectDocument.hpp>
#include <daidalos/scene/ImportSettings.hpp>
#include <daidalos/scene/Level.hpp>
#include <daidalos/scene/ParticleEffectFile.hpp>
#include <daidalos/scene/Ragdolls.hpp>
#include <daidalos/scene/SaveGame.hpp>
#include <daidalos/scene/SaveMigration.hpp>
#include <daidalos/scene/Sequence.hpp>
#include <daidalos/scene/Text.hpp>

#include <gtest/gtest.h>

#include <functional>
#include <ostream>
#include <string>
#include <string_view>

#include "../support/Mutations.hpp"

using namespace daidalos;

namespace {

struct Parsed {
    const char* name;
    std::string text;
    std::function<void(std::string_view)> parse;
};

void PrintTo(const Parsed& parsed, std::ostream* out) {
    *out << parsed.name;
}

std::string Asset(const char* file) {
    return testing_support::TextOf(std::filesystem::path(DAI_PROJECT_ASSET_DIR) / file);
}

class DamagedFileTest : public testing::TestWithParam<Parsed> {};

} // namespace

TEST_P(DamagedFileTest, IsRefusedOrReadButNeverCrashes) {
    ASSERT_FALSE(GetParam().text.empty()) << "The file to damage was not read";
    testing_support::GiveDamaged(GetParam().text, GetParam().parse);
}

INSTANTIATE_TEST_SUITE_P(
    Files, DamagedFileTest,
    testing::Values(
        Parsed{"Level", Asset("Starter/Starter.level.json"),
               [](std::string_view text) {
                   if (const core::Result<scene::Level> level = scene::ParseLevel(text)) {
                       // What is read can be written, and read again.
                       const core::Result<scene::Level> again = scene::ParseLevel(scene::WriteLevel(*level));
                       EXPECT_TRUE(again.has_value()) << core::Format(again.error());
                   }
               }},
        Parsed{"LargerLevel", Asset("Factory/Factory.level.json"),
               [](std::string_view text) { (void)scene::ParseLevel(text); }},
        Parsed{"Actor", R"({"stand": "wait", "walk": "walk", "face": "a.face.json", "bones": {"head": "Head"}})",
               [](std::string_view text) { (void)scene::ParseActor(text, "a"); }},
        Parsed{"ActedSequence", R"({"cues": [{"at": 0, "walk": {"actor": "her", "to": [1, 0, -2], "pace": 1.4}},
                   {"at": 1, "look": {"actor": "her", "at": "Cup"}}, {"at": 2, "act": {"actor": "her", "clip": "a"}},
                   {"at": 3, "say": {"actor": "her", "clip": "a.wav", "seconds": 2}},
                   {"at": 4, "take": {"actor": "her", "thing": "Cup", "hand": "left"}}]})",
               [](std::string_view text) { (void)scene::ParseSequence(text); }},
        Parsed{"Effect", Asset("Shared/Effects/explosion_smoke.effect.json"),
               [](std::string_view text) { (void)scene::ParseParticleEffect(text); }},
        Parsed{"Ribbon", Asset("Shared/Effects/lightning_indoor.ribbon.json"),
               [](std::string_view text) { (void)scene::ParseRibbonEffect(text); }},
        Parsed{"EffectDocument", Asset("Shared/Effects/steam_vent.effect.json"),
               [](std::string_view text) { (void)scene::EffectDocument::Parse(text); }},
        Parsed{"Face", Asset("Manor/Characters/investigator/investigator.face.json"),
               [](std::string_view text) { (void)animation::ParseFace(text, "her"); }},
        Parsed{"Ragdoll", Asset("Manor/Characters/guest/guest.ragdoll.json"),
               [](std::string_view text) { (void)scene::ParseRagdoll(text); }},
        Parsed{"Sequence", Asset("Manor/Sequences/cellar_tour.sequence.json"),
               [](std::string_view text) { (void)scene::ParseSequence(text); }},
        Parsed{"ImportSettings", Asset("Manor/Props/armchair/armchair.gltf.import.json"),
               [](std::string_view text) { (void)scene::ParseImportSettings(text); }},
        Parsed{"Text", Asset("Text/fr.json"), [](std::string_view text) { (void)scene::TextTable::Parse(text); }},
        Parsed{"LevelChanges",
               R"([{"renamed": {"Door": "Cellar door"}, "moved": ["Chair"]}, {"removed": ["Lamp"], "added": ["Key"]}])",
               [](std::string_view text) { (void)scene::ParseLevelChanges(text); }},
        Parsed{"LightProfile", Asset("Shared/Lights/bare_bulb.ies"),
               [](std::string_view text) { (void)resources::ParseIes(text); }},
        Parsed{"Save",
               testing_support::TextOf(std::filesystem::path(DAI_TEST_ASSET_DIR) / "saves/manor-0.1.0.save")
                   .substr(0, 20000),
               [](std::string_view text) {
                   const core::Result<scene::SaveData> data = scene::SaveData::Parse(text);
                   if (!data) {
                       return;
                   }
                   // A value of the wrong kind is no value.
                   for (const std::string& key : data->Keys()) {
                       (void)data->Number(key);
                       (void)data->Flag(key);
                       (void)data->Text(key);
                       (void)data->Vector(key);
                       (void)data->Rotation(key);
                   }
               }}),
    [](const testing::TestParamInfo<Parsed>& tested) { return std::string(tested.param.name); });

// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/animation/Face.hpp>
#include <daidalos/resources/ModelData.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <string>

#include "HerFace.hpp"

using namespace daidalos;

namespace {

const std::filesystem::path kHer =
    std::filesystem::path(DAI_PROJECT_ASSET_DIR) / "Manor" / "Characters" / "investigator";

core::Result<animation::FaceSet> HerFaceFile() {
    std::ifstream stream(kHer / "investigator.face.json", std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
    return animation::ParseFace(text, "investigator.face.json");
}

float AmountOf(const manor::HerLook& look, std::string_view expression) {
    float amount = 0.0f;
    for (const animation::Worn& worn : look.expressions) {
        amount += worn.expression == expression ? worn.amount : 0.0f;
    }
    return amount;
}

float WholeOf(const manor::HerLook& look) {
    float amount = 0.0f;
    for (const animation::Worn& worn : look.expressions) {
        amount += worn.amount;
    }
    return amount;
}

} // namespace

TEST(HerFace, BothHerModelsHaveAllThatItAsksFor) {
    const core::Result<animation::FaceSet> face = HerFaceFile();
    ASSERT_TRUE(face.has_value()) << core::Format(face.error());
    for (const char* file : {"investigator.gltf", "investigator_cinematic.gltf"}) {
        const core::Result<resources::ModelData> model = resources::LoadModelFile(kHer / file);
        ASSERT_TRUE(model.has_value()) << core::Format(model.error());
        std::set<std::string, std::less<>> targets;
        std::size_t shaped = 0;
        for (const resources::ModelPrimitive& part : model->primitives) {
            targets.insert(part.mesh.morphs.names.begin(), part.mesh.morphs.names.end());
            if (!part.mesh.morphs.names.empty()) {
                ++shaped;
                EXPECT_EQ(part.mesh.morphs.first.size(), part.mesh.vertices.size() + 1);
                EXPECT_EQ(part.mesh.morphs.first.back(), part.mesh.morphs.deltas.size());
            }
        }
        EXPECT_EQ(shaped, 5U) << "her skin, the corners of her eyes, her mouth, her eyes and her lashes";
        const auto has = [&](const std::string& unit) {
            return targets.contains(unit) || (targets.contains(unit + "Left") && targets.contains(unit + "Right"));
        };
        for (const auto* shapes : {&face->expressions, &face->visemes}) {
            for (const auto& [name, shape] : *shapes) {
                for (const auto& [unit, amount] : shape.units) {
                    EXPECT_TRUE(has(unit)) << file << ": " << name << " asks for " << unit;
                }
            }
        }
        for (const auto& [whole, half] : face->halves) {
            EXPECT_TRUE(targets.contains(whole) && targets.contains(half)) << whole;
        }
    }
}

TEST(HerFace, ShowsWhatIsMostUrgent) {
    const core::Result<animation::FaceSet> face = HerFaceFile();
    ASSERT_TRUE(face.has_value());
    const auto known = [&face](const manor::HerLook& look) {
        for (const animation::Worn& worn : look.expressions) {
            EXPECT_TRUE(face->expressions.contains(worn.expression)) << worn.expression;
        }
        EXPECT_LE(WholeOf(look), 1.0001f);
    };
    const manor::HerLook calm = manor::LookOf({});
    known(calm);
    EXPECT_EQ(AmountOf(calm, "scared"), 0.0f);

    const manor::HerLook afraid = manor::LookOf({.fear = 1.0f});
    known(afraid);
    EXPECT_GT(AmountOf(afraid, "scared"), 0.9f);
    EXPECT_GT(AmountOf(manor::LookOf({.fear = 0.6f}), "nervous"), 0.6f);

    const manor::HerLook struck = manor::LookOf({.fear = 1.0f, .hurt = 1.0f});
    known(struck);
    EXPECT_FLOAT_EQ(AmountOf(struck, "pain"), 1.0f);
    EXPECT_LT(struck.seconds, calm.seconds) << "a wound shows at once";

    EXPECT_GT(AmountOf(manor::LookOf({.held = 0.1f}), "terror"), 0.9f);
    const manor::HerLook fights = manor::LookOf({.fear = 1.0f, .held = 3.0f});
    known(fights);
    EXPECT_GT(AmountOf(fights, "grit"), 0.9f);

    const manor::HerLook dead = manor::LookOf({.fear = 1.0f, .hurt = 1.0f, .dead = true, .held = 1.0f});
    known(dead);
    EXPECT_FLOAT_EQ(AmountOf(dead, "dead"), 1.0f);
    known(manor::LookOf({.fear = 0.8f, .winded = 1.0f, .danger = true, .armed = true, .sinceShot = 0.0f}));
}

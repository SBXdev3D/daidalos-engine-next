// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include "Dead.hpp"

#include <daidalos/core/Result.hpp>
#include <daidalos/resources/ModelData.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <filesystem>
#include <map>
#include <utility>
#include <vector>

using namespace daidalos;

namespace manor_test {

namespace {

std::shared_ptr<const animation::ClipSet> Load(const std::string& name) {
    const std::filesystem::path path = std::filesystem::path(DAI_PROJECT_ASSET_DIR) / "Manor" / "Characters" /
                                       name.substr(0, name.find('_')) / (name + ".gltf");
    const core::Result<resources::ModelData> data = resources::LoadModelFile(path);
    if (!data) {
        ADD_FAILURE() << core::Format(data.error());
        return nullptr;
    }
    std::vector<math::Transform> rest;
    std::vector<std::int32_t> parents;
    std::vector<std::string> names;
    for (const resources::ModelNode& node : data->nodes) {
        rest.push_back(node.local);
        parents.push_back(node.parent ? static_cast<std::int32_t>(*node.parent) : animation::kNoParent);
        names.push_back(node.name);
    }
    return std::make_shared<const animation::ClipSet>(
        animation::MakeClipSet(data->animations, std::move(rest), std::move(parents), std::move(names)));
}

} // namespace

std::shared_ptr<const animation::ClipSet> ClipsOf(const std::string& name) {
    // Kept: most of a test's time is a model's reading.
    static std::map<std::string, std::shared_ptr<const animation::ClipSet>> read;
    auto& clips = read[name];
    if (clips == nullptr) {
        clips = Load(name);
    }
    return clips;
}

} // namespace manor_test

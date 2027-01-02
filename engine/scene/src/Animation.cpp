// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/animation/Animation.hpp>
#include <daidalos/core/Assert.hpp>
#include <daidalos/core/Profile.hpp>
#include <daidalos/ecs/Transform.hpp>

#include <glm/common.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <utility>

namespace daidalos::animation {

namespace {

glm::quat ToQuaternion(const glm::vec4& value) {
    return glm::quat(value.w, value.x, value.y, value.z);
}

void Store(const resources::AnimationChannel& channel, const glm::vec4& value, math::Transform& transform) {
    switch (channel.path) {
    case resources::AnimationPath::Translation:
        transform.translation = glm::vec3(value);
        break;
    case resources::AnimationPath::Rotation:
        transform.rotation = ToQuaternion(value);
        break;
    case resources::AnimationPath::Scale:
        transform.scale = glm::vec3(value);
        break;
    }
}

} // namespace

std::optional<std::size_t> ClipSet::Find(std::string_view name) const {
    for (std::size_t index = 0; index < clips.size(); ++index) {
        if (clips[index].name == name) {
            return index;
        }
    }
    return std::nullopt;
}

ClipSet MakeClipSet(std::span<const resources::AnimationData> animations, std::vector<math::Transform> restPose,
                    std::vector<std::int32_t> parents, std::vector<std::string> names) {
    ClipSet set;
    set.restPose = std::move(restPose);
    set.parents = std::move(parents);
    set.names = std::move(names);
    if (set.parents.size() != set.restPose.size()) {
        set.parents.assign(set.restPose.size(), kNoParent);
    }
    set.names.resize(set.restPose.size());
    set.clips.reserve(animations.size());
    for (const resources::AnimationData& animation : animations) {
        Clip& clip = set.clips.emplace_back();
        clip.name = animation.name;
        for (const resources::AnimationChannel& channel : animation.channels) {
            if (channel.node >= set.restPose.size() || channel.times.empty() ||
                channel.times.size() != channel.values.size()) {
                continue;
            }
            clip.duration = std::max(clip.duration, channel.times.back());
            clip.channels.push_back(channel);
            if (std::ranges::find(clip.targets, channel.node) == clip.targets.end()) {
                clip.targets.push_back(channel.node);
            }
        }
    }
    return set;
}

glm::vec4 SampleChannel(const resources::AnimationChannel& channel, float time) {
    DAI_ASSERT(!channel.times.empty() && channel.times.size() == channel.values.size(),
               "A channel needs one value per key");
    const std::vector<float>& times = channel.times;
    const bool rotation = channel.path == resources::AnimationPath::Rotation;
    const auto finish = [rotation](const glm::vec4& value) {
        if (!rotation) {
            return value;
        }
        const glm::quat normalized = glm::normalize(ToQuaternion(value));
        return glm::vec4(normalized.x, normalized.y, normalized.z, normalized.w);
    };
    if (time <= times.front()) {
        return finish(channel.values.front());
    }
    if (time >= times.back()) {
        return finish(channel.values.back());
    }

    // The first key after the time, and the one before it.
    const auto next = static_cast<std::size_t>(std::ranges::upper_bound(times, time) - times.begin());
    const std::size_t previous = next - 1;
    const glm::vec4& a = channel.values[previous];
    const glm::vec4& b = channel.values[next];
    if (channel.interpolation == resources::AnimationInterpolation::Step) {
        return finish(a);
    }
    const float span = times[next] - times[previous];
    const float weight = span > 0.0f ? (time - times[previous]) / span : 0.0f;
    if (rotation) {
        const glm::quat mixed = glm::normalize(glm::slerp(ToQuaternion(a), ToQuaternion(b), weight));
        return {mixed.x, mixed.y, mixed.z, mixed.w};
    }
    return glm::mix(a, b, weight);
}

void SamplePose(const Clip& clip, float time, std::span<math::Transform> pose) {
    for (const resources::AnimationChannel& channel : clip.channels) {
        if (channel.node < pose.size()) {
            Store(channel, SampleChannel(channel, time), pose[channel.node]);
        }
    }
}

math::Transform Blend(const math::Transform& a, const math::Transform& b, float weight) {
    math::Transform result;
    result.translation = glm::mix(a.translation, b.translation, weight);
    // glm::slerp goes the short way.
    result.rotation = glm::normalize(glm::slerp(a.rotation, b.rotation, weight));
    result.scale = glm::mix(a.scale, b.scale, weight);
    return result;
}

Animator::Animator(std::shared_ptr<const ClipSet> clips, std::vector<ecs::Entity> targets)
    : m_clips(std::move(clips)), m_targets(std::move(targets)) {
    DAI_ASSERT(m_clips != nullptr, "An animator needs clips");
    DAI_ASSERT(m_targets.size() == m_clips->restPose.size(), "An animator needs one target per node");
    m_layers.emplace_back();
    m_events.resize(m_clips->clips.size());
    // A clip set made by hand may not know the hierarchy: its nodes are then roots.
    m_parents = m_clips->parents.size() == m_clips->restPose.size()
                    ? m_clips->parents
                    : std::vector<std::int32_t>(m_clips->restPose.size(), kNoParent);
}

std::optional<std::uint32_t> Animator::NodeNamed(std::string_view name) const {
    const auto& names = m_clips->names;
    const auto found = std::ranges::find(names, name);
    return found == names.end() ? std::nullopt : std::optional(static_cast<std::uint32_t>(found - names.begin()));
}

bool Animator::Start(Layer& layer, Track next, float fade, bool restart) {
    const bool same = next.space != nullptr ? layer.current.space == next.space : layer.current.clip == next.clip;
    if (same && layer.current.Playing() && !restart) {
        layer.current.speed = next.speed;
        layer.current.loop = next.loop;
        return true;
    }
    if (layer.current.Playing() && fade > 0.0f) {
        layer.previous = layer.current;
        layer.fade = fade;
        layer.fadeElapsed = 0.0f;
    } else {
        layer.previous = {};
        layer.fade = 0.0f;
    }
    layer.current = std::move(next);
    AdvanceTrack(layer.current, layer.parameter, 0.0f); // Brings the start time inside the clip.
    return true;
}

bool Animator::Play(std::string_view clip, const PlayOptions& options, std::size_t layer) {
    const std::optional<std::size_t> found = m_clips->Find(clip);
    if (!found.has_value() || layer >= m_layers.size()) {
        return false;
    }
    return Start(m_layers[layer],
                 Track{.clip = found,
                       .time = std::max(options.startTime, 0.0f),
                       .speed = std::max(options.speed, 0.0f),
                       .loop = options.loop},
                 options.fade, options.restart);
}

bool Animator::PlayBlend(std::shared_ptr<const BlendSpace> space, const PlayOptions& options, std::size_t layer) {
    if (space == nullptr || space->points.empty() || layer >= m_layers.size() ||
        std::ranges::any_of(space->points,
                            [&](const BlendPoint& point) { return point.clip >= m_clips->clips.size(); })) {
        return false;
    }
    // A space's time is a phase of its cycle, from 0 to 1.
    const float duration = Duration(Track{.space = space}, m_layers[layer].parameter);
    const float phase = duration > 0.0f ? std::max(options.startTime, 0.0f) / duration : 0.0f;
    return Start(
        m_layers[layer],
        Track{.space = std::move(space), .time = phase, .speed = std::max(options.speed, 0.0f), .loop = options.loop},
        options.fade, options.restart);
}

void Animator::SetParameter(glm::vec2 value, std::size_t layer) {
    if (layer < m_layers.size()) {
        m_layers[layer].parameter = value;
    }
}

void Animator::SetSpeed(float speed, std::size_t layer) {
    if (layer < m_layers.size()) {
        m_layers[layer].current.speed = std::max(speed, 0.0f);
    }
}

std::size_t Animator::AddLayer(const LayerOptions& options) {
    Layer& layer = m_layers.emplace_back();
    layer.additive = options.additive;
    if (!options.roots.empty()) {
        layer.mask = MaskFrom(m_parents, m_clips->names, options.roots);
    }
    return m_layers.size() - 1;
}

void Animator::SetLayerWeight(std::size_t layer, float weight, float seconds) {
    if (layer >= m_layers.size()) {
        return;
    }
    Layer& target = m_layers[layer];
    target.targetWeight = glm::clamp(weight, 0.0f, 1.0f);
    if (seconds <= 0.0f) {
        target.weight = target.targetWeight;
        target.weightRate = 0.0f;
    } else {
        target.weightRate = std::abs(target.targetWeight - target.weight) / seconds;
    }
}

bool Animator::SetRootMotion(std::string_view node) {
    const std::optional<std::uint32_t> found = NodeNamed(node);
    if (!found.has_value()) {
        return false;
    }
    m_rootNode = found;
    return true;
}

RootMotion Animator::TakeRootMotion() {
    RootMotion motion;
    if (m_rootNode.has_value()) {
        // In the model's space: through the root's parent, as it was last applied.
        const std::int32_t parent = m_parents[*m_rootNode];
        const glm::mat4 parentSpace = parent != kNoParent && static_cast<std::size_t>(parent) < m_model.size()
                                          ? m_model[static_cast<std::size_t>(parent)]
                                          : glm::mat4(1.0f);
        motion.translation = glm::vec3(parentSpace * glm::vec4(m_rootTravel, 0.0f));
    }
    m_rootTravel = glm::vec3(0.0f);
    return motion;
}

void Animator::SetEvents(std::string_view clip, std::vector<ClipEvent> events) {
    if (const std::optional<std::size_t> found = m_clips->Find(clip)) {
        std::ranges::sort(events, {}, &ClipEvent::time);
        m_events[*found] = std::move(events);
    }
}

std::vector<std::string> Animator::TakeEvents() {
    return std::exchange(m_passed, {});
}

std::optional<std::size_t> Animator::AddTwoBoneIk(std::string_view root, std::string_view middle,
                                                  std::string_view end) {
    const std::optional<std::uint32_t> a = NodeNamed(root);
    const std::optional<std::uint32_t> b = NodeNamed(middle);
    const std::optional<std::uint32_t> c = NodeNamed(end);
    if (!a || !b || !c) {
        return std::nullopt;
    }
    m_chains.push_back({.root = *a, .middle = *b, .end = *c});
    return m_chains.size() - 1;
}

void Animator::SetIkTarget(std::size_t chain, const glm::vec3& target, const glm::vec3& pole, float weight,
                           float rootGoes, const std::optional<glm::vec3>& rootAt) {
    if (chain < m_chains.size()) {
        m_chains[chain].target = target;
        m_chains[chain].pole = pole;
        m_chains[chain].weight = glm::clamp(weight, 0.0f, 1.0f);
        m_chains[chain].rootGoes = rootGoes;
        m_chains[chain].rootAt = rootAt;
    }
}

bool Animator::SetLookChain(std::span<const std::pair<std::string, float>> joints, const glm::vec3& forward,
                            float maxAngle) {
    std::vector<LookJoint> chain;
    for (const auto& [name, share] : joints) {
        const std::optional<std::uint32_t> node = NodeNamed(name);
        if (!node.has_value()) {
            return false;
        }
        chain.push_back({*node, share});
    }
    m_lookChain = std::move(chain);
    m_lookForward = forward;
    m_lookMaxAngle = maxAngle;
    return true;
}

bool Animator::SetLookChainFacing(std::span<const std::pair<std::string, float>> joints, const glm::vec3& forward,
                                  float maxAngle) {
    const std::optional<std::uint32_t> head = joints.empty() ? std::nullopt : NodeNamed(joints.back().first);
    if (!head.has_value()) {
        return false;
    }
    std::vector<glm::mat4> rest(m_clips->restPose.size());
    ModelSpace(m_clips->restPose, m_parents, rest);
    const glm::vec3 inHead = glm::inverse(glm::mat3(rest[*head])) * forward;
    return SetLookChain(joints, glm::normalize(inHead), maxAngle);
}

void Animator::SetLookTarget(const glm::vec3& target, float weight) {
    m_lookTarget = target;
    m_lookWeight = glm::clamp(weight, 0.0f, 1.0f);
}

bool Animator::SetFootwork(const FootworkOptions& options) {
    if (!m_rootNode.has_value()) {
        return false;
    }
    m_footwork = Footwork::Make(*m_clips, *m_rootNode, options);
    return m_footwork.has_value();
}

bool Animator::SetLiveliness(const LivelinessOptions& options) {
    m_liveliness = Liveliness::Make(*m_clips, options);
    return m_liveliness.has_value();
}

void Animator::SetLivelinessWeights(const LivelinessWeights& weights) {
    if (m_liveliness.has_value()) {
        m_liveliness->SetWeights(weights);
    }
}

bool Animator::SetClimber(const ClimberNames& names, float scale) {
    m_climber = ClimberRig::Make(*m_clips, names, scale);
    return m_climber.has_value();
}

bool Animator::Reaches() const {
    return std::ranges::any_of(m_chains, [](const TwoBone& chain) { return chain.weight > 0.0f; });
}

void Animator::Follow(const glm::mat4& modelToWorld, float delta) {
    if (m_liveliness.has_value()) {
        m_liveliness->Follow(modelToWorld, delta);
        const Clip* clip = Current();
        const float rate = clip != nullptr ? m_liveliness->RateOf(clip->name) : 1.0f;
        m_layers.front().uneven = rate;
        if (m_footwork.has_value()) {
            m_footwork->SetUneven(rate);
        }
    }
    if (!m_footwork.has_value()) {
        return;
    }
    m_footwork->Plays(Current());
    const Footwork::Gait ground = Climbs() ? Footwork::Gait::Free : m_footwork->GaitOf(Current());
    m_footwork->Follow(modelToWorld, delta, ground);
    if (ground == Footwork::Gait::Walking) {
        Track& walk = m_layers.front().current;
        walk.speed = m_footwork->Rate();
        m_layers.front().uneven = 1.0f; // The feet's own rate has it.
        if (const std::optional<float> start = m_footwork->TakeStart()) {
            walk.time = *start * m_clips->clips[*walk.clip].duration;
        }
    }
}

const Clip* Animator::Current() const {
    const Track& track = m_layers.front().current;
    return track.clip.has_value() ? &m_clips->clips[*track.clip] : nullptr;
}

bool Animator::Finished() const {
    const Track& track = m_layers.front().current;
    if (!track.Playing() || track.loop) {
        return false;
    }
    return track.space != nullptr ? track.time >= 1.0f : track.time >= m_clips->clips[*track.clip].duration;
}

float Animator::Duration(const Track& track, glm::vec2 parameter) const {
    if (track.clip.has_value()) {
        return m_clips->clips[*track.clip].duration;
    }
    if (track.space == nullptr) {
        return 0.0f;
    }
    float duration = 0.0f;
    for (const BlendWeight& weight : BlendWeights(*track.space, parameter)) {
        duration += weight.weight * m_clips->clips[track.space->points[weight.point].clip].duration;
    }
    return duration;
}

bool Animator::AdvanceTrack(Track& track, glm::vec2 parameter, float delta) const {
    if (!track.Playing()) {
        return false;
    }
    // A clip's time is in seconds; a space's is the phase of its cycle.
    const float duration = Duration(track, parameter);
    const float length = track.space != nullptr ? 1.0f : duration;
    if (duration <= 0.0f) {
        track.time = 0.0f;
        return false;
    }
    track.time += delta * track.speed * (length / duration);
    if (track.loop) {
        const bool wrapped = track.time >= length;
        track.time = std::fmod(track.time, length);
        return wrapped;
    }
    track.time = std::min(track.time, length);
    return false;
}

void Animator::SampleTrack(const Track& track, glm::vec2 parameter, std::span<math::Transform> pose,
                           std::vector<std::uint8_t>& moved) {
    std::ranges::copy(m_clips->restPose, pose.begin());
    std::ranges::fill(moved, std::uint8_t{0});
    const auto mark = [&moved](const Clip& clip) {
        for (const std::uint32_t target : clip.targets) {
            moved[target] = 1;
        }
    };
    if (track.clip.has_value()) {
        const Clip& clip = m_clips->clips[*track.clip];
        SamplePose(clip, track.time, pose);
        mark(clip);
        return;
    }
    if (track.space == nullptr) {
        return;
    }
    // Each clip at the same phase of its own cycle, blended in by its weight.
    float total = 0.0f;
    m_scratch.resize(pose.size());
    for (const BlendWeight& weight : BlendWeights(*track.space, parameter)) {
        if (weight.weight <= 0.0f) {
            continue;
        }
        const Clip& clip = m_clips->clips[track.space->points[weight.point].clip];
        std::ranges::copy(m_clips->restPose, m_scratch.begin());
        SamplePose(clip, track.time * clip.duration, m_scratch);
        mark(clip);
        total += weight.weight;
        const float share = weight.weight / total;
        for (std::size_t node = 0; node < pose.size(); ++node) {
            pose[node] = total == weight.weight ? m_scratch[node] : Blend(pose[node], m_scratch[node], share);
        }
    }
}

glm::vec3 Animator::RootTravel(const Track& track, glm::vec2 parameter, float from, float to, bool wrapped) const {
    const auto travel = [&](const Clip& clip, float start, float end) {
        for (const resources::AnimationChannel& channel : clip.channels) {
            if (channel.node == *m_rootNode && channel.path == resources::AnimationPath::Translation) {
                const auto at = [&](float time) { return glm::vec3(SampleChannel(channel, time)); };
                glm::vec3 moved = at(end) - at(start);
                if (wrapped) {
                    moved += at(clip.duration) - at(0.0f);
                }
                return moved;
            }
        }
        return glm::vec3(0.0f);
    };
    if (track.clip.has_value()) {
        return travel(m_clips->clips[*track.clip], from, to);
    }
    glm::vec3 moved(0.0f);
    if (track.space != nullptr) {
        for (const BlendWeight& weight : BlendWeights(*track.space, parameter)) {
            const Clip& clip = m_clips->clips[track.space->points[weight.point].clip];
            moved += weight.weight * travel(clip, from * clip.duration, to * clip.duration);
        }
    }
    return moved;
}

void Animator::PassEvents(const Track& track, glm::vec2 parameter, float from, float to, bool wrapped) {
    if (track.clip.has_value()) {
        EventsPassed(m_events[*track.clip], from, to, wrapped, m_passed);
        return;
    }
    if (track.space == nullptr) {
        return;
    }
    // The clip that weighs most in the blend says when the feet land.
    std::optional<BlendWeight> heaviest;
    for (const BlendWeight& weight : BlendWeights(*track.space, parameter)) {
        if (!heaviest || weight.weight > heaviest->weight) {
            heaviest = weight;
        }
    }
    if (heaviest) {
        const std::size_t clip = track.space->points[heaviest->point].clip;
        const float duration = m_clips->clips[clip].duration;
        EventsPassed(m_events[clip], from * duration, to * duration, wrapped, m_passed);
    }
}

void Animator::Advance(float delta) {
    m_leaving += delta;
    for (std::size_t index = 0; index < m_layers.size(); ++index) {
        Layer& layer = m_layers[index];
        const float from = layer.current.time;
        const bool wrapped = AdvanceTrack(layer.current, layer.parameter, delta * layer.uneven);
        if (layer.weight >= 0.5f) {
            PassEvents(layer.current, layer.parameter, from, layer.current.time, wrapped);
        }
        if (index == 0 && m_rootNode.has_value()) {
            // The previous clip moves the root as much as it still shows.
            const float shown = layer.previous.Playing() && layer.fade > 0.0f
                                    ? 1.0f - std::clamp(layer.fadeElapsed / layer.fade, 0.0f, 1.0f)
                                    : 0.0f;
            m_rootTravel +=
                (1.0f - shown) * RootTravel(layer.current, layer.parameter, from, layer.current.time, wrapped);
            if (layer.previous.Playing()) {
                const float before = layer.previous.time;
                const bool previousWrapped = AdvanceTrack(layer.previous, layer.parameter, delta);
                m_rootTravel +=
                    shown * RootTravel(layer.previous, layer.parameter, before, layer.previous.time, previousWrapped);
            }
        } else if (layer.previous.Playing()) {
            AdvanceTrack(layer.previous, layer.parameter, delta);
        }
        if (layer.previous.Playing()) {
            layer.fadeElapsed += delta;
        }
        if (layer.weight != layer.targetWeight) {
            const float step = layer.weightRate * delta;
            layer.weight = layer.weight < layer.targetWeight ? std::min(layer.weight + step, layer.targetWeight)
                                                             : std::max(layer.weight - step, layer.targetWeight);
        }
    }
}

void Animator::SetCarried(const glm::vec3& carried) {
    if (m_footwork.has_value()) {
        m_footwork->SetCarried(carried);
    }
}

void Animator::SetGrounded(bool grounded) {
    if (m_footwork.has_value()) {
        m_footwork->SetGrounded(grounded);
    }
}

void Animator::LeavePose(std::vector<math::Transform> pose, float seconds) {
    if (pose.size() != m_clips->restPose.size()) {
        return;
    }
    m_left = std::move(pose);
    m_leaves = std::max(seconds, 0.0f);
    m_leaving = 0.0f;
}

namespace {

/// Has a bone take a share of the roll that the one below it has about it, which stays where and as it is.
void ShareRoll(math::Transform& bone, math::Transform& below, const glm::quat& rest, float share) {
    if (glm::length(below.translation) < 1e-4f) {
        return;
    }
    const glm::vec3 axis = glm::normalize(below.translation);
    const glm::quat turned = below.rotation * glm::inverse(rest);
    const float angle = std::remainder(
        2.0f * std::atan2(glm::dot(glm::vec3(turned.x, turned.y, turned.z), axis), turned.w), glm::two_pi<float>());
    const glm::quat roll = glm::angleAxis(angle * share, axis);
    bone.rotation = glm::normalize(bone.rotation * roll);
    below.rotation = glm::normalize(glm::inverse(roll) * below.rotation);
}

} // namespace

void Animator::SetPhase(float phase, std::size_t layer) {
    if (layer >= m_layers.size()) {
        return;
    }
    Track& track = m_layers[layer].current;
    const float length = track.clip.has_value() ? m_clips->clips[*track.clip].duration : 1.0f;
    track.time = (phase - std::floor(phase)) * length;
}

void Animator::PoseAsTold() {
    if (!Climbs()) {
        for (const AddedTurn& added : m_added) {
            if (added.node >= m_pose.size()) {
                continue;
            }
            glm::quat above(1.0f, 0.0f, 0.0f, 0.0f);
            for (std::int32_t node = m_parents[added.node]; node != kNoParent;
                 node = m_parents[static_cast<std::size_t>(node)]) {
                above = m_pose[static_cast<std::size_t>(node)].rotation * above;
            }
            glm::quat& own = m_pose[added.node].rotation;
            own = glm::normalize(glm::inverse(above) * added.turn * above * own);
            m_moved[added.node] = 1;
        }
    }
    for (const PosedNode& posed : m_posed) {
        if (posed.node < m_pose.size() && posed.weight > 0.0f) {
            glm::quat& own = m_pose[posed.node].rotation;
            own = glm::slerp(own, posed.rotation, std::min(posed.weight, 1.0f));
            m_moved[posed.node] = 1;
        }
    }
}

void Animator::Apply(ecs::World& world, const glm::mat4& modelToWorld, const GroundProbe& probe) {
    const std::size_t nodes = m_clips->restPose.size();
    if (std::ranges::none_of(m_layers, [](const Layer& layer) { return layer.current.Playing(); })) {
        return;
    }
    m_pose.assign(m_clips->restPose.begin(), m_clips->restPose.end());
    m_layerPose.resize(nodes);
    m_fadingPose.resize(nodes);
    m_moved.assign(nodes, 0);
    m_layerMoved.assign(nodes, 0);
    m_fadingMoved.assign(nodes, 0);
    for (std::size_t index = 0; index < m_layers.size(); ++index) {
        Layer& layer = m_layers[index];
        if (!layer.current.Playing() || (index > 0 && layer.weight <= 0.0f)) {
            continue;
        }
        SampleTrack(layer.current, layer.parameter, m_layerPose, m_layerMoved);
        if (layer.previous.Playing()) {
            SampleTrack(layer.previous, layer.parameter, m_fadingPose, m_fadingMoved);
            const float weight = std::clamp(layer.fadeElapsed / layer.fade, 0.0f, 1.0f);
            for (std::size_t node = 0; node < nodes; ++node) {
                if (m_layerMoved[node] != 0 || m_fadingMoved[node] != 0) {
                    m_layerPose[node] = Blend(m_fadingPose[node], m_layerPose[node], weight);
                    m_layerMoved[node] = 1;
                }
            }
            // Once the previous clip is written at no weight, its nodes are where the current one wants them.
            if (layer.fadeElapsed >= layer.fade) {
                layer.previous = {};
            }
        }
        if (index == 0) {
            for (std::size_t node = 0; node < nodes; ++node) {
                if (m_layerMoved[node] != 0) {
                    m_pose[node] = m_layerPose[node];
                    m_moved[node] = 1;
                }
            }
            // Root motion plays in place: the root keeps its height, and the game moves the character.
            if (m_rootNode.has_value()) {
                m_pose[*m_rootNode].translation.x = m_clips->restPose[*m_rootNode].translation.x;
                m_pose[*m_rootNode].translation.z = m_clips->restPose[*m_rootNode].translation.z;
            }
            continue;
        }
        // A layer weighs on the nodes its clips move, within its mask.
        m_layerMask.assign(nodes, 0.0f);
        for (std::size_t node = 0; node < nodes; ++node) {
            if (m_layerMoved[node] != 0) {
                m_layerMask[node] = layer.mask.empty() ? 1.0f : layer.mask[node];
                m_moved[node] = m_moved[node] != 0 || m_layerMask[node] > 0.0f ? 1 : 0;
            }
        }
        if (layer.additive) {
            // The difference from the first pose of the layer's clip.
            Track first = layer.current;
            first.time = 0.0f;
            m_reference.resize(nodes);
            SampleTrack(first, layer.parameter, m_reference, m_fadingMoved);
            AddOnto(m_pose, m_layerPose, m_reference, m_layerMask, layer.weight);
        } else {
            BlendInto(m_pose, m_layerPose, m_layerMask, layer.weight);
        }
    }

    if (m_footwork.has_value()) {
        const Clip* clip = Current();
        const float phase =
            clip != nullptr && clip->duration > 0.0f ? m_layers.front().current.time / clip->duration : 0.0f;
        m_footwork->Place(m_pose, m_parents, phase, m_moved, probe);
    }

    if (Climbs()) {
        m_climber->Apply(m_pose, m_parents, m_climb, glm::inverse(modelToWorld), m_moved);
    }

    PoseAsTold();

    // IK and the look-at, in the model's space, towards targets in the world.
    const bool bending = Reaches() || (!m_lookChain.empty() && m_lookWeight > 0.0f);
    const std::span<const std::int32_t> parents = m_parents;
    if (bending) {
        m_animated.resize(nodes);
        ModelSpace(m_pose, parents, m_animated);
        const glm::mat4 worldToModel = glm::inverse(modelToWorld);
        const auto inModel = [&worldToModel](const glm::vec3& point) {
            return glm::vec3(worldToModel * glm::vec4(point, 1.0f));
        };
        for (const TwoBone& chain : m_chains) {
            if (chain.weight > 0.0f) {
                if (chain.rootAt.has_value()) {
                    MoveNode(m_pose, parents, chain.root, inModel(*chain.rootAt), chain.weight);
                }
                SolveTwoBone(m_pose, parents, chain.root, chain.middle, chain.end, inModel(chain.target),
                             inModel(chain.pole), chain.weight, chain.rootGoes);
                m_moved[chain.root] = 1;
                m_moved[chain.middle] = 1;
            }
        }
        if (!m_lookChain.empty() && m_lookWeight > 0.0f) {
            LookAt(m_pose, parents, m_lookChain, m_lookForward, inModel(m_lookTarget), m_lookMaxAngle, m_lookWeight);
            for (const LookJoint& joint : m_lookChain) {
                m_moved[joint.node] = 1;
            }
        }
    }
    if (!bending) {
        m_animated.clear();
    }
    // Hands that climb hold on.
    if (m_liveliness.has_value() && !Climbs()) {
        m_liveliness->Apply(m_pose, m_parents, m_moved);
    }
    if (!m_left.empty()) {
        const float share = m_leaves > 0.0f ? std::clamp(m_leaving / m_leaves, 0.0f, 1.0f) : 1.0f;
        const float weight = share * share * (3.0f - (2.0f * share));
        for (std::size_t node = 0; node < nodes; ++node) {
            m_pose[node] = Blend(m_left[node], m_pose[node], weight);
        }
        // All of them, those no clip moves too: they lie as the physics left them.
        std::ranges::fill(m_moved, std::uint8_t{1});
        if (share >= 1.0f) {
            m_left.clear();
        }
    }
    m_model.resize(nodes);
    ModelSpace(m_pose, parents, m_model);
    if (m_turned.empty()) {
        m_held.clear();
    } else {
        m_held = m_model;
        for (const TurnedNode& turned : m_turned) {
            if (turned.node >= nodes || turned.against >= nodes || turned.weight <= 0.0f) {
                continue;
            }
            const auto rotation = [](const glm::mat4& matrix) {
                return glm::normalize(
                    glm::quat_cast(glm::mat3(glm::normalize(glm::vec3(matrix[0])), glm::normalize(glm::vec3(matrix[1])),
                                             glm::normalize(glm::vec3(matrix[2])))));
            };
            // As it is turned against the one above in the clips' pose, then as the physics has it.
            const glm::quat played = glm::inverse(rotation(m_held[turned.against])) * rotation(m_held[turned.node]);
            glm::quat asked = turned.rotation;
            if (glm::dot(played, asked) < 0.0f) {
                asked = -asked;
            }
            const glm::quat facing =
                rotation(m_model[turned.against]) * glm::slerp(played, asked, std::clamp(turned.weight, 0.0f, 1.0f));
            const std::int32_t parent = m_parents[turned.node];
            const glm::quat above = parent == kNoParent ? glm::quat(1.0f, 0.0f, 0.0f, 0.0f)
                                                        : rotation(m_model[static_cast<std::size_t>(parent)]);
            m_pose[turned.node].rotation = glm::normalize(glm::inverse(above) * facing);
            m_moved[turned.node] = 1;
            if (turned.shares > 0.0f && parent != kNoParent) {
                ShareRoll(m_pose[static_cast<std::size_t>(parent)], m_pose[turned.node],
                          m_clips->restPose[turned.node].rotation, turned.shares);
                m_moved[static_cast<std::size_t>(parent)] = 1;
            }
            ModelSpace(m_pose, parents, m_model);
        }
    }

    for (std::size_t node = 0; node < nodes; ++node) {
        if (m_moved[node] == 0) {
            continue;
        }
        if (auto* transform = world.TryGet<ecs::LocalTransform>(m_targets[node])) {
            static_cast<math::Transform&>(*transform) = m_pose[node];
        }
    }
}

void UpdateAnimators(ecs::World& world, float delta, const GroundProbe& probe) {
    DAI_PROFILE_SCOPE("animation::UpdateAnimators");
    world.Each<Animator>([&world, &probe, delta](ecs::Entity entity, Animator& animator) {
        if (animator.Feet() != nullptr || animator.Climbs() || animator.Life() != nullptr || animator.Reaches()) {
            // Feet stand still in the world, and hands hold what is there: they need the body where it is now, and not
            // where it was last drawn.
            glm::mat4 place(1.0f);
            for (ecs::Entity node = entity; !node.IsNull(); node = world.Parent(node)) {
                if (const auto* local = world.TryGet<ecs::LocalTransform>(node)) {
                    place = math::ToMatrix(*local) * place;
                }
            }
            animator.Follow(place, delta);
            animator.Advance(delta);
            animator.Apply(world, place, probe);
            return;
        }
        animator.Advance(delta);
        // A look-at target is in the world: the model's space is its root's, as last placed.
        const ecs::WorldTransform* placed = world.TryGet<ecs::WorldTransform>(entity);
        animator.Apply(world, placed != nullptr ? placed->matrix : glm::mat4(1.0f));
    });
}

} // namespace daidalos::animation

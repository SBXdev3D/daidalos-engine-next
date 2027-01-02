// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/animation/Climbing.hpp>
#include <daidalos/animation/Footwork.hpp>
#include <daidalos/animation/Liveliness.hpp>
#include <daidalos/animation/Pose.hpp>
#include <daidalos/ecs/World.hpp>
#include <daidalos/math/Transform.hpp>
#include <daidalos/resources/ModelData.hpp>

#include <glm/gtc/quaternion.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace daidalos::animation {

/// A named piece of motion, such as walking, for the nodes of one model (ADR-0020).
struct Clip {
    std::string name;
    /// Seconds: the time of the last key of any channel.
    float duration = 0.0f;
    /// Each one moves a node of the model, by its index in the model.
    std::vector<resources::AnimationChannel> channels;
    /// The nodes that the channels move, each once.
    std::vector<std::uint32_t> targets;
};

/// The clips of a model, and the pose its nodes rest in when no clip moves them. Shared by every
/// instance of the model.
struct ClipSet {
    std::vector<Clip> clips;
    /// For each node of the model, its local transform.
    std::vector<math::Transform> restPose;
    /// For each node, its parent, or kNoParent: parents come first (ADR-0142).
    std::vector<std::int32_t> parents;
    /// For each node, its name.
    std::vector<std::string> names;

    [[nodiscard]] std::optional<std::size_t> Find(std::string_view name) const;
};

/// Builds the clips of a model. Channels that point outside the rest pose are dropped. Without parents, every node is
/// a root; without names, nodes have none.
[[nodiscard]] ClipSet MakeClipSet(std::span<const resources::AnimationData> animations,
                                  std::vector<math::Transform> restPose, std::vector<std::int32_t> parents = {},
                                  std::vector<std::string> names = {});

/// The value of a channel at a time, which is clamped to its keys. A rotation comes back normalized.
[[nodiscard]] glm::vec4 SampleChannel(const resources::AnimationChannel& channel, float time);

/// Overwrites what the clip moves in the pose, which holds one transform per node of the model.
void SamplePose(const Clip& clip, float time, std::span<math::Transform> pose);

/// Blends two transforms: weight 0 gives a, 1 gives b. Rotations take the short way.
[[nodiscard]] math::Transform Blend(const math::Transform& a, const math::Transform& b, float weight);

struct PlayOptions {
    bool loop = true;
    /// Multiplies time. 0 holds the current pose.
    float speed = 1.0f;
    /// Seconds over which the previous clip fades out. 0 cuts at once.
    float fade = 0.2f;
    /// Seconds into the clip.
    float startTime = 0.0f;
    /// Plays the clip from the start even if it is already playing.
    bool restart = false;
};

/// A layer over the base one (ADR-0142): a clip or a blend space on some of the nodes, over what plays below.
struct LayerOptions {
    /// The nodes it plays on, by name, with every node below them; empty for all of them.
    std::vector<std::string> roots;
    /// Added onto what plays below, as its difference from its clip's first pose, rather than over it: a breath, a
    /// flinch, a weapon's recoil.
    bool additive = false;
};

/// A turn of a node on top of what plays, about the model's own axes.
struct AddedTurn {
    std::uint32_t node = 0;
    glm::quat turn{1.0f, 0.0f, 0.0f, 0.0f};
};

/// A node's rotation in its parent's space, in place of what plays, as much as its weight.
struct PosedNode {
    std::uint32_t node = 0;
    glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
    float weight = 1.0f;
};

/// A node turned by something else than the clips (ADR-0221): how it is turned against a node above it, over the pose
/// the clips give it, by its weight.
struct TurnedNode {
    std::uint32_t node = 0;
    std::uint32_t against = 0;
    glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
    float weight = 0.0f;
    /// How much of its roll about the bone above it that bone takes, as a forearm turns with its hand: the skin between
    /// them is twisted less.
    float shares = 0.0f;
};

/// How the root of the motion moved since it was last taken, in the model's space.
struct RootMotion {
    glm::vec3 translation{0.0f};
};

/// ECS component on the root of a model instance: plays its clips on the entities of its nodes, by writing their
/// LocalTransform (ADR-0020, ADR-0142). The base layer plays a clip or a blend space, and the clip before it fades
/// out under it; layers above play on parts of the body, over it or added onto it. Then two-bone IK and a look-at
/// bend the pose towards targets in the world. Root motion and clip events are taken by the game.
class Animator {
public:
    /// targets holds the entity of each node of the model, in the order of the rest pose.
    Animator(std::shared_ptr<const ClipSet> clips, std::vector<ecs::Entity> targets);

    /// Starts a clip on a layer, 0 for the base. Does nothing if the clip is already playing there, unless
    /// options.restart is set. Returns false for an unknown clip or layer, which leaves the animator as it was.
    bool Play(std::string_view clip, const PlayOptions& options = {}, std::size_t layer = 0);
    /// Plays a blend space on a layer: its clips in step, each as much as the parameter says.
    bool PlayBlend(std::shared_ptr<const BlendSpace> space, const PlayOptions& options = {}, std::size_t layer = 0);
    /// The parameter of the blend space a layer plays: a speed, or a velocity across and forward.
    void SetParameter(glm::vec2 value, std::size_t layer = 0);
    void SetSpeed(float speed, std::size_t layer = 0);
    /// Puts what a layer plays at a share of its cycle, from 0 to 1: for a walk in step with what the game counts its
    /// steps by (ADR-0243), played at no speed of its own.
    void SetPhase(float phase, std::size_t layer = 0);

    /// Adds a layer above the others: its index.
    std::size_t AddLayer(const LayerOptions& options);
    /// Fades a layer to a weight over seconds: 0 lets what is below show through.
    void SetLayerWeight(std::size_t layer, float weight, float seconds = 0.2f);
    [[nodiscard]] std::size_t LayerCount() const { return m_layers.size(); }

    /// The node whose motion across the ground moves the character (the hips): the base layer's clips then play
    /// in place, and TakeRootMotion gives what they moved. False for an unknown node.
    bool SetRootMotion(std::string_view node);
    /// What the root moved since the last call, in the model's space.
    [[nodiscard]] RootMotion TakeRootMotion();

    /// Moments of a clip, which TakeEvents gives as the clip passes them on a layer of half its weight or more.
    void SetEvents(std::string_view clip, std::vector<ClipEvent> events);
    /// The events passed since the last call, in order.
    [[nodiscard]] std::vector<std::string> TakeEvents();

    /// A chain that two-bone IK bends, by its nodes' names: its index, or nothing for an unknown node.
    std::optional<std::size_t> AddTwoBoneIk(std::string_view root, std::string_view middle, std::string_view end);
    /// Where a chain's end reaches for, and the side its middle bends to, in the world; weight 0 leaves it be.
    /// Its root goes along to a target too far, by rootGoes at most; or it is put at a place of its own, rootAt.
    void SetIkTarget(std::size_t chain, const glm::vec3& target, const glm::vec3& pole, float weight,
                     float rootGoes = 0.0f, const std::optional<glm::vec3>& rootAt = std::nullopt);
    /// The chain a look-at turns, from the spine to the head, with each joint's share, and the head's forward in its
    /// own space. False for an unknown node.
    bool SetLookChain(std::span<const std::pair<std::string, float>> joints, const glm::vec3& forward, float maxAngle);
    /// The same, for a head that looks the way the model faces as it rests: forward is that way in the model's space.
    bool SetLookChainFacing(std::span<const std::pair<std::string, float>> joints, const glm::vec3& forward,
                            float maxAngle);
    /// What the head looks at, in the world; weight 0 looks ahead.
    void SetLookTarget(const glm::vec3& target, float weight);

    /// Feet that carry the body (ADR-0214), on the base layer: they stay where they stand, the stride follows how fast
    /// the body goes, whatever speed its walk is played at, and it turns on the spot by stepping. After SetRootMotion.
    /// False when the model lacks the nodes or the walk.
    bool SetFootwork(const FootworkOptions& options);
    /// The body's feet, or null without SetFootwork.
    [[nodiscard]] const Footwork* Feet() const { return m_footwork ? &*m_footwork : nullptr; }
    /// What no clip has (ADR-0235): it breathes, it twitches, and its head and arms weigh. Over all its layers, under
    /// what the physics turns. False when the model lacks the nodes.
    bool SetLiveliness(const LivelinessOptions& options);
    /// How much of that shows. Nothing without SetLiveliness.
    void SetLivelinessWeights(const LivelinessWeights& weights);
    [[nodiscard]] const Liveliness* Life() const { return m_liveliness ? &*m_liveliness : nullptr; }
    /// The body it climbs ladders with (ADR-0220). False when the model lacks its nodes.
    bool SetClimber(const ClimberNames& names = {}, float scale = 1.0f);
    [[nodiscard]] const ClimberRig* Climber() const { return m_climber ? &*m_climber : nullptr; }
    /// Where a climb has the body, in the world, over whatever its layers play: as much as its weight, 0 for none.
    void SetClimb(const ClimbPose& climb) { m_climb = climb; }
    [[nodiscard]] bool Climbs() const { return m_climber.has_value() && m_climb.weight > 0.0f; }
    /// Whether an arm of it goes to a place in the world (SetIkTarget).
    [[nodiscard]] bool Reaches() const;
    /// Tells the feet, and what weighs, where the model is as it is about to be posed. Before Advance.
    void Follow(const glm::mat4& modelToWorld, float delta);

    /// Starts from a pose, one transform per node in the order of the rest pose, and goes to what its layers play over
    /// seconds: a body that lay as the physics left it gets up (ADR-0221).
    void LeavePose(std::vector<math::Transform> pose, float seconds);
    /// Nodes the game turns over what the clips and the feet do, until it is told others, and nodes it poses
    /// (ADR-0243): a back that turns to where she looks while her hips go elsewhere, fingers that hold as another
    /// model's do. Those nearest the root first. IK comes after them, and a body that climbs is not turned.
    void SetAdded(std::vector<AddedTurn> added) { m_added = std::move(added); }
    void SetPosed(std::vector<PosedNode> posed) { m_posed = std::move(posed); }
    /// Nodes the physics turns, over all the rest, from the next Apply until it is told others: those nearest the root
    /// first.
    void SetTurned(std::vector<TurnedNode> turned) { m_turned = std::move(turned); }
    /// The pose last applied before the physics turned it, in the model's space: what its body tries to hold.
    [[nodiscard]] std::span<const glm::mat4> HeldModelPose() const {
        return m_held.empty() ? std::span<const glm::mat4>(m_model) : std::span<const glm::mat4>(m_held);
    }

    [[nodiscard]] const ClipSet& Clips() const { return *m_clips; }
    [[nodiscard]] const std::shared_ptr<const ClipSet>& ClipsShared() const { return m_clips; }
    /// The entity of each node of the model, in the order of the rest pose.
    [[nodiscard]] const std::vector<ecs::Entity>& Targets() const { return m_targets; }
    /// The base layer's clip; null before the first Play, and while it plays a blend space.
    [[nodiscard]] const Clip* Current() const;
    /// Seconds into the base layer's clip.
    [[nodiscard]] float Time() const { return m_layers.front().current.time; }
    /// Whether the base layer's clip, if it does not loop, has reached its end. Its last pose stays.
    [[nodiscard]] bool Finished() const;
    /// The pose last applied, in the model's space, one matrix per node.
    [[nodiscard]] std::span<const glm::mat4> ModelPose() const { return m_model; }
    /// The pose last applied before IK and look-at bent it, in the model's space: where the clips put the feet, from
    /// which the game finds the ground under them without chasing its own IK.
    [[nodiscard]] std::span<const glm::mat4> AnimatedModelPose() const {
        return m_animated.empty() ? std::span<const glm::mat4>(m_model) : std::span<const glm::mat4>(m_animated);
    }

    /// Moves time forward, in seconds: the root's motion and the events passed are kept for the game.
    void Advance(float delta);
    /// Writes the pose into the targets the layers, IK and look-at move. Targets that are gone are skipped.
    /// modelToWorld places the model's space, for the targets of IK and look-at.
    void Apply(ecs::World& world, const glm::mat4& modelToWorld = glm::mat4(1.0f), const GroundProbe& probe = {});
    /// How far floors have carried its body, in the world, since any one time, as it is drawn now: its feet stay where
    /// they stand on a floor that moves, and it does not walk for being carried (ADR-0217).
    void SetCarried(const glm::vec3& carried);
    /// Whether its feet are set on the ground (ADR-0215): not while it falls, leaps or lies.
    void SetGrounded(bool grounded);

private:
    /// What a layer plays: a clip, or a blend space whose time is a phase from 0 to 1.
    struct Track {
        std::optional<std::size_t> clip;
        std::shared_ptr<const BlendSpace> space;
        float time = 0.0f;
        float speed = 1.0f;
        bool loop = true;
        [[nodiscard]] bool Playing() const { return clip.has_value() || space != nullptr; }
    };
    struct Layer {
        Track current;
        Track previous;
        float fade = 0.0f;
        float fadeElapsed = 0.0f;
        glm::vec2 parameter{0.0f};
        /// One weight per node, or empty for all at 1.
        std::vector<float> mask;
        bool additive = false;
        float weight = 1.0f;
        float targetWeight = 1.0f;
        float weightRate = 0.0f;
        /// How many times faster than asked it plays, for a body whose pace is uneven (ADR-0235).
        float uneven = 1.0f;
    };
    struct TwoBone {
        std::uint32_t root = 0;
        std::uint32_t middle = 0;
        std::uint32_t end = 0;
        glm::vec3 target{0.0f};
        glm::vec3 pole{0.0f};
        float weight = 0.0f;
        float rootGoes = 0.0f;
        std::optional<glm::vec3> rootAt;
    };

    bool Start(Layer& layer, Track next, float fade, bool restart);
    /// What the game turns and poses itself (SetAdded, SetPosed).
    void PoseAsTold();
    /// Seconds a track's cycle lasts: its clip's, or its space's weighted at the layer's parameter.
    [[nodiscard]] float Duration(const Track& track, glm::vec2 parameter) const;
    /// Moves a track's time; returns whether it wrapped.
    bool AdvanceTrack(Track& track, glm::vec2 parameter, float delta) const;
    /// Samples a track over the rest pose, marking the nodes it moves.
    void SampleTrack(const Track& track, glm::vec2 parameter, std::span<math::Transform> pose,
                     std::vector<std::uint8_t>& moved);
    /// What the track's clips move the root by from one time to another, in the root's parent space.
    [[nodiscard]] glm::vec3 RootTravel(const Track& track, glm::vec2 parameter, float from, float to,
                                       bool wrapped) const;
    void PassEvents(const Track& track, glm::vec2 parameter, float from, float to, bool wrapped);
    [[nodiscard]] std::optional<std::uint32_t> NodeNamed(std::string_view name) const;

    std::shared_ptr<const ClipSet> m_clips;
    std::vector<ecs::Entity> m_targets;
    std::vector<Layer> m_layers;
    /// Each node's parent, from the clip set, or kNoParent for all when it has none.
    std::vector<std::int32_t> m_parents;
    std::optional<std::uint32_t> m_rootNode;
    glm::vec3 m_rootTravel{0.0f};
    std::vector<std::vector<ClipEvent>> m_events;
    std::vector<std::string> m_passed;
    std::vector<TwoBone> m_chains;
    std::optional<Footwork> m_footwork;
    std::optional<ClimberRig> m_climber;
    std::optional<Liveliness> m_liveliness;
    ClimbPose m_climb;
    std::vector<LookJoint> m_lookChain;
    glm::vec3 m_lookForward{0.0f, 0.0f, 1.0f};
    float m_lookMaxAngle = 1.0f;
    glm::vec3 m_lookTarget{0.0f};
    float m_lookWeight = 0.0f;
    std::vector<math::Transform> m_left;
    float m_leaves = 0.0f;
    float m_leaving = 0.0f;
    std::vector<TurnedNode> m_turned;
    std::vector<AddedTurn> m_added;
    std::vector<PosedNode> m_posed;
    // Reused from frame to frame.
    std::vector<math::Transform> m_pose;
    std::vector<math::Transform> m_layerPose;
    std::vector<math::Transform> m_fadingPose;
    std::vector<math::Transform> m_scratch;
    std::vector<math::Transform> m_reference;
    std::vector<std::uint8_t> m_moved;
    std::vector<std::uint8_t> m_layerMoved;
    std::vector<std::uint8_t> m_fadingMoved;
    std::vector<float> m_layerMask;
    std::vector<glm::mat4> m_model;
    std::vector<glm::mat4> m_animated;
    std::vector<glm::mat4> m_held;
};

/// Advances every Animator and applies its pose. Run it before the world transforms are computed.
/// The probe finds the ground for the feet of those with SetFootwork.
void UpdateAnimators(ecs::World& world, float delta, const GroundProbe& probe = {});

} // namespace daidalos::animation

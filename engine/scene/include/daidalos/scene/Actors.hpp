// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/animation/Animation.hpp>
#include <daidalos/animation/Face.hpp>
#include <daidalos/core/Error.hpp>
#include <daidalos/ecs/Entity.hpp>
#include <daidalos/math/Transform.hpp>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace daidalos::ecs {
class World;
}
namespace daidalos::physics {
class PhysicsWorld;
}

// Characters that act in a scene (ADR-0246): a sequence's cues have them walk, turn, look, speak and take things, and
// the game has them back where the scene left them.
namespace daidalos::scene {

/// How the models of a folder act, from its actor.json file: the clips it stands and walks in, its face, and its bones
/// where they are not named as those of the engine's other people ("hand_l", "spine_01"...).
struct ActorRig {
    std::string stand = "idle";
    std::string walk = "walk";
    /// For a faster pace; empty, the walk does for every pace.
    std::string hurry;
    /// Its .face.json file, in the same folder; empty for none.
    std::string face;
    /// The model's names of the bones that it names otherwise.
    std::map<std::string, std::string, std::less<>> bones;
    [[nodiscard]] std::string Bone(std::string_view name) const;
};

/// Parses an actor's file. Errors name the file and the key.
[[nodiscard]] core::Result<ActorRig> ParseActor(std::string_view json, std::string_view name);

/// ECS component: a character of the game that scenes may have, by a name of its own or by its entity's in the level.
struct Role {
    std::string name;
    /// The model that stands in for it while a scene shows it, under the asset root: more detailed than the one the
    /// game draws. Empty: the scene has the character's own.
    std::string model;
    /// The player's: nobody plays while a scene has it.
    bool played = false;
    /// Where it stands, for the one that stands in for it: its feet, and the way it faces.
    std::function<math::Transform()> place;
    /// The scene takes it: the game moves it no more.
    std::function<void()> taken;
    /// Where the scene has it now, every frame.
    std::function<void(const math::Transform& feet)> moved;
    /// The scene is done with it, and leaves it there.
    std::function<void(const math::Transform& feet)> given;
};

/// What an actor turns to, looks at: an entity, its head if it acts too, or a point of the world.
struct Aim {
    ecs::Entity entity;
    glm::vec3 point{0.0f};
};

/// What actors stand on and where they can walk.
struct Around {
    /// The corners of a way from one point to another; empty for none. Without it, straight there.
    std::function<std::vector<glm::vec3>(const glm::vec3& from, const glm::vec3& to)> way;
    animation::GroundProbe ground;
    /// What holds the loose things they take; null without any.
    physics::PhysicsWorld* physics = nullptr;
};

/// A way from corner to corner, its corners rounded as a walker takes them, never further from it than `cut`.
[[nodiscard]] std::vector<glm::vec3> RoundCorners(std::span<const glm::vec3> corners, float cut = 0.5f);

/// ECS component on the entity that places a model: it acts. UpdateActors moves the entity, and tells the model's
/// Animator and Face what to do.
class Actor {
public:
    enum class Hand : std::uint8_t { Left, Right };
    struct Playing {
        std::string clip;
        float blend = 0.3f;
        float speed = 1.0f;
        /// From the waist up, over what the legs do.
        bool upper = false;
        bool loop = false;
        /// Stays at the clip's end, until something else is played.
        bool hold = false;
    };

    /// The model of an entity, with an Animator, given what it lacks to act. Nothing when its clips or its bones are
    /// not those of its rig.
    [[nodiscard]] static std::optional<Actor> Make(ecs::World& world, ecs::Entity entity, ecs::Entity model,
                                                   const ActorRig& rig, std::uint32_t seed = 1);

    [[nodiscard]] ecs::Entity Model() const { return m_model; }

    /// Plays a clip, then stands again; an empty one ends what is played. False for a clip it has not.
    bool Play(const ecs::World& world, const Playing& playing);
    /// Goes to a place, at so many meters a second (0: its walk's own), around what is in the way.
    void WalkTo(const glm::vec3& place, float pace = 0.0f);
    /// Turns to something, now or once it has arrived.
    void TurnTo(const Aim& aim) { m_turning = aim; }
    /// Looks at something, with its eyes, then its head, then its chest; at nothing in particular.
    void LookAt(const std::optional<Aim>& aim) { m_looking = aim; }
    /// Says something for so many seconds, with an expression of its own, or its face's.
    void Say(std::shared_ptr<const animation::LipTrack> lips, float seconds, std::string expression = {});
    void Hush();
    /// An expression, in about so many seconds; empty for its face at rest.
    void Wear(std::string expression, float amount = 1.0f, float seconds = 0.35f);
    /// Reaches for a thing, and has it in its hand after so many seconds.
    void Take(Hand hand, ecs::Entity thing, float seconds = 0.5f);
    /// Puts what it holds at a place, and has let it go after so many seconds.
    void Put(Hand hand, const glm::vec3& place, float seconds = 0.5f);

    /// Whether it still does something that ends by itself.
    [[nodiscard]] bool Busy() const;
    [[nodiscard]] bool Walks() const { return !m_way.empty() || m_goes.has_value(); }
    [[nodiscard]] bool Speaks() const { return m_speaks > 0.0f; }
    [[nodiscard]] ecs::Entity Holds(Hand hand) const;

    /// Where its feet are, and the way it faces: a turn about up from -Z.
    [[nodiscard]] math::Transform Feet() const;
    [[nodiscard]] glm::vec3 Head() const { return m_head; }
    /// Puts it somewhere else at once.
    void PutAt(ecs::World& world, const math::Transform& feet);

    /// Time goes by, before the animators are updated.
    void Update(ecs::World& world, float delta, const Around& around);
    /// What it holds goes with its hands, after the animators.
    void CarryThings(ecs::World& world, const Around& around);
    /// All it still does is done at once, as in a scene that is skipped: it is where it was going, and the thing that
    /// it was putting down is down.
    void Finish(ecs::World& world, const Around& around);

private:
    struct Arm {
        enum class Does : std::uint8_t { Nothing, Reaches, Has, Puts };
        Does does = Does::Nothing;
        ecs::Entity thing;
        float time = 0.0f;
        float seconds = 0.5f;
        /// How much of the arm goes where the thing is, and how far the fingers are closed.
        float weight = 0.0f;
        float closed = 0.0f;
        glm::vec3 place{0.0f};
        /// The thing in the hand's space, and how it stood before it was taken, against the way the actor faced.
        math::Transform held;
        glm::quat stood{1.0f, 0.0f, 0.0f, 0.0f};
        glm::vec3 reached{0.0f};

        std::size_t chain = 0;
        std::uint32_t elbow = 0;
        std::uint32_t hand = 0;
        /// The thumb's nodes first, then each finger's, from the palm.
        std::array<std::array<std::uint32_t, 3>, 5> fingers{};
    };

    void Place(ecs::World& world) const;
    void Go(const ecs::World& world, float delta, const Around& around);
    void Turn(const ecs::World& world, float delta);
    void Move(ecs::World& world, animation::Animator& animator, float delta, const Around& around);
    void Gaze(const ecs::World& world, animation::Animator& animator, animation::Face* face, float delta);
    void Reach(ecs::World& world, animation::Animator& animator, float delta);
    void LetGo(ecs::World& world, Arm& arm, const Around& around);
    [[nodiscard]] glm::mat4 ModelToWorld(const ecs::World& world) const;
    [[nodiscard]] std::optional<glm::vec3> PointOf(const ecs::World& world, const Aim& aim) const;

    ecs::Entity m_entity;
    ecs::Entity m_model;
    ActorRig m_rig;

    glm::vec3 m_feet{0.0f};
    float m_yaw = 0.0f;
    /// The entity's own turn and the model's, once the way it faces is taken out.
    glm::quat m_upright{1.0f, 0.0f, 0.0f, 0.0f};
    /// The way the model faces in its own space, and its head in the head's.
    glm::vec3 m_forward{0.0f, 0.0f, -1.0f};
    glm::vec3 m_headForward{0.0f, 0.0f, -1.0f};

    std::optional<glm::vec3> m_goes;
    std::vector<glm::vec3> m_way;
    std::vector<float> m_lengths;
    float m_along = 0.0f;
    float m_pace = 0.0f;
    float m_speed = 0.0f;
    float m_hurries = 0.0f;
    std::optional<Aim> m_turning;
    float m_turnRate = 0.0f;

    std::optional<Playing> m_plays;
    float m_playsFor = 0.0f;
    std::optional<Playing> m_playsUpper;
    float m_upperFor = 0.0f;
    /// Played from its start, even by who plays it already.
    bool m_starts = false;
    bool m_upperStarts = false;
    std::size_t m_upper = 0;

    std::optional<Aim> m_looking;
    float m_looks = 0.0f;
    /// Where its head is turned, to its left and up, and how fast that changes.
    glm::vec2 m_headAt{0.0f};
    glm::vec2 m_headRate{0.0f};
    glm::vec3 m_head{0.0f};
    std::uint32_t m_headNode = 0;

    std::shared_ptr<const animation::LipTrack> m_lips;
    float m_speaks = 0.0f;
    std::string m_expression;
    std::string m_saidWith;
    float m_wears = 1.0f;
    float m_wearsIn = 0.35f;
    bool m_faceChanges = true;

    std::array<Arm, 2> m_arms;
};

/// Every actor acts, before the animators are updated; then what they hold goes with their hands.
void UpdateActors(ecs::World& world, float delta, const Around& around);
void CarryThings(ecs::World& world, const Around& around);

} // namespace daidalos::scene

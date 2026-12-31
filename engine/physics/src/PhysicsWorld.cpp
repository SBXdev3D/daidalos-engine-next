// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/core/Assert.hpp>
#include <daidalos/core/Profile.hpp>
#include <daidalos/core/SlotPool.hpp>
#include <daidalos/logging/Log.hpp>
#include <daidalos/physics/PhysicsWorld.hpp>

// clang-format off
// Jolt.h must come first.
#include <Jolt/Jolt.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyFilter.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/ShapeCast.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Constraints/DistanceConstraint.h>
#include <Jolt/Physics/Constraints/FixedConstraint.h>
#include <Jolt/Physics/Constraints/HingeConstraint.h>
#include <Jolt/Physics/Constraints/PointConstraint.h>
#include <Jolt/Physics/Constraints/SliderConstraint.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Constraints/SwingTwistConstraint.h>
#include <Jolt/Physics/Ragdoll/Ragdoll.h>
#include <Jolt/Skeleton/Skeleton.h>
#include <Jolt/RegisterTypes.h>
// clang-format on

#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <format>
#include <mutex>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

namespace daidalos::physics {

namespace {

constexpr const char* kModule = "physics";

constexpr std::uint32_t kMaxBodies = 4096;
// A heap of a thousand small loose objects touches in about four thousand places, and a contact past these is
// dropped: what rests on the floor under them falls through it (ADR-0129).
constexpr std::uint32_t kMaxBodyPairs = 16384;
constexpr std::uint32_t kMaxContacts = 16384;
constexpr std::size_t kTempMemory = 32 * 1024 * 1024;

// What never moves does not collide with itself. The bodies inside characters collide with nothing:
// characters push each other through their own test, and the bodies are only there for rays.
constexpr JPH::ObjectLayer kStaticLayer = 0;
constexpr JPH::ObjectLayer kMovingLayer = 1;
constexpr JPH::ObjectLayer kCharacterLayer = 2;
/// Bodies inside another body, which only meet each other (ADR-0221).
constexpr JPH::ObjectLayer kApartLayer = 3;
constexpr JPH::BroadPhaseLayer kStaticBroadPhase{0};
constexpr JPH::BroadPhaseLayer kMovingBroadPhase{1};

class BroadPhaseLayers final : public JPH::BroadPhaseLayerInterface {
public:
    [[nodiscard]] JPH::uint GetNumBroadPhaseLayers() const override { return 2; }
    [[nodiscard]] JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer layer) const override {
        return layer == kStaticLayer ? kStaticBroadPhase : kMovingBroadPhase;
    }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
    [[nodiscard]] const char* GetBroadPhaseLayerName(JPH::BroadPhaseLayer layer) const override {
        return layer == kStaticBroadPhase ? "static" : "moving";
    }
#endif
};

class ObjectVsBroadPhase final : public JPH::ObjectVsBroadPhaseLayerFilter {
public:
    [[nodiscard]] bool ShouldCollide(JPH::ObjectLayer object, JPH::BroadPhaseLayer broadPhase) const override {
        return object == kMovingLayer || broadPhase == kMovingBroadPhase;
    }
};

class ObjectPairs final : public JPH::ObjectLayerPairFilter {
public:
    [[nodiscard]] bool ShouldCollide(JPH::ObjectLayer first, JPH::ObjectLayer second) const override {
        if (first == kCharacterLayer || second == kCharacterLayer) {
            return false;
        }
        if (first == kApartLayer || second == kApartLayer) {
            return first == second;
        }
        return first == kMovingLayer || second == kMovingLayer;
    }
};

/// What a query of the world meets: everything but the bodies inside others (ADR-0221).
class NotApart final : public JPH::ObjectLayerFilter {
public:
    [[nodiscard]] bool ShouldCollide(JPH::ObjectLayer layer) const override { return layer != kApartLayer; }
};

void Trace(const char* format, ...) {
    char message[512];
    va_list arguments;
    va_start(arguments, format);
    std::vsnprintf(message, sizeof(message), format, arguments);
    va_end(arguments);
    DAI_LOG_DEBUG(kModule, "{}", message);
}

#ifdef JPH_ENABLE_ASSERTS
bool JoltAssert(const char* expression, const char* message, const char* file, JPH::uint line) {
    DAI_LOG_ERROR(kModule, "Jolt assertion {} at {}:{}: {}", expression, file, line, message ? message : "");
    return true; // Breaks into the debugger.
}
#endif

// Jolt keeps process-wide state, shared by all worlds.
int g_worlds = 0;

void AcquireJolt() {
    if (g_worlds++ > 0) {
        return;
    }
    JPH::RegisterDefaultAllocator();
    JPH::Trace = Trace;
    JPH_IF_ENABLE_ASSERTS(JPH::AssertFailed = JoltAssert;)
    JPH::Factory::sInstance = new JPH::Factory();
    JPH::RegisterTypes();
}

void ReleaseJolt() {
    if (--g_worlds > 0) {
        return;
    }
    JPH::UnregisterTypes();
    delete JPH::Factory::sInstance;
    JPH::Factory::sInstance = nullptr;
}

JPH::Vec3 ToJolt(const glm::vec3& value) {
    return JPH::Vec3(value.x, value.y, value.z);
}

JPH::Quat ToJolt(const glm::quat& value) {
    return JPH::Quat(value.x, value.y, value.z, value.w);
}

glm::vec3 ToGlm(JPH::Vec3Arg value) {
    return {value.GetX(), value.GetY(), value.GetZ()};
}

// A hull keeps the points that stick out furthest along these many directions, spread over the sphere, so that a
// model of thousands of vertices makes a hull Jolt builds quickly.
constexpr std::size_t kHullDirections = 64;

std::vector<glm::vec3> HullPoints(std::span<const glm::vec3> points) {
    if (points.size() <= kHullDirections) {
        return {points.begin(), points.end()};
    }
    std::vector<std::size_t> kept;
    kept.reserve(kHullDirections);
    const float golden = 3.14159265f * (3.0f - std::sqrt(5.0f));
    for (std::size_t index = 0; index < kHullDirections; ++index) {
        const float y = 1.0f - 2.0f * (static_cast<float>(index) + 0.5f) / static_cast<float>(kHullDirections);
        const float across = std::sqrt(std::max(1.0f - y * y, 0.0f));
        const float angle = golden * static_cast<float>(index);
        const glm::vec3 direction(std::cos(angle) * across, y, std::sin(angle) * across);
        std::size_t best = 0;
        float furthest = glm::dot(points[0], direction);
        for (std::size_t point = 1; point < points.size(); ++point) {
            const float along = glm::dot(points[point], direction);
            if (along > furthest) {
                furthest = along;
                best = point;
            }
        }
        kept.push_back(best);
    }
    std::ranges::sort(kept);
    const auto duplicates = std::ranges::unique(kept);
    kept.erase(duplicates.begin(), duplicates.end());
    std::vector<glm::vec3> hull;
    hull.reserve(kept.size());
    for (const std::size_t index : kept) {
        hull.push_back(points[index]);
    }
    return hull;
}

core::Result<JPH::RefConst<JPH::Shape>> MakeShape(const BodyShape& desc) {
    const glm::vec3 size = glm::max(desc.size, glm::vec3(0.02f));
    JPH::RefConst<JPH::Shape> shape;
    switch (desc.kind) {
    case ShapeKind::Box: {
        const glm::vec3 half = size * 0.5f;
        shape = new JPH::BoxShape(ToJolt(half), std::min({JPH::cDefaultConvexRadius, half.x, half.y, half.z}));
        break;
    }
    case ShapeKind::Sphere:
        shape = new JPH::SphereShape(std::min({size.x, size.y, size.z}) * 0.5f);
        break;
    case ShapeKind::Cylinder: {
        const float radius = std::min(size.x, size.z) * 0.5f;
        const float halfHeight = size.y * 0.5f;
        shape = new JPH::CylinderShape(halfHeight, radius, std::min({JPH::cDefaultConvexRadius, radius, halfHeight}));
        break;
    }
    case ShapeKind::Capsule: {
        const float radius = std::min({size.x, size.y, size.z}) * 0.5f;
        shape = new JPH::CapsuleShape(std::max(size.y * 0.5f - radius, 0.005f), radius);
        break;
    }
    case ShapeKind::Hull: {
        JPH::Array<JPH::Vec3> points;
        for (const glm::vec3& point : HullPoints(desc.points)) {
            points.push_back(ToJolt(point));
        }
        const JPH::ShapeSettings::ShapeResult hull = JPH::ConvexHullShapeSettings(points).Create();
        if (hull.HasError()) {
            return tl::unexpected(core::Error{core::ErrorCode::InvalidArgument, kModule,
                                              std::format("Hull cannot collide: {}", hull.GetError().c_str())});
        }
        // Its points are already where they are in the body's frame.
        return JPH::RefConst<JPH::Shape>(hull.Get());
    }
    }
    if (desc.center == glm::vec3(0.0f)) {
        return shape;
    }
    const JPH::ShapeSettings::ShapeResult moved =
        JPH::RotatedTranslatedShapeSettings(ToJolt(desc.center), JPH::Quat::sIdentity(), shape).Create();
    if (moved.HasError()) {
        return tl::unexpected(core::Error{core::ErrorCode::InvalidArgument, kModule,
                                          std::format("Shape cannot collide: {}", moved.GetError().c_str())});
    }
    return JPH::RefConst<JPH::Shape>(moved.Get());
}

// Solver steps of islands that have joints (ADR-0126), against Jolt's default 10 and 2.
constexpr JPH::uint kJointVelocitySteps = 30;
constexpr JPH::uint kJointPositionSteps = 10;

// Below this, a touch that goes on is not worth reporting: neither body is moving.
constexpr float kRestingSpeed = 0.05f;

/// Keeps a joint's dynamic bodies from sleeping, or lets them sleep again.
void KeepAwake(JPH::PhysicsSystem& system, BodyId first, BodyId second, bool awake) {
    for (const BodyId body : {first, second}) {
        if (!body.IsValid()) {
            continue;
        }
        const JPH::BodyLockWrite lock(system.GetBodyLockInterface(), JPH::BodyID(body.value));
        if (lock.Succeeded() && lock.GetBody().IsDynamic()) {
            lock.GetBody().SetAllowSleeping(!awake);
        }
    }
    if (awake) {
        system.GetBodyInterface().ActivateBody(JPH::BodyID(first.value));
    }
}

/// Collects what touched during a step. Jolt may call it from its jobs, so it locks, although the world steps on
/// one thread today.
class ContactCollector final : public JPH::ContactListener {
public:
    /// Bodies held together by a joint pass through each other (ADR-0126): links of a chain overlap where they
    /// meet, a door its frame.
    JPH::ValidateResult OnContactValidate(const JPH::Body& first, const JPH::Body& second, JPH::RVec3Arg /*offset*/,
                                          const JPH::CollideShapeResult& /*result*/) override {
        // A ragdoll's parts have a group filter, which Jolt has already asked: only neighbouring parts pass
        // through each other (ADR-0130).
        const JPH::CollisionGroup::GroupID group = first.GetCollisionGroup().GetGroupID();
        // One inside a body meets its own parts, not those inside the next body (ADR-0221).
        if (first.GetObjectLayer() == kApartLayer && group != second.GetCollisionGroup().GetGroupID()) {
            return JPH::ValidateResult::RejectAllContactsForThisBodyPair;
        }
        const bool grouped = group != JPH::CollisionGroup::cInvalidGroup &&
                             group == second.GetCollisionGroup().GetGroupID() &&
                             first.GetCollisionGroup().GetGroupFilter() == nullptr &&
                             second.GetCollisionGroup().GetGroupFilter() == nullptr;
        return grouped || m_jointed.contains(Pair(first.GetID(), second.GetID()))
                   ? JPH::ValidateResult::RejectAllContactsForThisBodyPair
                   : JPH::ValidateResult::AcceptAllContactsForThisBodyPair;
    }

    /// A conveyor's surface velocity, or none to stop it (ADR-0127).
    void SetSurfaceVelocity(JPH::BodyID body, const glm::vec3& velocity) {
        if (velocity == glm::vec3(0.0f)) {
            m_surfaces.erase(body.GetIndexAndSequenceNumber());
        } else {
            m_surfaces[body.GetIndexAndSequenceNumber()] = ToJolt(velocity);
        }
    }

    /// Bodies held by more joints than one stay apart until the last goes.
    void Join(JPH::BodyID first, JPH::BodyID second) { ++m_jointed[Pair(first, second)]; }
    void Part(JPH::BodyID first, JPH::BodyID second) {
        const auto found = m_jointed.find(Pair(first, second));
        if (found != m_jointed.end() && --found->second == 0) {
            m_jointed.erase(found);
        }
    }

    void OnContactAdded(const JPH::Body& first, const JPH::Body& second, const JPH::ContactManifold& manifold,
                        JPH::ContactSettings& settings) override {
        Carry(first, second, settings);
        Add(first, second, manifold, true);
    }

    void OnContactPersisted(const JPH::Body& first, const JPH::Body& second, const JPH::ContactManifold& manifold,
                            JPH::ContactSettings& settings) override {
        Carry(first, second, settings);
        const auto moving = [](const JPH::Body& body) {
            return body.IsDynamic() && body.GetLinearVelocity().LengthSq() > kRestingSpeed * kRestingSpeed;
        };
        if (moving(first) || moving(second)) {
            Add(first, second, manifold, false);
        }
    }

    void Clear() {
        const std::scoped_lock lock(m_mutex);
        m_contacts.clear();
    }

    [[nodiscard]] std::span<const Contact> Contacts() const { return m_contacts; }

private:
    void Add(const JPH::Body& first, const JPH::Body& second, const JPH::ContactManifold& manifold, bool fresh) {
        // What is inside a body makes no sound.
        if (manifold.mRelativeContactPointsOn1.empty() || first.GetObjectLayer() == kApartLayer) {
            return;
        }
        // The middle of the points where they touch.
        JPH::Vec3 sum = JPH::Vec3::sZero();
        for (JPH::uint index = 0; index < manifold.mRelativeContactPointsOn1.size(); ++index) {
            sum += JPH::Vec3(manifold.GetWorldSpaceContactPointOn1(index));
        }
        const JPH::RVec3 point(sum / static_cast<float>(manifold.mRelativeContactPointsOn1.size()));
        // Jolt's normal points from the first body to the second.
        const JPH::Vec3 normal = manifold.mWorldSpaceNormal;
        const JPH::Vec3 relative = first.GetPointVelocity(point) - second.GetPointVelocity(point);
        const float along = relative.Dot(normal);
        Contact contact;
        contact.first = BodyId{first.GetID().GetIndexAndSequenceNumber()};
        contact.second = BodyId{second.GetID().GetIndexAndSequenceNumber()};
        contact.point = ToGlm(JPH::Vec3(point));
        contact.normal = -ToGlm(normal);
        contact.approach = fresh ? std::max(along, 0.0f) : 0.0f;
        contact.slide = (relative - normal * along).Length();
        contact.fresh = fresh;
        const std::scoped_lock lock(m_mutex);
        m_contacts.push_back(contact);
    }

    /// What lies on a conveyor moves with its surface: Jolt takes the second body's surface velocity relative to
    /// the first's.
    void Carry(const JPH::Body& first, const JPH::Body& second, JPH::ContactSettings& settings) const {
        if (m_surfaces.empty()) {
            return;
        }
        const auto velocity = [this](const JPH::Body& body) {
            const auto found = m_surfaces.find(body.GetID().GetIndexAndSequenceNumber());
            return found == m_surfaces.end() ? JPH::Vec3::sZero() : found->second;
        };
        settings.mRelativeLinearSurfaceVelocity = velocity(second) - velocity(first);
    }

    [[nodiscard]] static std::uint64_t Pair(JPH::BodyID first, JPH::BodyID second) {
        const std::uint32_t low = std::min(first.GetIndexAndSequenceNumber(), second.GetIndexAndSequenceNumber());
        const std::uint32_t high = std::max(first.GetIndexAndSequenceNumber(), second.GetIndexAndSequenceNumber());
        return (static_cast<std::uint64_t>(high) << 32U) | low;
    }

    std::mutex m_mutex;
    std::vector<Contact> m_contacts;
    // Read by Jolt during Update, changed only between steps.
    std::unordered_map<std::uint64_t, int> m_jointed;
    std::unordered_map<std::uint32_t, JPH::Vec3> m_surfaces;
};

/// How much something must come at another to push it, as the cosine between its way and theirs.
constexpr float kPushes = 0.5f;
/// How far a character is kept from what it touches, and a little more; and what a body at rest may sink.
constexpr float kCharacterGap = 0.025f;
constexpr float kBodyGap = 0.002f;

/// What can be pushed: loose objects, and the bodies that follow characters. Jolt does not test triangles against
/// triangles, so the level must not be asked about a lift's.
class GivesWay final : public JPH::BodyFilter {
public:
    explicit GivesWay(const JPH::BodyFilter& others) : m_others(&others) {}
    [[nodiscard]] bool ShouldCollide(const JPH::BodyID& body) const override { return m_others->ShouldCollide(body); }
    [[nodiscard]] bool ShouldCollideLocked(const JPH::Body& body) const override {
        return body.IsDynamic() || body.GetObjectLayer() == kCharacterLayer;
    }

private:
    const JPH::BodyFilter* m_others;
};

/// A filter's bodies, less one.
class OthersThan final : public JPH::BodyFilter {
public:
    OthersThan(const JPH::BodyFilter& others, JPH::BodyID body) : m_others(&others), m_body(body) {}
    [[nodiscard]] bool ShouldCollide(const JPH::BodyID& body) const override {
        return body != m_body && m_others->ShouldCollide(body);
    }
    [[nodiscard]] bool ShouldCollideLocked(const JPH::Body& body) const override {
        return m_others->ShouldCollideLocked(body);
    }

private:
    const JPH::BodyFilter* m_others;
    JPH::BodyID m_body;
};

/// What is left of the velocity that carries someone through the air, once something in the way took some of theirs:
/// a wall what goes into it, a ceiling or a floor what goes up or down.
glm::vec3 LeftOfCarry(glm::vec3 carry, const glm::vec3& lost) {
    const glm::vec3 across(carry.x, 0.0f, carry.z);
    if (const float speed = glm::length(across); speed > 1e-4f) {
        const float taken = std::clamp(glm::dot(lost, across / speed), 0.0f, speed);
        carry -= across * (taken / speed);
    }
    carry.y -= std::copysign(std::clamp(std::copysign(1.0f, carry.y) * lost.y, 0.0f, std::abs(carry.y)), carry.y);
    return carry;
}

} // namespace

struct PhysicsWorld::State {
    /// Whether a step has said it dropped contacts: said once.
    bool overflowReported = false;

    struct Joint {
        JointHandle self;
        JointKind kind = JointKind::Point;
        BodyId first;
        BodyId second;
        JPH::Ref<JPH::TwoBodyConstraint> constraint;
        /// The anchors in their bodies' frames, or the second in the world's without a second body.
        glm::vec3 firstAnchor{0.0f};
        glm::vec3 secondAnchor{0.0f};
        float breakForce = 0.0f;
        /// What hangs and swings only so far (ADR-0223): the sine from straight down under which it may fall asleep.
        std::optional<float> restsWithin;
        float force = 0.0f;
        bool broken = false;
    };

    struct Ragdoll {
        JPH::Ref<JPH::Ragdoll> ragdoll;
        std::vector<BodyId> parts;
        std::vector<int> parents;
    };

    struct Character {
        CharacterConfig config;
        /// From the feet up, now: SetCharacterHeight changes it, and not the config's.
        float height = 0.0f;
        JPH::Ref<JPH::CharacterVirtual> controller;
        /// How fast the last move really went, less what carried it. Jolt only remembers the velocity it was asked for.
        glm::vec3 velocity{0.0f};
        /// The velocity of what it stands on, or stood on (ADR-0217).
        glm::vec3 carry{0.0f};
        /// Put somewhere else since its last move: what it stood on there is not under it.
        bool placed = false;
    };

    State() : temp(kTempMemory), jobs(JPH::cMaxPhysicsJobs) {
        system.Init(kMaxBodies, 0, kMaxBodyPairs, kMaxContacts, layers, objectVsBroadPhase, objectPairs);
        // Loose objects fall at the Earth's gravity (ADR-0073); characters are virtual, and the game applies its
        // own gravity to them.
        system.SetGravity(JPH::Vec3(0.0f, -9.81f, 0.0f));
        system.SetContactListener(&contacts);
    }

    [[nodiscard]] Character& Find(CharacterHandle character) { return characters.Get(character); }

    /// The velocity, over the next step, of the kinematic body it stands on, where it stands.
    [[nodiscard]] glm::vec3 GroundVelocity(JPH::CharacterVirtual& controller) const {
        const JPH::BodyID ground = controller.GetGroundBodyID();
        if (ground.IsInvalid() || !system.GetBodyInterface().IsAdded(ground) ||
            system.GetBodyInterface().GetMotionType(ground) != JPH::EMotionType::Kinematic) {
            return glm::vec3(0.0f);
        }
        controller.UpdateGroundVelocity();
        return ToGlm(controller.GetGroundVelocity());
    }

    [[nodiscard]] core::Result<BodyId> AddMesh(std::span<const glm::vec3> positions,
                                               std::span<const std::uint32_t> indices, const math::Transform& transform,
                                               const BodyMaterial& material, bool kinematic);

    /// Whether a body can go this far along a unit direction before the level or a kinematic body stops it, or another
    /// that cannot go on itself.
    [[nodiscard]] bool HasRoom(JPH::BodyID body, JPH::Vec3 direction, float distance, const JPH::BodyFilter& others,
                               int depth) const {
        const JPH::BodyInterface& bodies = system.GetBodyInterface();
        const JPH::RefConst<JPH::Shape> shape = bodies.GetShape(body);
        const JPH::RShapeCast cast(shape, JPH::Vec3::sOne(), bodies.GetCenterOfMassTransform(body),
                                   direction * distance);
        JPH::ShapeCastSettings settings;
        settings.mReturnDeepestPoint = true;
        const OthersThan filter(others, body);
        JPH::AllHitCollisionCollector<JPH::CastShapeCollector> hits;
        system.GetNarrowPhaseQuery().CastShape(cast, settings, JPH::RVec3::sZero(), hits, {}, NotApart(), filter);
        for (const JPH::ShapeCastResult& hit : hits.mHits) {
            // The floor it slides on and the wall beside it do not stop it.
            if (hit.mPenetrationAxis.NormalizedOr(JPH::Vec3::sZero()).Dot(direction) <= kPushes) {
                continue;
            }
            const bool gives = bodies.GetObjectLayer(hit.mBodyID2) == kCharacterLayer ||
                               bodies.GetMotionType(hit.mBodyID2) == JPH::EMotionType::Dynamic;
            // A pile is followed a few things deep, and then taken for a wall.
            if (!gives || depth >= 3 ||
                !HasRoom(hit.mBodyID2, direction, distance * (1.0f - hit.mFraction), filter, depth + 1)) {
                return false;
            }
        }
        return true;
    }

    /// Lets a character down with the floor that sinks under it, to where the floor will be after the step, unless
    /// something else is under its feet.
    void SinkWithGround(JPH::CharacterVirtual& controller, const glm::vec3& carry, float step) {
        const JPH::BodyID ground = controller.GetGroundBodyID();
        const JPH::Vec3 fall = ToJolt(carry * step);
        float sink = 0.0f;
        for (const JPH::CharacterContact& contact : controller.GetActiveContacts()) {
            const float up = contact.mSurfaceNormal.GetY();
            if (contact.mBodyB == ground && contact.mHadCollision && up > 0.1f) {
                sink = std::max(sink, (contact.mDistance - contact.mSurfaceNormal.Dot(fall)) / up);
            }
        }
        // Never further than the floor goes.
        sink = std::min(sink, -fall.GetY());
        if (sink <= 1e-5f) {
            return;
        }
        const float padding = controller.GetCharacterPadding();
        const JPH::Vec3 down(0.0f, -(sink + padding), 0.0f);
        const JPH::RShapeCast cast = JPH::RShapeCast::sFromWorldTransform(controller.GetShape(), JPH::Vec3::sOne(),
                                                                          controller.GetCenterOfMassTransform(), down);
        JPH::ClosestHitCollisionCollector<JPH::CastShapeCollector> hit;
        system.GetNarrowPhaseQuery().CastShape(
            cast, {}, JPH::RVec3::sZero(), hit, system.GetDefaultBroadPhaseLayerFilter(kMovingLayer),
            system.GetDefaultLayerFilter(kMovingLayer), JPH::IgnoreSingleBodyFilter(ground));
        if (hit.HadHit()) {
            sink = std::max((hit.mHit.mFraction * (sink + padding)) - padding, 0.0f);
        }
        controller.SetPosition(controller.GetPosition() - JPH::Vec3(0.0f, sink, 0.0f));
    }

    [[nodiscard]] static JPH::Ref<JPH::Shape> MakeCharacterShape(const CharacterConfig& config, float height) {
        // The origin of the shape is at the feet.
        const float halfCylinder = std::max(height * 0.5f - config.radius, 0.01f);
        JPH::RefConst<JPH::Shape> capsule = new JPH::CapsuleShape(halfCylinder, config.radius);
        return JPH::RotatedTranslatedShapeSettings(JPH::Vec3(0.0f, halfCylinder + config.radius, 0.0f),
                                                   JPH::Quat::sIdentity(), capsule)
            .Create()
            .Get();
    }

    BroadPhaseLayers layers;
    ObjectVsBroadPhase objectVsBroadPhase;
    ObjectPairs objectPairs;
    JPH::TempAllocatorImpl temp;
    JPH::JobSystemSingleThreaded jobs;
    JPH::PhysicsSystem system;
    JPH::CharacterVsCharacterCollisionSimple characterCollisions;
    core::SlotPool<Character, CharacterTag> characters;
    ContactCollector contacts;
    core::SlotPool<Joint, JointTag> joints;
    std::vector<JointBreak> breaks;
    core::SlotPool<Ragdoll, RagdollTag> ragdolls;
    // Each ragdoll's collision group, apart from the groups of level bodies, which hash their names (ADR-0128).
    std::uint32_t nextRagdollGroup = 0x80000000u;

    /// A point of the world in a body's frame, or as it is without a body.
    [[nodiscard]] glm::vec3 ToBody(BodyId body, const glm::vec3& point) const {
        if (!body.IsValid()) {
            return point;
        }
        const JPH::RMat44 world = system.GetBodyInterface().GetWorldTransform(JPH::BodyID(body.value));
        return ToGlm(JPH::Vec3(world.InversedRotationTranslation() * JPH::RVec3(ToJolt(point))));
    }

    [[nodiscard]] glm::vec3 ToWorld(BodyId body, const glm::vec3& point) const {
        if (!body.IsValid()) {
            return point;
        }
        const JPH::RMat44 world = system.GetBodyInterface().GetWorldTransform(JPH::BodyID(body.value));
        return ToGlm(JPH::Vec3(world * JPH::RVec3(ToJolt(point))));
    }

    void RemoveJoint(Joint& joint) {
        system.RemoveConstraint(joint.constraint);
        joint.constraint = nullptr;
    }
};

PhysicsWorld::PhysicsWorld() {
    AcquireJolt();
    m_state = std::make_unique<State>();
}

PhysicsWorld::~PhysicsWorld() {
    if (!m_state) {
        return;
    }
    m_state->characters = {}; // Before the bodies: each character has one.
    m_state->joints.ForEach([this](State::Joint& joint) { m_state->RemoveJoint(joint); });
    m_state->joints = {};
    // Before the other bodies: a ragdoll destroys its own.
    m_state->ragdolls.ForEach([](State::Ragdoll& ragdoll) { ragdoll.ragdoll->RemoveFromPhysicsSystem(); });
    m_state->ragdolls = {};
    JPH::BodyInterface& bodies = m_state->system.GetBodyInterface();
    JPH::BodyIDVector all;
    m_state->system.GetBodies(all);
    for (const JPH::BodyID id : all) {
        bodies.RemoveBody(id);
        bodies.DestroyBody(id);
    }
    m_state.reset();
    ReleaseJolt();
}

core::Result<BodyId> PhysicsWorld::AddStaticMesh(std::span<const glm::vec3> positions,
                                                 std::span<const std::uint32_t> indices,
                                                 const math::Transform& transform, const BodyMaterial& material) {
    return m_state->AddMesh(positions, indices, transform, material, false);
}

core::Result<BodyId> PhysicsWorld::AddKinematicMesh(std::span<const glm::vec3> positions,
                                                    std::span<const std::uint32_t> indices,
                                                    const math::Transform& transform, const BodyMaterial& material) {
    return m_state->AddMesh(positions, indices, transform, material, true);
}

core::Result<BodyId> PhysicsWorld::State::AddMesh(std::span<const glm::vec3> positions,
                                                  std::span<const std::uint32_t> indices,
                                                  const math::Transform& transform, const BodyMaterial& material,
                                                  bool kinematic) {
    DAI_PROFILE_SCOPE("physics::AddMesh");
    JPH::VertexList vertices;
    vertices.reserve(positions.size());
    for (const glm::vec3& position : positions) {
        vertices.push_back(JPH::Float3(position.x, position.y, position.z));
    }
    JPH::IndexedTriangleList triangles;
    triangles.reserve(indices.size() / 3);
    for (std::size_t index = 0; index + 2 < indices.size(); index += 3) {
        triangles.push_back(JPH::IndexedTriangle(indices[index], indices[index + 1], indices[index + 2]));
    }
    const JPH::MeshShapeSettings settings(std::move(vertices), std::move(triangles));
    const JPH::ShapeSettings::ShapeResult shape = settings.Create();
    if (shape.HasError()) {
        return tl::unexpected(core::Error{core::ErrorCode::InvalidArgument, kModule,
                                          std::format("Mesh cannot collide: {}", shape.GetError().c_str())});
    }
    JPH::BodyCreationSettings body(shape.Get(), JPH::RVec3(ToJolt(transform.translation)), ToJolt(transform.rotation),
                                   kinematic ? JPH::EMotionType::Kinematic : JPH::EMotionType::Static,
                                   kinematic ? kMovingLayer : kStaticLayer);
    body.mFriction = std::max(material.friction, 0.0f);
    body.mRestitution = std::clamp(material.restitution, 0.0f, 1.0f);
    if (kinematic) {
        // Triangles have no volume to weigh, and nothing asks what a body the game moves weighs.
        body.mAllowSleeping = false;
        body.mOverrideMassProperties = JPH::EOverrideMassProperties::MassAndInertiaProvided;
        body.mMassPropertiesOverride.mMass = 1.0f;
        body.mMassPropertiesOverride.mInertia = JPH::Mat44::sIdentity();
    }
    const JPH::BodyID id = system.GetBodyInterface().CreateAndAddBody(body, kinematic ? JPH::EActivation::Activate
                                                                                      : JPH::EActivation::DontActivate);
    if (id.IsInvalid()) {
        return tl::unexpected(core::Error{core::ErrorCode::InvalidArgument, kModule, "Too many bodies"});
    }
    return BodyId{id.GetIndexAndSequenceNumber()};
}

BodyId PhysicsWorld::Crushed(std::span<const KinematicMove> moves) const {
    DAI_PROFILE_SCOPE("physics::Crushed");
    const JPH::BodyInterface& bodies = m_state->system.GetBodyInterface();
    // The things that move are in no one's way: they go together.
    JPH::IgnoreMultipleBodiesFilter others;
    for (const KinematicMove& move : moves) {
        others.IgnoreBody(JPH::BodyID(move.body.value));
    }
    const GivesWay pushed(others);
    JPH::CollideShapeSettings settings;
    // Characters are kept this far from what they touch, and are pushed from there.
    settings.mMaxSeparationDistance = kCharacterGap;
    for (const KinematicMove& move : moves) {
        const JPH::BodyID id(move.body.value);
        const JPH::RefConst<JPH::Shape> shape = bodies.GetShape(id);
        const JPH::RMat44 from = bodies.GetWorldTransform(id);
        const JPH::RMat44 to =
            JPH::RMat44::sRotationTranslation(ToJolt(move.rotation), JPH::RVec3(ToJolt(move.position)));
        const JPH::RMat44 back = from * to.InversedRotationTranslation();
        JPH::AllHitCollisionCollector<JPH::CollideShapeCollector> hits;
        m_state->system.GetNarrowPhaseQuery().CollideShape(shape, JPH::Vec3::sOne(),
                                                           to.PreTranslated(shape->GetCenterOfMass()), settings,
                                                           JPH::RVec3::sZero(), hits, {}, NotApart(), pushed);
        for (const JPH::CollideShapeResult& hit : hits.mHits) {
            const bool character = bodies.GetObjectLayer(hit.mBodyID2) == kCharacterLayer;
            // Pushed only by what comes at it.
            const JPH::Vec3 way = hit.mContactPointOn1 - JPH::Vec3(back * JPH::RVec3(hit.mContactPointOn1));
            const JPH::Vec3 axis = hit.mPenetrationAxis.NormalizedOr(JPH::Vec3::sZero());
            if (way.Dot(axis) <= kPushes * way.Length()) {
                continue;
            }
            const float push = hit.mPenetrationDepth + (character ? kCharacterGap : kBodyGap);
            if (push > 0.0f && !m_state->HasRoom(hit.mBodyID2, axis, push, others, 0)) {
                return BodyId{hit.mBodyID2.GetIndexAndSequenceNumber()};
            }
        }
    }
    return {};
}

core::Result<BodyId> PhysicsWorld::AddKinematicBox(const glm::vec3& halfExtents, const glm::vec3& center,
                                                   const math::Transform& transform) {
    const float convexRadius = std::min({JPH::cDefaultConvexRadius, halfExtents.x, halfExtents.y, halfExtents.z});
    JPH::RefConst<JPH::Shape> box = new JPH::BoxShape(ToJolt(halfExtents), convexRadius);
    const JPH::ShapeSettings::ShapeResult shape =
        JPH::RotatedTranslatedShapeSettings(ToJolt(center), JPH::Quat::sIdentity(), box).Create();
    if (shape.HasError()) {
        return tl::unexpected(core::Error{core::ErrorCode::InvalidArgument, kModule,
                                          std::format("Box cannot collide: {}", shape.GetError().c_str())});
    }
    JPH::BodyCreationSettings body(shape.Get(), JPH::RVec3(ToJolt(transform.translation)), ToJolt(transform.rotation),
                                   JPH::EMotionType::Kinematic, kMovingLayer);
    body.mAllowSleeping = false;
    const JPH::BodyID id = m_state->system.GetBodyInterface().CreateAndAddBody(body, JPH::EActivation::Activate);
    if (id.IsInvalid()) {
        return tl::unexpected(core::Error{core::ErrorCode::InvalidArgument, kModule, "Too many bodies"});
    }
    return BodyId{id.GetIndexAndSequenceNumber()};
}

core::Result<BodyId> PhysicsWorld::AddDynamicBox(const glm::vec3& halfExtents, float mass,
                                                 const math::Transform& transform, const glm::vec3& center) {
    DynamicBodyDesc desc;
    desc.shape.size = halfExtents * 2.0f;
    desc.shape.center = center;
    desc.mass = mass;
    return AddDynamicBody(desc, transform);
}

core::Result<BodyId> PhysicsWorld::AddDynamicBody(const DynamicBodyDesc& desc, const math::Transform& transform) {
    DAI_TRY_ASSIGN(const JPH::RefConst<JPH::Shape> shape, MakeShape(desc.shape));
    // A held body waits as a kinematic one, which can become dynamic (ADR-0127).
    JPH::BodyCreationSettings body(shape, JPH::RVec3(ToJolt(transform.translation)), ToJolt(transform.rotation),
                                   desc.held ? JPH::EMotionType::Kinematic : JPH::EMotionType::Dynamic, kMovingLayer);
    body.mAllowDynamicOrKinematic = desc.held;
    body.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
    body.mMassPropertiesOverride.mMass = std::max(desc.mass, 0.01f);
    body.mFriction = std::max(desc.material.friction, 0.0f);
    body.mRestitution = std::clamp(desc.material.restitution, 0.0f, 1.0f);
    body.mLinearDamping = std::max(desc.material.linearDamping, 0.0f);
    body.mAngularDamping = std::max(desc.material.angularDamping, 0.0f);
    body.mMotionQuality = desc.fast ? JPH::EMotionQuality::LinearCast : JPH::EMotionQuality::Discrete;
    if (desc.group != 0) {
        // No group filter: ContactCollector::OnContactValidate keeps a group apart.
        body.mCollisionGroup.SetGroupID(desc.group);
    }
    const JPH::BodyID id = m_state->system.GetBodyInterface().CreateAndAddBody(body, JPH::EActivation::Activate);
    if (id.IsInvalid()) {
        return tl::unexpected(core::Error{core::ErrorCode::InvalidArgument, kModule, "Too many bodies"});
    }
    return BodyId{id.GetIndexAndSequenceNumber()};
}

glm::quat PhysicsWorld::BodyRotation(BodyId body) const {
    const JPH::Quat rotation = m_state->system.GetBodyInterface().GetRotation(JPH::BodyID(body.value));
    return glm::quat(rotation.GetW(), rotation.GetX(), rotation.GetY(), rotation.GetZ());
}

glm::vec3 PhysicsWorld::BodyVelocity(BodyId body) const {
    return ToGlm(m_state->system.GetBodyInterface().GetLinearVelocity(JPH::BodyID(body.value)));
}

glm::vec3 PhysicsWorld::BodyAngularVelocity(BodyId body) const {
    return ToGlm(m_state->system.GetBodyInterface().GetAngularVelocity(JPH::BodyID(body.value)));
}

void PhysicsWorld::SetBodyVelocity(BodyId body, const glm::vec3& linear, const glm::vec3& angular) {
    m_state->system.GetBodyInterface().SetLinearAndAngularVelocity(JPH::BodyID(body.value), ToJolt(linear),
                                                                   ToJolt(angular));
    m_state->system.GetBodyInterface().ActivateBody(JPH::BodyID(body.value));
}

void PhysicsWorld::SetBodyTransform(BodyId body, const glm::vec3& position, const glm::quat& rotation) {
    m_state->system.GetBodyInterface().SetPositionAndRotation(JPH::BodyID(body.value), JPH::RVec3(ToJolt(position)),
                                                              ToJolt(rotation), JPH::EActivation::Activate);
}

void PhysicsWorld::AddImpulse(BodyId body, const glm::vec3& impulse) {
    m_state->system.GetBodyInterface().AddImpulse(JPH::BodyID(body.value), ToJolt(impulse));
}

void PhysicsWorld::AddImpulseAt(BodyId body, const glm::vec3& impulse, const glm::vec3& point) {
    m_state->system.GetBodyInterface().AddImpulse(JPH::BodyID(body.value), ToJolt(impulse), JPH::RVec3(ToJolt(point)));
}

void PhysicsWorld::ReleaseBody(BodyId body) {
    JPH::BodyInterface& bodies = m_state->system.GetBodyInterface();
    const JPH::BodyID id(body.value);
    if (bodies.GetMotionType(id) == JPH::EMotionType::Kinematic) {
        bodies.SetMotionType(id, JPH::EMotionType::Dynamic, JPH::EActivation::Activate);
    }
}

std::pair<glm::vec3, glm::vec3> PhysicsWorld::BodyBounds(BodyId body) const {
    const JPH::AABox box =
        m_state->system.GetBodyInterface().GetTransformedShape(JPH::BodyID(body.value)).GetWorldSpaceBounds();
    return {ToGlm(box.mMin), ToGlm(box.mMax)};
}

bool PhysicsWorld::IsHeld(BodyId body) const {
    const JPH::BodyLockRead lock(m_state->system.GetBodyLockInterface(), JPH::BodyID(body.value));
    return lock.Succeeded() && lock.GetBody().IsKinematic() && lock.GetBody().CanBeKinematicOrDynamic();
}

void PhysicsWorld::SetSurfaceVelocity(BodyId body, const glm::vec3& velocity) {
    m_state->contacts.SetSurfaceVelocity(JPH::BodyID(body.value), velocity);
    // What lies on it asleep wakes up and goes.
    if (velocity != glm::vec3(0.0f)) {
        for (const BodyId lying : DynamicBodiesInSphere(BodyPosition(body), 50.0f)) {
            m_state->system.GetBodyInterface().ActivateBody(JPH::BodyID(lying.value));
        }
    }
}

bool PhysicsWorld::IsSleeping(BodyId body) const {
    const JPH::BodyInterface& bodies = m_state->system.GetBodyInterface();
    const JPH::BodyID id(body.value);
    return bodies.GetMotionType(id) == JPH::EMotionType::Dynamic && !bodies.IsActive(id);
}

std::vector<BodyId> PhysicsWorld::DynamicBodiesInSphere(const glm::vec3& center, float radius) const {
    std::vector<BodyId> found;
    if (radius <= 0.0f) {
        return found;
    }
    const JPH::RefConst<JPH::Shape> sphere = new JPH::SphereShape(radius);
    const JPH::CollideShapeSettings settings;
    JPH::AllHitCollisionCollector<JPH::CollideShapeCollector> hits;
    const JPH::NarrowPhaseQuery& query = m_state->system.GetNarrowPhaseQuery();
    const JPH::DefaultBroadPhaseLayerFilter broadPhase(m_state->objectVsBroadPhase, kMovingLayer);
    const JPH::SpecifiedObjectLayerFilter moving(kMovingLayer);
    query.CollideShape(sphere, JPH::Vec3::sReplicate(1.0f), JPH::RMat44::sTranslation(JPH::RVec3(ToJolt(center))),
                       settings, JPH::RVec3::sZero(), hits, broadPhase, moving);
    const JPH::BodyInterface& bodies = m_state->system.GetBodyInterface();
    for (const JPH::CollideShapeResult& hit : hits.mHits) {
        const BodyId body{hit.mBodyID2.GetIndexAndSequenceNumber()};
        if (bodies.GetMotionType(hit.mBodyID2) == JPH::EMotionType::Dynamic &&
            std::ranges::find(found, body) == found.end()) {
            found.push_back(body);
        }
    }
    return found;
}

bool PhysicsWorld::IsDynamic(BodyId body) const {
    return m_state->system.GetBodyInterface().GetMotionType(JPH::BodyID(body.value)) == JPH::EMotionType::Dynamic;
}

float PhysicsWorld::BodyMass(BodyId body) const {
    const JPH::BodyLockRead lock(m_state->system.GetBodyLockInterface(), JPH::BodyID(body.value));
    if (!lock.Succeeded() || lock.GetBody().GetMotionProperties() == nullptr) {
        return 0.0f;
    }
    // A held body is kinematic until released (ADR-0127), and keeps the mass it falls with: Jolt only asserts that a
    // body asked its mass is dynamic.
    return 1.0f / std::max(lock.GetBody().GetMotionProperties()->GetInverseMassUnchecked(), 1e-6f);
}

void PhysicsWorld::RemoveBody(BodyId body) {
    m_state->contacts.SetSurfaceVelocity(JPH::BodyID(body.value), glm::vec3(0.0f));
    // Its joints first: Jolt keeps them pointing at the body.
    std::vector<JointHandle> held;
    m_state->joints.ForEach([&held, body](const State::Joint& joint) {
        if (joint.first == body || joint.second == body) {
            held.push_back(joint.self);
        }
    });
    for (const JointHandle joint : held) {
        RemoveJoint(joint);
    }
    JPH::BodyInterface& bodies = m_state->system.GetBodyInterface();
    const JPH::BodyID id(body.value);
    bodies.RemoveBody(id);
    bodies.DestroyBody(id);
}

std::size_t PhysicsWorld::BodyCount() const {
    // The bodies inside characters are not counted: they come and go with their characters.
    return m_state->system.GetNumBodies() - m_state->characters.Size();
}

void PhysicsWorld::MoveKinematic(BodyId body, const glm::vec3& position, const glm::quat& rotation, float step) {
    m_state->system.GetBodyInterface().MoveKinematic(JPH::BodyID(body.value), JPH::RVec3(ToJolt(position)),
                                                     ToJolt(rotation), step);
}

glm::vec3 PhysicsWorld::BodyPosition(BodyId body) const {
    return ToGlm(JPH::Vec3(m_state->system.GetBodyInterface().GetPosition(JPH::BodyID(body.value))));
}

glm::vec3 PhysicsWorld::BodyCenterOfMass(BodyId body) const {
    return ToGlm(JPH::Vec3(m_state->system.GetBodyInterface().GetCenterOfMassPosition(JPH::BodyID(body.value))));
}

void PhysicsWorld::Step(float step) {
    DAI_PROFILE_SCOPE("physics::Step");
    m_state->contacts.Clear();
    m_state->breaks.clear();
    const JPH::EPhysicsUpdateError error = m_state->system.Update(step, 1, &m_state->temp, &m_state->jobs);
    if (error != JPH::EPhysicsUpdateError::None && !std::exchange(m_state->overflowReported, true)) {
        DAI_LOG_WARNING(kModule, "Too many touching bodies: contacts were dropped (Jolt error {:#x})",
                        static_cast<unsigned>(error));
    }
    // How hard each joint pulled, from the impulse its position part needed this step; those pulled past their
    // force break (ADR-0126).
    std::vector<JointHandle> breaking;
    m_state->joints.ForEach([this, step, &breaking](State::Joint& joint) {
        if (joint.broken) {
            joint.force = 0.0f;
            return;
        }
        if (joint.restsWithin.has_value() && !IsSleeping(joint.first)) {
            // At the top of a slow swing it is as still as at rest: it may sleep only where it hangs straight.
            const glm::vec3 arm = BodyCenterOfMass(joint.first) - JointAnchor(joint.self);
            const float aside = glm::length(glm::vec2(arm.x, arm.z)) / std::max(glm::length(arm), 0.01f);
            const JPH::BodyLockWrite lock(m_state->system.GetBodyLockInterface(), JPH::BodyID(joint.first.value));
            // Only as it changes: Jolt counts the still time from there.
            if (const bool rests = aside < *joint.restsWithin;
                lock.Succeeded() && lock.GetBody().GetAllowSleeping() != rests) {
                lock.GetBody().SetAllowSleeping(rests);
            }
        }
        float impulse = 0.0f;
        switch (joint.kind) {
        case JointKind::Point:
            // One that is limited is a swing-twist constraint (ADR-0223).
            impulse =
                joint.constraint->GetSubType() == JPH::EConstraintSubType::SwingTwist
                    ? static_cast<JPH::SwingTwistConstraint*>(joint.constraint.GetPtr())
                          ->GetTotalLambdaPosition()
                          .Length()
                    : static_cast<JPH::PointConstraint*>(joint.constraint.GetPtr())->GetTotalLambdaPosition().Length();
            break;
        case JointKind::Hinge:
            impulse = static_cast<JPH::HingeConstraint*>(joint.constraint.GetPtr())->GetTotalLambdaPosition().Length();
            break;
        case JointKind::Fixed:
            impulse = static_cast<JPH::FixedConstraint*>(joint.constraint.GetPtr())->GetTotalLambdaPosition().Length();
            break;
        case JointKind::Distance:
            impulse =
                std::abs(static_cast<JPH::DistanceConstraint*>(joint.constraint.GetPtr())->GetTotalLambdaPosition());
            break;
        case JointKind::Slider:
            impulse = std::sqrt(
                static_cast<JPH::SliderConstraint*>(joint.constraint.GetPtr())->GetTotalLambdaPosition().LengthSq());
            break;
        }
        joint.force = impulse / std::max(step, 1e-6f);
        if (joint.breakForce > 0.0f && joint.force > joint.breakForce) {
            breaking.push_back(joint.self);
        }
    });
    for (const JointHandle joint : breaking) {
        BreakJoint(joint);
        m_state->breaks.push_back({.joint = joint, .position = JointAnchor(joint)});
    }
}

core::Result<JointHandle> PhysicsWorld::AddJoint(const JointDesc& desc) {
    const auto invalid = [](std::string message) {
        return tl::unexpected(core::Error{core::ErrorCode::InvalidArgument, kModule, std::move(message)});
    };
    if (!desc.first.IsValid() || !(IsDynamic(desc.first) || IsHeld(desc.first))) {
        return invalid("A joint's first body must be dynamic");
    }
    if (desc.second == desc.first) {
        return invalid("A joint joins two bodies, not one to itself");
    }
    const bool hasAxis = desc.kind == JointKind::Hinge || desc.kind == JointKind::Slider;
    if (hasAxis && glm::length(desc.axis) < 1e-6f) {
        return invalid("A hinge or a slider needs an axis");
    }
    // Jolt measures how far the second body turned or slid from the first: given the opposite axis, its angles,
    // positions, limits and motors are the first body's along the axis as given.
    const JPH::Vec3 axis = hasAxis ? -ToJolt(glm::normalize(desc.axis)) : JPH::Vec3::sAxisY();
    const JPH::Vec3 normal = axis.GetNormalizedPerpendicular();
    const JPH::RVec3 anchor(ToJolt(desc.anchor));
    const JPH::MotorSettings motor(2.0f, 1.0f, desc.motor.strength, desc.motor.strength);

    JPH::Ref<JPH::TwoBodyConstraintSettings> settings;
    switch (desc.kind) {
    case JointKind::Point: {
        if (desc.limited) {
            // It hangs, and swings within a cone about straight down as it is now, turning freely about itself.
            const JPH::Vec3 down = -JPH::Vec3::sAxisY();
            const float cone = std::clamp(desc.highest, 0.0f, JPH::JPH_PI);
            auto* swing = new JPH::SwingTwistConstraintSettings();
            swing->mPosition1 = swing->mPosition2 = anchor;
            swing->mTwistAxis1 = swing->mTwistAxis2 = down;
            swing->mPlaneAxis1 = swing->mPlaneAxis2 = JPH::Vec3::sAxisX();
            swing->mNormalHalfConeAngle = swing->mPlaneHalfConeAngle = cone;
            swing->mTwistMinAngle = -JPH::JPH_PI;
            swing->mTwistMaxAngle = JPH::JPH_PI;
            swing->mMaxFrictionTorque = std::max(desc.friction, 0.0f);
            settings = swing;
            break;
        }
        auto* point = new JPH::PointConstraintSettings();
        point->mPoint1 = point->mPoint2 = anchor;
        settings = point;
        break;
    }
    case JointKind::Hinge: {
        auto* hinge = new JPH::HingeConstraintSettings();
        hinge->mPoint1 = hinge->mPoint2 = anchor;
        hinge->mHingeAxis1 = hinge->mHingeAxis2 = axis;
        hinge->mNormalAxis1 = hinge->mNormalAxis2 = normal;
        if (desc.limited) {
            hinge->mLimitsMin = std::clamp(desc.lowest, -JPH::JPH_PI, 0.0f);
            hinge->mLimitsMax = std::clamp(desc.highest, 0.0f, JPH::JPH_PI);
        }
        hinge->mMaxFrictionTorque = std::max(desc.friction, 0.0f);
        hinge->mMotorSettings = motor;
        settings = hinge;
        break;
    }
    case JointKind::Distance: {
        auto* distance = new JPH::DistanceConstraintSettings();
        distance->mPoint1 = anchor;
        distance->mPoint2 = JPH::RVec3(ToJolt(desc.secondAnchor));
        if (desc.limited) {
            distance->mMinDistance = std::max(std::min(desc.lowest, desc.highest), 0.0f);
            distance->mMaxDistance = std::max(desc.highest, distance->mMinDistance);
        }
        settings = distance;
        break;
    }
    case JointKind::Fixed: {
        auto* fixed = new JPH::FixedConstraintSettings();
        fixed->mPoint1 = fixed->mPoint2 = anchor;
        fixed->mAxisX1 = fixed->mAxisX2 = JPH::Vec3::sAxisX();
        fixed->mAxisY1 = fixed->mAxisY2 = JPH::Vec3::sAxisY();
        settings = fixed;
        break;
    }
    case JointKind::Slider: {
        auto* slider = new JPH::SliderConstraintSettings();
        slider->mPoint1 = slider->mPoint2 = anchor;
        slider->mSliderAxis1 = slider->mSliderAxis2 = axis;
        slider->mNormalAxis1 = slider->mNormalAxis2 = normal;
        if (desc.limited) {
            slider->mLimitsMin = std::min(desc.lowest, 0.0f);
            slider->mLimitsMax = std::max(desc.highest, 0.0f);
        }
        slider->mMaxFrictionForce = std::max(desc.friction, 0.0f);
        slider->mMotorSettings = motor;
        settings = slider;
        break;
    }
    }
    // Chains hold heavy lamps by light links, which Jolt's default ten velocity steps let stretch: islands with
    // joints are solved harder.
    settings->mNumVelocityStepsOverride = kJointVelocitySteps;
    settings->mNumPositionStepsOverride = kJointPositionSteps;
    JPH::BodyInterface& bodies = m_state->system.GetBodyInterface();
    JPH::TwoBodyConstraint* constraint =
        bodies.CreateConstraint(settings, JPH::BodyID(desc.first.value),
                                desc.second.IsValid() ? JPH::BodyID(desc.second.value) : JPH::BodyID());
    if (constraint == nullptr) {
        return invalid("Jolt could not make the joint");
    }
    m_state->system.AddConstraint(constraint);
    bodies.ActivateConstraint(constraint);
    if (desc.second.IsValid()) {
        m_state->contacts.Join(JPH::BodyID(desc.first.value), JPH::BodyID(desc.second.value));
    }

    State::Joint joint;
    joint.kind = desc.kind;
    joint.first = desc.first;
    joint.second = desc.second;
    joint.constraint = constraint;
    joint.firstAnchor = m_state->ToBody(desc.first, desc.anchor);
    joint.secondAnchor =
        m_state->ToBody(desc.second, desc.kind == JointKind::Distance ? desc.secondAnchor : desc.anchor);
    joint.breakForce = std::max(desc.breakForce, 0.0f);
    if (desc.kind == JointKind::Point && desc.limited) {
        // Its friction holds it a little off straight at rest.
        const float pull = BodyMass(desc.first) * 9.81f * glm::distance(BodyCenterOfMass(desc.first), desc.anchor);
        joint.restsWithin = 0.003f + (1.5f * std::max(desc.friction, 0.0f) / std::max(pull, 0.01f));
    }
    const JointHandle handle = m_state->joints.Insert(std::move(joint));
    m_state->joints.Get(handle).self = handle;
    SetJointMotor(handle, desc.motor);
    return handle;
}

void PhysicsWorld::RemoveJoint(JointHandle joint) {
    if (State::Joint* found = m_state->joints.TryGet(joint)) {
        if (!found->broken && found->second.IsValid()) {
            m_state->contacts.Part(JPH::BodyID(found->first.value), JPH::BodyID(found->second.value));
        }
        KeepAwake(m_state->system, found->first, found->second, false);
        m_state->RemoveJoint(*found);
        m_state->joints.Remove(joint);
    }
}

std::size_t PhysicsWorld::JointCount() const {
    return m_state->joints.Size();
}

void PhysicsWorld::BreakJoint(JointHandle joint) {
    State::Joint* found = m_state->joints.TryGet(joint);
    if (found == nullptr || found->broken) {
        return;
    }
    found->broken = true;
    found->constraint->SetEnabled(false);
    KeepAwake(m_state->system, found->first, found->second, false);
    if (found->second.IsValid()) {
        m_state->contacts.Part(JPH::BodyID(found->first.value), JPH::BodyID(found->second.value));
    }
    JPH::BodyInterface& bodies = m_state->system.GetBodyInterface();
    bodies.ActivateBody(JPH::BodyID(found->first.value));
    if (found->second.IsValid() &&
        bodies.GetMotionType(JPH::BodyID(found->second.value)) == JPH::EMotionType::Dynamic) {
        bodies.ActivateBody(JPH::BodyID(found->second.value));
    }
}

bool PhysicsWorld::IsBroken(JointHandle joint) const {
    const State::Joint* found = m_state->joints.TryGet(joint);
    return found != nullptr && found->broken;
}

void PhysicsWorld::SetJointMotor(JointHandle joint, const JointMotor& motor) {
    State::Joint* found = m_state->joints.TryGet(joint);
    if (found == nullptr) {
        return;
    }
    const auto state = motor.mode == MotorMode::Speed      ? JPH::EMotorState::Velocity
                       : motor.mode == MotorMode::Position ? JPH::EMotorState::Position
                                                           : JPH::EMotorState::Off;
    if (found->kind == JointKind::Hinge) {
        auto* hinge = static_cast<JPH::HingeConstraint*>(found->constraint.GetPtr());
        hinge->GetMotorSettings().SetTorqueLimit(std::max(motor.strength, 0.0f));
        hinge->SetMotorState(state);
        hinge->SetTargetAngularVelocity(motor.mode == MotorMode::Speed ? motor.target : 0.0f);
        hinge->SetTargetAngle(motor.mode == MotorMode::Position ? motor.target : 0.0f);
    } else if (found->kind == JointKind::Slider) {
        auto* slider = static_cast<JPH::SliderConstraint*>(found->constraint.GetPtr());
        slider->GetMotorSettings().SetForceLimit(std::max(motor.strength, 0.0f));
        slider->SetMotorState(state);
        slider->SetTargetVelocity(motor.mode == MotorMode::Speed ? motor.target : 0.0f);
        slider->SetTargetPosition(motor.mode == MotorMode::Position ? motor.target : 0.0f);
    } else {
        return;
    }
    m_state->system.GetBodyInterface().ActivateConstraint(found->constraint);
    // A motor that turns keeps its bodies awake (ADR-0128): stopped for a moment against a load, they would fall
    // asleep, and a motor does not wake what sleeps.
    KeepAwake(m_state->system, found->first, found->second, motor.mode == MotorMode::Speed);
}

float PhysicsWorld::JointPosition(JointHandle joint) const {
    const State::Joint* found = m_state->joints.TryGet(joint);
    if (found == nullptr) {
        return 0.0f;
    }
    if (found->kind == JointKind::Hinge) {
        return static_cast<const JPH::HingeConstraint*>(found->constraint.GetPtr())->GetCurrentAngle();
    }
    if (found->kind == JointKind::Slider) {
        return static_cast<const JPH::SliderConstraint*>(found->constraint.GetPtr())->GetCurrentPosition();
    }
    return 0.0f;
}

float PhysicsWorld::JointForce(JointHandle joint) const {
    const State::Joint* found = m_state->joints.TryGet(joint);
    return found != nullptr ? found->force : 0.0f;
}

glm::vec3 PhysicsWorld::JointAnchor(JointHandle joint) const {
    const State::Joint* found = m_state->joints.TryGet(joint);
    return found != nullptr ? m_state->ToWorld(found->first, found->firstAnchor) : glm::vec3(0.0f);
}

glm::vec3 PhysicsWorld::JointSecondAnchor(JointHandle joint) const {
    const State::Joint* found = m_state->joints.TryGet(joint);
    return found != nullptr ? m_state->ToWorld(found->second, found->secondAnchor) : glm::vec3(0.0f);
}

std::span<const JointBreak> PhysicsWorld::BrokenJoints() const {
    return m_state->breaks;
}

std::span<const Contact> PhysicsWorld::Contacts() const {
    return m_state->contacts.Contacts();
}

core::Result<RagdollHandle> PhysicsWorld::AddRagdoll(const RagdollDesc& desc, std::span<const RagdollPartPose> rest,
                                                     std::span<const RagdollPartPose> pose) {
    const auto invalid = [](std::string message) {
        return tl::unexpected(core::Error{core::ErrorCode::InvalidArgument, kModule, std::move(message)});
    };
    const std::size_t count = desc.parts.size();
    if (count == 0) {
        return invalid("A ragdoll needs parts");
    }
    if (rest.size() != count || pose.size() != count) {
        return invalid(std::format("A ragdoll of {} parts needs as many poses at rest and now, not {} and {}", count,
                                   rest.size(), pose.size()));
    }
    JPH::Ref<JPH::Skeleton> skeleton = new JPH::Skeleton();
    JPH::Ref<JPH::RagdollSettings> settings = new JPH::RagdollSettings();
    settings->mSkeleton = skeleton;
    settings->mParts.resize(count);
    const BodyMaterial& material = desc.material;
    for (std::size_t index = 0; index < count; ++index) {
        const RagdollPart& part = desc.parts[index];
        if (part.parent >= static_cast<int>(index) || (index > 0) != (part.parent >= 0)) {
            return invalid(
                std::format("Ragdoll part {}: its parent must come before it, and only the first has none", index));
        }
        if (part.parent >= 0 && glm::length(part.axis) < 1e-6f) {
            return invalid(std::format("Ragdoll part {}: its joint needs an axis", index));
        }
        skeleton->AddJoint(std::format("{}", index), part.parent);
        DAI_TRY_ASSIGN(const JPH::RefConst<JPH::Shape> shape, MakeShape(part.shape));
        JPH::RagdollSettings::Part& body = settings->mParts[index];
        body.SetShape(shape);
        body.mPosition = JPH::RVec3(ToJolt(rest[index].position));
        body.mRotation = ToJolt(glm::normalize(rest[index].rotation));
        body.mMotionType = JPH::EMotionType::Dynamic;
        body.mObjectLayer = desc.apart ? kApartLayer : kMovingLayer;
        body.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
        body.mMassPropertiesOverride.mMass = std::max(part.mass, 0.01f);
        body.mFriction = std::max(material.friction, 0.0f);
        body.mRestitution = std::clamp(material.restitution, 0.0f, 1.0f);
        body.mLinearDamping = std::max(material.linearDamping, 0.0f);
        body.mAngularDamping = std::max(material.angularDamping, 0.0f);
        if (part.parent < 0) {
            continue;
        }
        // The joint as the rest pose has it, in the world: its limits are measured from there. Jolt turns the
        // second body, the part, against the first, its parent.
        const glm::quat rotation = glm::normalize(rest[index].rotation);
        const JPH::RVec3 position(ToJolt(rest[index].position + rotation * part.jointPosition));
        const glm::vec3 axis = glm::normalize(rotation * part.axis);
        glm::vec3 across = rotation * part.across;
        across -= axis * glm::dot(axis, across);
        across =
            glm::length(across) > 1e-6f ? glm::normalize(across) : ToGlm(ToJolt(axis).GetNormalizedPerpendicular());
        const float lowest = std::clamp(std::min(part.lowest, part.highest), -JPH::JPH_PI, 0.0f);
        const float highest = std::clamp(std::max(part.lowest, part.highest), 0.0f, JPH::JPH_PI);
        if (part.joint == RagdollJointKind::Hinge) {
            auto* hinge = new JPH::HingeConstraintSettings();
            hinge->mPoint1 = hinge->mPoint2 = position;
            hinge->mHingeAxis1 = hinge->mHingeAxis2 = ToJolt(axis);
            hinge->mNormalAxis1 = hinge->mNormalAxis2 = ToJolt(across);
            hinge->mLimitsMin = lowest;
            hinge->mLimitsMax = highest;
            hinge->mMaxFrictionTorque = std::max(part.friction, 0.0f);
            body.mToParent = hinge;
        } else {
            auto* swing = new JPH::SwingTwistConstraintSettings();
            swing->mPosition1 = swing->mPosition2 = position;
            swing->mTwistAxis1 = swing->mTwistAxis2 = ToJolt(axis);
            swing->mPlaneAxis1 = swing->mPlaneAxis2 = ToJolt(across);
            // The normal cone swings the twist axis towards the normal axis, which turns it about the plane axis.
            swing->mNormalHalfConeAngle = std::clamp(part.swing.x, 0.0f, JPH::JPH_PI);
            swing->mPlaneHalfConeAngle = std::clamp(part.swing.y, 0.0f, JPH::JPH_PI);
            swing->mTwistMinAngle = lowest;
            swing->mTwistMaxAngle = highest;
            swing->mMaxFrictionTorque = std::max(part.friction, 0.0f);
            body.mToParent = swing;
        }
    }
    // Light hands on a heavy body make the solver jitter: Stabilize evens out the masses along each chain.
    settings->Stabilize();
    // Parts that touch at rest pass through each other too, as the thighs and the lower spine do.
    std::vector<JPH::Mat44> matrices;
    for (const RagdollPartPose& part : rest) {
        matrices.push_back(
            JPH::Mat44::sRotationTranslation(ToJolt(glm::normalize(part.rotation)), ToJolt(part.position)));
    }
    settings->DisableParentChildCollisions(matrices.data());
    settings->CalculateBodyIndexToConstraintIndex();
    JPH::Ref<JPH::Ragdoll> ragdoll = settings->CreateRagdoll(m_state->nextRagdollGroup, 0, &m_state->system);
    if (ragdoll == nullptr) {
        return invalid("Too many bodies");
    }
    m_state->nextRagdollGroup = std::max(m_state->nextRagdollGroup + 1, 0x80000000u);
    JPH::BodyInterface& bodies = m_state->system.GetBodyInterface();
    State::Ragdoll entry;
    entry.ragdoll = ragdoll;
    for (std::size_t index = 0; index < count; ++index) {
        const JPH::BodyID id = ragdoll->GetBodyID(static_cast<int>(index));
        bodies.SetPositionAndRotation(id, JPH::RVec3(ToJolt(pose[index].position)),
                                      ToJolt(glm::normalize(pose[index].rotation)), JPH::EActivation::DontActivate);
        entry.parts.push_back(BodyId{id.GetIndexAndSequenceNumber()});
        entry.parents.push_back(desc.parts[index].parent);
    }
    ragdoll->AddToPhysicsSystem(JPH::EActivation::Activate);
    return m_state->ragdolls.Insert(std::move(entry));
}

void PhysicsWorld::RemoveRagdoll(RagdollHandle ragdoll) {
    if (State::Ragdoll* found = m_state->ragdolls.TryGet(ragdoll)) {
        found->ragdoll->RemoveFromPhysicsSystem();
        m_state->ragdolls.Remove(ragdoll);
    }
}

std::size_t PhysicsWorld::RagdollCount() const {
    return m_state->ragdolls.Size();
}

std::span<const BodyId> PhysicsWorld::RagdollParts(RagdollHandle ragdoll) const {
    const State::Ragdoll* found = m_state->ragdolls.TryGet(ragdoll);
    return found != nullptr ? std::span<const BodyId>(found->parts) : std::span<const BodyId>();
}

void PhysicsWorld::RagdollPose(RagdollHandle ragdoll, std::span<RagdollPartPose> pose) const {
    const std::span<const BodyId> parts = RagdollParts(ragdoll);
    for (std::size_t index = 0; index < std::min(parts.size(), pose.size()); ++index) {
        pose[index].position = BodyPosition(parts[index]);
        pose[index].rotation = BodyRotation(parts[index]);
    }
}

void PhysicsWorld::SetRagdollVelocity(RagdollHandle ragdoll, const glm::vec3& linear, const glm::vec3& angular) {
    if (State::Ragdoll* found = m_state->ragdolls.TryGet(ragdoll)) {
        found->ragdoll->SetLinearAndAngularVelocity(ToJolt(linear), ToJolt(angular));
        found->ragdoll->Activate();
    }
}

void PhysicsWorld::DriveRagdoll(RagdollHandle ragdoll, std::span<const RagdollPartPose> target, float strength) {
    const std::vector<float> strengths(target.size(), strength);
    DriveRagdoll(ragdoll, target, strengths);
}

void PhysicsWorld::DriveRagdoll(RagdollHandle ragdoll, std::span<const RagdollPartPose> target,
                                std::span<const float> strengths, float frequency) {
    State::Ragdoll* found = m_state->ragdolls.TryGet(ragdoll);
    if (found == nullptr || target.size() != found->parts.size() || strengths.size() != target.size()) {
        return;
    }
    const JPH::SpringSettings spring(JPH::ESpringMode::FrequencyAndDamping, frequency, 1.0f);
    const JPH::RagdollSettings& settings = *found->ragdoll->GetRagdollSettings();
    for (std::size_t index = 0; index < target.size(); ++index) {
        const int constraint = settings.GetConstraintIndexForBodyIndex(static_cast<int>(index));
        const int parent = found->parents[index];
        if (constraint < 0 || parent < 0) {
            continue;
        }
        const float strength = strengths[index];
        const JPH::EMotorState state = strength > 0.0f ? JPH::EMotorState::Position : JPH::EMotorState::Off;
        // Jolt wants the part's rotation in its parent's frame: R2 = R1 * relative.
        const glm::quat relative =
            glm::normalize(glm::inverse(target[static_cast<std::size_t>(parent)].rotation) * target[index].rotation);
        JPH::TwoBodyConstraint* joint = found->ragdoll->GetConstraint(constraint);
        if (joint->GetSubType() == JPH::EConstraintSubType::SwingTwist) {
            auto* swing = static_cast<JPH::SwingTwistConstraint*>(joint);
            swing->GetSwingMotorSettings().SetTorqueLimit(std::max(strength, 0.0f));
            swing->GetTwistMotorSettings().SetTorqueLimit(std::max(strength, 0.0f));
            swing->GetSwingMotorSettings().mSpringSettings = spring;
            swing->GetTwistMotorSettings().mSpringSettings = spring;
            swing->SetSwingMotorState(state);
            swing->SetTwistMotorState(state);
            if (strength > 0.0f) {
                swing->SetTargetOrientationBS(ToJolt(relative));
            }
        } else if (joint->GetSubType() == JPH::EConstraintSubType::Hinge) {
            auto* hinge = static_cast<JPH::HingeConstraint*>(joint);
            hinge->GetMotorSettings().SetTorqueLimit(std::max(strength, 0.0f));
            hinge->GetMotorSettings().mSpringSettings = spring;
            hinge->SetMotorState(state);
            if (strength > 0.0f) {
                hinge->SetTargetOrientationBS(ToJolt(relative));
            }
        }
    }
    if (std::ranges::any_of(strengths, [](float strength) { return strength > 0.0f; })) {
        found->ragdoll->Activate();
    }
}

void PhysicsWorld::HoldRagdoll(RagdollHandle ragdoll, std::span<const std::uint8_t> held) {
    JPH::BodyInterface& bodies = m_state->system.GetBodyInterface();
    const std::span<const BodyId> parts = RagdollParts(ragdoll);
    for (std::size_t index = 0; index < std::min(parts.size(), held.size()); ++index) {
        bodies.SetMotionType(JPH::BodyID(parts[index].value),
                             held[index] != 0 ? JPH::EMotionType::Kinematic : JPH::EMotionType::Dynamic,
                             JPH::EActivation::Activate);
    }
}

bool PhysicsWorld::IsRagdollSleeping(RagdollHandle ragdoll) const {
    const State::Ragdoll* found = m_state->ragdolls.TryGet(ragdoll);
    return found != nullptr && !found->ragdoll->IsActive();
}

std::vector<BodyOutline> PhysicsWorld::Outlines(const glm::vec3& center, float radius) const {
    // A body is outlined by the edges of the triangles Jolt makes of its shape. The level's big meshes are left
    // out: they would hide everything else.
    constexpr int kMaxTriangles = 512;
    constexpr int kBatch = 64;
    JPH::AllHitCollisionCollector<JPH::CollideShapeBodyCollector> near;
    m_state->system.GetBroadPhaseQuery().CollideSphere(ToJolt(center), radius, near);
    std::vector<BodyOutline> outlines;
    const JPH::BodyLockInterface& locks = m_state->system.GetBodyLockInterface();
    for (const JPH::BodyID id : near.mHits) {
        const JPH::BodyLockRead lock(locks, id);
        if (!lock.Succeeded() || lock.GetBody().GetObjectLayer() == kCharacterLayer ||
            lock.GetBody().GetObjectLayer() == kApartLayer) {
            continue;
        }
        const JPH::Body& body = lock.GetBody();
        const JPH::Shape& shape = *body.GetShape();
        if (body.IsStatic() && shape.GetStats().mNumTriangles > 64) {
            continue;
        }
        BodyOutline outline;
        outline.body = BodyId{id.GetIndexAndSequenceNumber()};
        outline.dynamic = body.IsDynamic();
        outline.sleeping = body.IsDynamic() && !body.IsActive();
        JPH::Shape::GetTrianglesContext context;
        shape.GetTrianglesStart(context, JPH::AABox::sBiggest(), JPH::Vec3(body.GetCenterOfMassPosition()),
                                body.GetRotation(), JPH::Vec3::sReplicate(1.0f));
        std::array<JPH::Float3, 3 * kBatch> triangles{};
        int total = 0;
        while (total < kMaxTriangles) {
            const int count = shape.GetTrianglesNext(context, kBatch, triangles.data(), nullptr);
            if (count == 0) {
                break;
            }
            for (int triangle = 0; triangle < count; ++triangle) {
                for (int corner = 0; corner < 3; ++corner) {
                    const JPH::Float3& from = triangles[static_cast<std::size_t>(triangle * 3 + corner)];
                    const JPH::Float3& to = triangles[static_cast<std::size_t>(triangle * 3 + (corner + 1) % 3)];
                    outline.lines.emplace_back(from.x, from.y, from.z);
                    outline.lines.emplace_back(to.x, to.y, to.z);
                }
            }
            total += count;
        }
        outlines.push_back(std::move(outline));
    }
    return outlines;
}

std::optional<RayHit> PhysicsWorld::CastRay(const glm::vec3& origin, const glm::vec3& direction, float maxDistance,
                                            BodyId ignore) const {
    const JPH::RRayCast ray(JPH::RVec3(ToJolt(origin)), ToJolt(direction * maxDistance));
    JPH::RayCastResult result;
    const JPH::NarrowPhaseQuery& query = m_state->system.GetNarrowPhaseQuery();
    const JPH::IgnoreSingleBodyFilter skip(JPH::BodyID(ignore.value));
    const JPH::BodyFilter all;
    if (!query.CastRay(ray, result, {}, NotApart(),
                       ignore.IsValid() ? static_cast<const JPH::BodyFilter&>(skip) : all)) {
        return std::nullopt;
    }
    RayHit hit;
    hit.distance = result.mFraction * maxDistance;
    hit.position = origin + direction * hit.distance;
    hit.body = BodyId{result.mBodyID.GetIndexAndSequenceNumber()};
    const JPH::BodyLockRead lock(m_state->system.GetBodyLockInterface(), result.mBodyID);
    if (lock.Succeeded()) {
        hit.normal =
            ToGlm(lock.GetBody().GetWorldSpaceSurfaceNormal(result.mSubShapeID2, ray.GetPointOnRay(result.mFraction)));
        // A ray that starts behind a triangle hits its back: the normal must still face the ray.
        if (glm::dot(hit.normal, direction) > 0.0f) {
            hit.normal = -hit.normal;
        }
    }
    return hit;
}

std::vector<Barrier> PhysicsWorld::Barriers(const glm::vec3& from, const glm::vec3& to) const {
    const float length = glm::distance(from, to);
    if (length <= 0.0f) {
        return {};
    }
    const JPH::RRayCast ray(JPH::RVec3(ToJolt(from)), ToJolt(to - from));
    JPH::RayCastSettings settings;
    settings.SetBackFaceMode(JPH::EBackFaceMode::CollideWithBackFaces);
    JPH::AllHitCollisionCollector<JPH::CastRayCollector> hits;
    m_state->system.GetNarrowPhaseQuery().CastRay(ray, settings, hits, {}, NotApart());
    std::vector<Barrier> barriers;
    barriers.reserve(hits.mHits.size());
    for (const JPH::RayCastResult& hit : hits.mHits) {
        const JPH::BodyLockRead lock(m_state->system.GetBodyLockInterface(), hit.mBodyID);
        if (!lock.Succeeded() || lock.GetBody().GetObjectLayer() == kCharacterLayer || lock.GetBody().IsDynamic()) {
            continue;
        }
        const JPH::Vec3 normal =
            lock.GetBody().GetWorldSpaceSurfaceNormal(hit.mSubShapeID2, ray.GetPointOnRay(hit.mFraction));
        barriers.push_back({.distance = hit.mFraction * length,
                            .body = BodyId{hit.mBodyID.GetIndexAndSequenceNumber()},
                            .leaving = normal.Dot(ray.mDirection) > 0.0f,
                            .moves = !lock.GetBody().IsStatic()});
    }
    // By body too, so that the order of what lies at one distance is always the same.
    std::ranges::sort(barriers, [](const Barrier& one, const Barrier& other) {
        return std::tie(one.distance, one.body.value, one.leaving) <
               std::tie(other.distance, other.body.value, other.leaving);
    });
    return barriers;
}

std::optional<RayHit> PhysicsWorld::CastRayAtLevel(const glm::vec3& origin, const glm::vec3& direction,
                                                   float maxDistance) const {
    const JPH::RRayCast ray(JPH::RVec3(ToJolt(origin)), ToJolt(direction * maxDistance));
    JPH::RayCastResult result;
    const JPH::SpecifiedBroadPhaseLayerFilter still(kStaticBroadPhase);
    const JPH::SpecifiedObjectLayerFilter level(kStaticLayer);
    if (!m_state->system.GetNarrowPhaseQuery().CastRay(ray, result, still, level)) {
        return std::nullopt;
    }
    RayHit hit;
    hit.distance = result.mFraction * maxDistance;
    hit.position = origin + direction * hit.distance;
    hit.body = BodyId{result.mBodyID.GetIndexAndSequenceNumber()};
    const JPH::BodyLockRead lock(m_state->system.GetBodyLockInterface(), result.mBodyID);
    if (lock.Succeeded()) {
        hit.normal =
            ToGlm(lock.GetBody().GetWorldSpaceSurfaceNormal(result.mSubShapeID2, ray.GetPointOnRay(result.mFraction)));
        if (glm::dot(hit.normal, direction) > 0.0f) {
            hit.normal = -hit.normal;
        }
    }
    return hit;
}

CharacterHandle PhysicsWorld::AddCharacter(const CharacterConfig& config, const glm::vec3& position) {
    JPH::Ref<JPH::CharacterVirtualSettings> settings = new JPH::CharacterVirtualSettings();
    settings->mShape = State::MakeCharacterShape(config, config.height);
    settings->mMaxSlopeAngle = glm::radians(config.maxSlopeDegrees);
    settings->mSupportingVolume = JPH::Plane(JPH::Vec3::sAxisY(), -config.radius); // Only the lower sphere stands.
    settings->mMaxStrength = config.strength;
    // A body that follows the character, so that rays hit it.
    settings->mInnerBodyShape = settings->mShape;
    settings->mInnerBodyLayer = kCharacterLayer;

    State::Character character;
    character.config = config;
    character.height = config.height;
    character.controller =
        new JPH::CharacterVirtual(settings, JPH::RVec3(ToJolt(position)), JPH::Quat::sIdentity(), 0, &m_state->system);
    character.controller->SetCharacterVsCharacterCollision(&m_state->characterCollisions);
    m_state->characterCollisions.Add(character.controller);

    return m_state->characters.Insert(std::move(character));
}

void PhysicsWorld::RemoveCharacter(CharacterHandle character) {
    m_state->characterCollisions.Remove(m_state->Find(character).controller);
    m_state->characters.Remove(character);
}

void PhysicsWorld::MoveCharacter(CharacterHandle id, const glm::vec3& velocity, float step) {
    DAI_PROFILE_SCOPE("physics::MoveCharacter");
    State::Character& character = m_state->Find(id);
    JPH::CharacterVirtual& controller = *character.controller;
    const glm::vec3 start = ToGlm(JPH::Vec3(controller.GetPosition()));
    const bool onGround = controller.GetGroundState() == JPH::CharacterBase::EGroundState::OnGround;
    if (std::exchange(character.placed, false)) {
        character.carry = glm::vec3(0.0f);
    } else if (onGround) {
        character.carry = m_state->GroundVelocity(controller);
    }
    const JPH::BodyID ground = controller.GetGroundBodyID();
    const glm::vec3 asked = velocity + character.carry;
    // Down with its floor, it walks on the floor as it is, and is let down after: Jolt would stop it at once, by the
    // floor that has not moved yet.
    const bool sinks = onGround && character.carry.y < 0.0f && velocity.y <= 0.0f;
    controller.SetLinearVelocity(ToJolt(sinks ? glm::vec3(asked.x, velocity.y, asked.z) : asked));

    JPH::CharacterVirtual::ExtendedUpdateSettings settings;
    settings.mWalkStairsStepUp = JPH::Vec3(0.0f, character.config.stepHeight, 0.0f);
    settings.mStickToFloorStepDown = JPH::Vec3(0.0f, -character.config.stickToFloor, 0.0f);
    JPH::PhysicsSystem& system = m_state->system;
    controller.ExtendedUpdate(step, JPH::Vec3::sZero(), settings, system.GetDefaultBroadPhaseLayerFilter(kMovingLayer),
                              system.GetDefaultLayerFilter(kMovingLayer), {}, {}, m_state->temp);
    if (sinks && controller.GetGroundBodyID() == ground) {
        m_state->SinkWithGround(controller, character.carry, step);
    }
    const glm::vec3 went = (ToGlm(JPH::Vec3(controller.GetPosition())) - start) / step;
    if (!onGround) {
        character.carry = LeftOfCarry(character.carry, asked - went);
    }
    character.velocity = went - character.carry;
}

void PhysicsWorld::SetCharacterPosition(CharacterHandle character, const glm::vec3& position) {
    State::Character& found = m_state->Find(character);
    found.controller->SetPosition(JPH::RVec3(ToJolt(position)));
    found.velocity = glm::vec3(0.0f);
    found.carry = glm::vec3(0.0f);
    found.placed = true;
}

std::vector<BodyId> PhysicsWorld::CharacterPushes(CharacterHandle character) const {
    std::vector<BodyId> pushed;
    for (const auto& contact : m_state->Find(character).controller->GetActiveContacts()) {
        if (contact.mHadCollision && contact.mMotionTypeB == JPH::EMotionType::Dynamic) {
            const BodyId body{contact.mBodyB.GetIndexAndSequenceNumber()};
            if (std::ranges::find(pushed, body) == pushed.end()) {
                pushed.push_back(body);
            }
        }
    }
    return pushed;
}

BodyId PhysicsWorld::CharacterBody(CharacterHandle character) const {
    return BodyId{m_state->Find(character).controller->GetInnerBodyID().GetIndexAndSequenceNumber()};
}

glm::vec3 PhysicsWorld::CharacterPosition(CharacterHandle character) const {
    return ToGlm(JPH::Vec3(m_state->Find(character).controller->GetPosition()));
}

glm::vec3 PhysicsWorld::CharacterVelocity(CharacterHandle character) const {
    return m_state->Find(character).velocity;
}

glm::vec3 PhysicsWorld::CharacterCarry(CharacterHandle character) const {
    return m_state->Find(character).carry;
}

void PhysicsWorld::DropCharacterCarry(CharacterHandle character) {
    m_state->Find(character).carry = glm::vec3(0.0f);
}

bool PhysicsWorld::IsOnGround(CharacterHandle character) const {
    return m_state->Find(character).controller->GetGroundState() == JPH::CharacterBase::EGroundState::OnGround;
}

bool PhysicsWorld::SetCharacterHeight(CharacterHandle id, float height) {
    State::Character& character = m_state->Find(id);
    JPH::PhysicsSystem& system = m_state->system;
    const JPH::Ref<JPH::Shape> shape = State::MakeCharacterShape(character.config, height);
    if (!character.controller->SetShape(shape, 1.5f * system.GetPhysicsSettings().mPenetrationSlop,
                                        system.GetDefaultBroadPhaseLayerFilter(kMovingLayer),
                                        system.GetDefaultLayerFilter(kMovingLayer), {}, {}, m_state->temp)) {
        return false;
    }
    character.controller->SetInnerBodyShape(shape);
    character.height = height;
    return true;
}

std::vector<CharacterShape> PhysicsWorld::Characters() const {
    std::vector<CharacterShape> shapes;
    shapes.reserve(m_state->characters.Size());
    m_state->characters.ForEach([&](const State::Character& character) {
        shapes.push_back({.feet = ToGlm(JPH::Vec3(character.controller->GetPosition())),
                          .height = character.height,
                          .radius = character.config.radius});
    });
    return shapes;
}

} // namespace daidalos::physics

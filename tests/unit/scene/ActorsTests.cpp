// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/animation/Animation.hpp>
#include <daidalos/animation/Pose.hpp>
#include <daidalos/ecs/Transform.hpp>
#include <daidalos/ecs/World.hpp>
#include <daidalos/math/Axes.hpp>
#include <daidalos/scene/Actors.hpp>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>
#include <gtest/gtest.h>

#include <cmath>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using namespace daidalos;
using animation::kNoParent;
using resources::AnimationChannel;
using resources::AnimationData;
using resources::AnimationPath;
using scene::Actor;

namespace {

constexpr float kFrame = 1.0f / 60.0f;

struct Bone {
    std::string name;
    std::string parent;
    glm::vec3 at;
};

/// Somebody 1.7 m tall who faces -Z, with the bones an actor needs: their left is at -X.
std::vector<Bone> Bones() {
    std::vector<Bone> bones{{"Root", "", {0, 0, 0}},
                            {"pelvis", "Root", {0, 0.93f, 0}},
                            {"spine_01", "pelvis", {0, 0.1f, 0}},
                            {"spine_02", "spine_01", {0, 0.15f, 0}},
                            {"spine_03", "spine_02", {0, 0.15f, 0}},
                            {"neck_01", "spine_03", {0, 0.17f, 0}},
                            {"head", "neck_01", {0, 0.1f, 0}}};
    for (const auto& [end, side] : {std::pair(std::string("l"), -1.0f), std::pair(std::string("r"), 1.0f)}) {
        const auto add = [&](const std::string& name, const std::string& parent, const glm::vec3& at) {
            bones.push_back({name + "_" + end, parent, at});
        };
        add("thigh", "pelvis", {0.1f * side, 0, 0});
        add("calf", "thigh_" + end, {0, -0.45f, -0.03f});
        add("foot", "calf_" + end, {0, -0.43f, 0.03f});
        add("ball", "foot_" + end, {0, -0.05f, -0.12f});
        add("clavicle", "spine_03", {0.05f * side, 0.1f, 0});
        add("upperarm", "clavicle_" + end, {0.13f * side, 0, 0});
        add("lowerarm", "upperarm_" + end, {0.02f * side, -0.27f, 0});
        add("hand", "lowerarm_" + end, {0, -0.25f, -0.03f});
        // Hanging, the thumb ahead and the palm towards the thigh.
        const std::vector<std::pair<std::string, float>> fingers{
            {"index", -0.03f}, {"middle", -0.01f}, {"ring", 0.01f}, {"pinky", 0.03f}};
        for (const auto& [finger, z] : fingers) {
            add(finger + "_01", "hand_" + end, {0, -0.09f, z});
            add(finger + "_02", finger + "_01_" + end, {0, -0.04f, 0});
            add(finger + "_03", finger + "_02_" + end, {0, -0.025f, 0});
        }
        add("thumb_01", "hand_" + end, {-0.01f * side, -0.03f, -0.03f});
        add("thumb_02", "thumb_01_" + end, {-0.01f * side, -0.03f, -0.01f});
        add("thumb_03", "thumb_02_" + end, {-0.01f * side, -0.025f, 0});
    }
    return bones;
}

/// They walk a meter a second, their feet by halves of a cycle of 1.2 s, and have a few clips to act.
std::shared_ptr<const animation::ClipSet> Clips() {
    const std::vector<Bone> bones = Bones();
    std::map<std::string, std::uint32_t> index;
    std::vector<math::Transform> rest;
    std::vector<std::int32_t> parents;
    std::vector<std::string> names;
    for (const Bone& bone : bones) {
        index[bone.name] = static_cast<std::uint32_t>(names.size());
        parents.push_back(bone.parent.empty() ? kNoParent : static_cast<std::int32_t>(index.at(bone.parent)));
        rest.push_back({.translation = bone.at});
        names.push_back(bone.name);
    }
    AnimationData walk{.name = "walk"};
    AnimationChannel travel{.node = 0, .path = AnimationPath::Translation};
    travel.times = {0.0f, 1.2f};
    travel.values = {glm::vec4(0.0f), glm::vec4(0.0f, 0.0f, -1.2f, 0.0f)};
    walk.channels.push_back(travel);
    for (const auto& [side, phase] : {std::pair("l", 0.0f), std::pair("r", 0.5f)}) {
        AnimationChannel swing{.node = index.at(std::string("thigh_") + side), .path = AnimationPath::Rotation};
        AnimationChannel bend{.node = index.at(std::string("calf_") + side), .path = AnimationPath::Rotation};
        for (int key = 0; key <= 24; ++key) {
            const float time = static_cast<float>(key) / 24.0f;
            const float p = std::fmod(time + phase, 1.0f);
            const float leg = p < 0.6f ? 0.32f - (p / 0.6f * 0.64f) : -0.32f + ((p - 0.6f) / 0.4f * 0.64f);
            const float knee = p < 0.6f ? 0.0f : -0.6f * std::sin((p - 0.6f) / 0.4f * glm::pi<float>());
            const glm::quat thigh = glm::angleAxis(leg, glm::vec3(1, 0, 0));
            const glm::quat calf = glm::angleAxis(knee, glm::vec3(1, 0, 0));
            swing.times.push_back(time * 1.2f);
            swing.values.emplace_back(thigh.x, thigh.y, thigh.z, thigh.w);
            bend.times.push_back(time * 1.2f);
            bend.values.emplace_back(calf.x, calf.y, calf.z, calf.w);
        }
        walk.channels.push_back(swing);
        walk.channels.push_back(bend);
    }
    const auto turned = [&index](const char* name, const char* bone, float seconds, float turn) {
        AnimationData clip{.name = name};
        AnimationChannel channel{.node = index.at(bone), .path = AnimationPath::Rotation};
        const glm::quat end = glm::angleAxis(turn, glm::vec3(1, 0, 0));
        channel.times = {0.0f, seconds};
        channel.values = {glm::vec4(0, 0, 0, 1), glm::vec4(end.x, end.y, end.z, end.w)};
        clip.channels.push_back(channel);
        return clip;
    };
    AnimationData step = turned("step", "spine_01", 1.0f, 0.2f);
    AnimationChannel goes{.node = 0, .path = AnimationPath::Translation};
    goes.times = {0.0f, 1.0f};
    goes.values = {glm::vec4(0.0f), glm::vec4(0.0f, 0.0f, -0.8f, 0.0f)};
    step.channels.push_back(goes);
    const std::vector<AnimationData> clips{turned("idle", "spine_01", 2.0f, 0.02f), walk,
                                           turned("bow", "spine_03", 1.0f, -0.6f),
                                           turned("wave", "upperarm_r", 1.0f, 1.2f), step};
    return std::make_shared<const animation::ClipSet>(
        animation::MakeClipSet(clips, std::move(rest), std::move(parents), std::move(names)));
}

/// A flat floor with somebody on it, who acts.
struct Stage {
    ecs::World world;
    ecs::Entity entity = world.Create();
    ecs::Entity model = world.Create();
    std::vector<ecs::Entity> nodes;
    float frame = kFrame;
    scene::Around around{.ground = [](const glm::vec3& from, float down) -> std::optional<animation::Ground> {
        return from.y >= 0.0f && from.y <= down ? std::optional(animation::Ground{.height = 0.0f}) : std::nullopt;
    }};

    explicit Stage(const math::Transform& at = {}, const scene::ActorRig& rig = {}) {
        world.Add<ecs::LocalTransform>(entity, ecs::LocalTransform{at});
        world.Add<ecs::LocalTransform>(model);
        static_cast<void>(world.SetParent(model, entity));
        const auto clips = Clips();
        for (std::size_t node = 0; node < clips->restPose.size(); ++node) {
            nodes.push_back(world.Create());
            world.Add<ecs::LocalTransform>(nodes.back(), ecs::LocalTransform{clips->restPose[node]});
            static_cast<void>(world.SetParent(
                nodes.back(),
                clips->parents[node] == kNoParent ? model : nodes[static_cast<std::size_t>(clips->parents[node])]));
        }
        world.Add<animation::Animator>(model, clips, nodes);
        if (std::optional<Actor> actor = Actor::Make(world, entity, model, rig)) {
            world.Add<Actor>(entity, std::move(*actor));
        }
    }
    [[nodiscard]] Actor& Who() { return world.Get<Actor>(entity); }
    [[nodiscard]] animation::Animator& Body() { return world.Get<animation::Animator>(model); }
    void Run(float seconds) {
        for (float time = 0.0f; time < seconds; time += frame) {
            Step();
        }
    }
    /// The seconds until they are done, at most that many.
    float UntilDone(float most) {
        float time = 0.0f;
        while (Who().Busy() && time < most) {
            Step();
            time += frame;
        }
        return time;
    }
    void Step() {
        scene::UpdateActors(world, frame, around);
        animation::UpdateAnimators(world, frame, around.ground);
        scene::CarryThings(world, around);
    }
    [[nodiscard]] glm::vec3 Node(const std::string& name) const {
        ecs::Entity node = nodes[static_cast<std::size_t>(
            std::ranges::find(world.Get<animation::Animator>(model).Clips().names, name) -
            world.Get<animation::Animator>(model).Clips().names.begin())];
        glm::mat4 place(1.0f);
        for (; !node.IsNull(); node = world.Parent(node)) {
            place = math::ToMatrix(world.Get<ecs::LocalTransform>(node)) * place;
        }
        return glm::vec3(place[3]);
    }
    [[nodiscard]] glm::vec3 Faces() { return Who().Feet().rotation * math::kForward; }
    [[nodiscard]] glm::vec3 HeadFaces() {
        const std::span<const glm::mat4> pose = Body().ModelPose();
        const auto& names = Body().Clips().names;
        const auto head = static_cast<std::size_t>(std::ranges::find(names, "head") - names.begin());
        return glm::normalize(Who().Feet().rotation * glm::vec3(pose[head] * glm::vec4(math::kForward, 0.0f)));
    }
};

float Off(const glm::vec3& a, const glm::vec3& b) {
    return glm::length(glm::vec2(a.x - b.x, a.z - b.z));
}

} // namespace

TEST(ActorFileTest, ReadsAndSaysWhatIsWrong) {
    const auto rig = scene::ParseActor(
        R"({"stand": "wait", "hurry": "hurry", "face": "her.face.json", "bones": {"head": "Kopf"}})", "a");
    ASSERT_TRUE(rig.has_value()) << core::Format(rig.error());
    EXPECT_EQ(rig->stand, "wait");
    EXPECT_EQ(rig->walk, "walk");
    EXPECT_EQ(rig->hurry, "hurry");
    EXPECT_EQ(rig->face, "her.face.json");
    EXPECT_EQ(rig->Bone("head"), "Kopf");
    EXPECT_EQ(rig->Bone("hand_l"), "hand_l");
    const auto fails = [](std::string_view json, std::string_view message) {
        const auto read = scene::ParseActor(json, "a");
        ASSERT_FALSE(read.has_value()) << json;
        EXPECT_NE(read.error().message.find(message), std::string::npos) << read.error().message;
    };
    fails(R"({"stands": "wait"})", "\"stands\" is not a known key");
    fails(R"({"walk": 1})", "\"walk\" must be a string");
    fails(R"({"bones": {"head": 1}})", "\"head\" must be the name of a bone");
    fails("[]", "must be an object");
}

TEST(ActorWayTest, RoundsItsCornersAndKeepsItsEnds) {
    const std::vector<glm::vec3> corners{{0, 0, 0}, {0, 0, -4}, {3, 0, -4}};
    const std::vector<glm::vec3> way = scene::RoundCorners(corners);
    ASSERT_GT(way.size(), 5U);
    EXPECT_EQ(way.front(), corners.front());
    EXPECT_EQ(way.back(), corners.back());
    float nearest = 10.0f;
    for (std::size_t index = 1; index < way.size(); ++index) {
        nearest = std::min(nearest, glm::distance(way[index], corners[1]));
        if (index + 1 < way.size()) {
            // No turn of the way is sharper than a walker's.
            const glm::vec3 before = glm::normalize(way[index] - way[index - 1]);
            const glm::vec3 after = glm::normalize(way[index + 1] - way[index]);
            EXPECT_GT(glm::dot(before, after), 0.9f);
        }
    }
    EXPECT_GT(nearest, 0.2f);
    EXPECT_LT(nearest, 0.5f);
    EXPECT_EQ(scene::RoundCorners(std::vector<glm::vec3>{{1, 0, 0}, {1, 0, 0}}).size(), 1U);
}

TEST(ActorTest, NeedsTheClipsAndTheBonesOfItsRig) {
    Stage stage({}, {.stand = "sleep"});
    EXPECT_FALSE(stage.world.Has<Actor>(stage.entity));
    Stage other({}, {.bones = {{"hand_l", "paw_l"}}});
    EXPECT_FALSE(other.world.Has<Actor>(other.entity));
}

TEST(ActorTest, WalksAroundACornerAndStopsWhereItWasTold) {
    Stage stage;
    const glm::vec3 to(3.0f, 0.0f, -4.0f);
    stage.around.way = [](const glm::vec3& from, const glm::vec3& there) {
        return std::vector<glm::vec3>{from, {0.0f, 0.1f, -4.0f}, there + glm::vec3(0.02f, 0.1f, 0.0f)};
    };
    stage.Who().WalkTo(to, 1.2f);
    float fastest = 0.0f;
    float sharpest = 0.0f;
    float through = 10.0f;
    glm::vec3 last = stage.Who().Feet().translation;
    glm::vec3 faced = stage.Faces();
    float time = 0.0f;
    for (; stage.Who().Walks() && time < 20.0f; time += kFrame) {
        stage.Step();
        const glm::vec3 now = stage.Who().Feet().translation;
        fastest = std::max(fastest, glm::distance(now, last) / kFrame);
        sharpest = std::max(sharpest, std::acos(std::min(glm::dot(stage.Faces(), faced), 1.0f)) / kFrame);
        through = std::min(through, Off(now, {0.0f, 0.0f, -4.0f}));
        last = now;
        faced = stage.Faces();
        EXPECT_NEAR(now.y, 0.0f, 0.01f);
    }
    EXPECT_LT(Off(stage.Who().Feet().translation, to), 0.01f);
    EXPECT_GT(through, 0.2f); // The corner is cut, as a walker cuts it.
    EXPECT_NEAR(fastest, 1.2f, 0.05f);
    EXPECT_LT(sharpest, 2.7f);
    EXPECT_GT(glm::dot(stage.Faces(), glm::vec3(1, 0, 0)), 0.97f);
    EXPECT_GT(time, 5.0f);
    EXPECT_LT(time, 8.5f);
    // Then it stands, and where its entity is its feet are.
    stage.Run(0.5f);
    EXPECT_EQ(stage.Body().Current()->name, "idle");
    EXPECT_FALSE(stage.Who().Busy());
    EXPECT_LT(Off(stage.world.Get<ecs::LocalTransform>(stage.entity).translation, to), 0.01f);
}

TEST(ActorTest, TurnsFirstWhenItsWayIsBehindIt) {
    Stage stage;
    stage.Who().WalkTo({0.0f, 0.0f, 3.0f});
    stage.Run(0.5f);
    EXPECT_LT(glm::length(stage.Who().Feet().translation), 0.1f);
    stage.UntilDone(10.0f);
    EXPECT_LT(Off(stage.Who().Feet().translation, {0.0f, 0.0f, 3.0f}), 0.01f);
    EXPECT_GT(stage.Faces().z, 0.99f);
}

TEST(ActorTest, TurnsToWhatItIsToldOnceItHasArrived) {
    Stage stage;
    stage.Who().WalkTo({0.0f, 0.0f, -2.0f});
    stage.Who().TurnTo({.point = {5.0f, 1.0f, -2.0f}});
    stage.Run(1.0f);
    EXPECT_LT(stage.Faces().z, -0.99f);
    stage.UntilDone(10.0f);
    EXPECT_GT(stage.Faces().x, 0.99f);
    EXPECT_LT(Off(stage.Who().Feet().translation, {0.0f, 0.0f, -2.0f}), 0.01f);
}

TEST(ActorTest, TheWayTheModelStandsInTheLevelIsKept) {
    // Half turned, under something that is turned and moved too.
    Stage stage({.translation = {1.0f, 0.0f, 0.0f}, .rotation = glm::angleAxis(1.0f, math::kUp)});
    const ecs::Entity above = stage.world.Create();
    stage.world.Add<ecs::LocalTransform>(
        above, ecs::LocalTransform{{.translation = {2.0f, 0.0f, 0.0f}, .rotation = glm::angleAxis(0.5f, math::kUp)}});
    ASSERT_TRUE(stage.world.SetParent(stage.entity, above).has_value());
    stage.world.Remove<Actor>(stage.entity);
    stage.world.Add<Actor>(stage.entity, *Actor::Make(stage.world, stage.entity, stage.model, {}));
    const glm::vec3 pelvis = stage.Node("pelvis");
    stage.Run(0.2f);
    EXPECT_LT(Off(stage.Node("pelvis"), pelvis), 0.05f);
    EXPECT_GT(glm::dot(stage.Faces(), glm::angleAxis(1.5f, math::kUp) * math::kForward), 0.999f);
}

TEST(ActorTest, PlaysAClipThenStandsAgain) {
    Stage stage;
    ASSERT_TRUE(stage.Who().Play(stage.world, {.clip = "bow"}));
    stage.Run(0.5f);
    EXPECT_EQ(stage.Body().Current()->name, "bow");
    EXPECT_TRUE(stage.Who().Busy());
    EXPECT_NEAR(stage.UntilDone(5.0f), 0.2f, 0.1f); // It blends out of its end.
    EXPECT_EQ(stage.Body().Current()->name, "idle");
    EXPECT_FALSE(stage.Who().Play(stage.world, {.clip = "fly"}));
    // Held, until told otherwise.
    ASSERT_TRUE(stage.Who().Play(stage.world, {.clip = "bow", .hold = true}));
    stage.Run(3.0f);
    EXPECT_EQ(stage.Body().Current()->name, "bow");
    EXPECT_FALSE(stage.Who().Busy());
    ASSERT_TRUE(stage.Who().Play(stage.world, {}));
    stage.Run(0.1f);
    EXPECT_EQ(stage.Body().Current()->name, "idle");
}

TEST(ActorTest, AClipThatGoesSomewhereTakesItAlong) {
    Stage stage({.rotation = glm::angleAxis(glm::half_pi<float>(), math::kUp)});
    ASSERT_TRUE(stage.Who().Play(stage.world, {.clip = "step", .blend = 0.1f, .hold = true}));
    stage.Run(1.5f);
    EXPECT_NEAR(stage.Who().Feet().translation.x, -0.8f, 0.05f);
}

TEST(ActorTest, ActsFromTheWaistUpAsItWalks) {
    Stage stage;
    stage.Run(0.3f);
    const float hangs = stage.Node("hand_r").y;
    stage.Who().WalkTo({0.0f, 0.0f, -6.0f});
    stage.Run(1.0f);
    ASSERT_TRUE(stage.Who().Play(stage.world, {.clip = "wave", .upper = true, .hold = true}));
    stage.Run(1.5f);
    EXPECT_EQ(stage.Body().Current()->name, "walk");
    EXPECT_GT(stage.Node("hand_r").y, hangs + 0.15f);
    EXPECT_LT(stage.Node("hand_l").y, hangs + 0.1f);
    ASSERT_TRUE(stage.Who().Play(stage.world, {}));
    stage.Run(0.6f);
    EXPECT_LT(stage.Node("hand_r").y, hangs + 0.1f);
}

TEST(ActorTest, LooksAtSomethingWithoutTurningItsBody) {
    Stage stage;
    const ecs::Entity lamp = stage.world.Create();
    stage.world.Add<ecs::LocalTransform>(lamp, ecs::LocalTransform{{.translation = {2.0f, 1.6f, -2.0f}}});
    stage.Who().LookAt(scene::Aim{.entity = lamp});
    stage.Run(0.1f);
    EXPECT_LT(stage.HeadFaces().x, 0.25f); // A head takes its time; eyes do not.
    stage.Run(1.5f);
    EXPECT_GT(stage.HeadFaces().x, 0.4f);
    EXPECT_LT(stage.HeadFaces().x, 0.72f);
    EXPECT_LT(stage.Faces().z, -0.999f);
    EXPECT_FALSE(stage.Who().Busy());
    stage.Who().LookAt(std::nullopt);
    stage.Run(2.0f);
    EXPECT_NEAR(stage.HeadFaces().x, 0.0f, 0.06f);
}

TEST(ActorTest, AHeadTurnsOnceHoweverFewTheFrames) {
    Stage stage;
    stage.frame = 1.0f / 6.0f;
    stage.Step();
    stage.Who().LookAt(scene::Aim{.point = {1.5f, 3.5f, -2.0f}});
    glm::vec3 last = stage.HeadFaces();
    for (int count = 0; count < 24; ++count) {
        stage.Step();
        const glm::vec3 now = stage.HeadFaces();
        EXPECT_GT(now.y, last.y - 0.01f);
        EXPECT_GT(now.x, last.x - 0.01f);
        last = now;
    }
    EXPECT_GT(last.y, 0.3f);
}

TEST(ActorTest, LooksAtTheHeadOfAnotherWhoActs) {
    Stage stage({.translation = {0.0f, 0.0f, -2.0f}});
    // Themselves, as another sees them: the head, and not the feet where the entity is.
    EXPECT_NEAR(stage.Who().Head().y, 1.6f, 0.15f);
    stage.Who().LookAt(scene::Aim{.entity = stage.entity});
    stage.Run(1.0f);
    EXPECT_NEAR(stage.HeadFaces().y, 0.0f, 0.06f);
    // A point near their feet.
    stage.Who().LookAt(scene::Aim{.point = {0.0f, 0.0f, -4.0f}});
    stage.Run(1.5f);
    EXPECT_LT(stage.HeadFaces().y, -0.3f);
}

TEST(ActorTest, TakesAThingCarriesItAndPutsItDown) {
    Stage stage;
    const ecs::Entity cup = stage.world.Create();
    const glm::vec3 table(0.2f, 1.05f, -0.42f);
    stage.world.Add<ecs::LocalTransform>(
        cup, ecs::LocalTransform{{.translation = table, .rotation = glm::angleAxis(0.3f, math::kUp)}});
    stage.Run(0.3f);
    stage.Who().Take(Actor::Hand::Right, cup, 0.6f);
    stage.Run(0.5f);
    EXPECT_EQ(stage.world.Get<ecs::LocalTransform>(cup).translation, table);
    EXPECT_TRUE(stage.Who().Busy());
    stage.Run(0.2f);
    EXPECT_EQ(stage.Who().Holds(Actor::Hand::Right), cup);
    EXPECT_TRUE(stage.Who().Holds(Actor::Hand::Left).IsNull());
    stage.Run(0.8f);
    // Then it goes with the hand, in the palm of a hand that has closed.
    const auto inHand = [&] {
        return glm::distance(stage.world.Get<ecs::LocalTransform>(cup).translation, stage.Node("hand_r"));
    };
    EXPECT_LT(inHand(), 0.16f);
    EXPECT_LT(glm::distance(stage.Node("middle_03_r"), stage.Node("hand_r")), 0.135f);
    EXPECT_GT(glm::distance(stage.Node("middle_03_l"), stage.Node("hand_l")), 0.15f);
    stage.Who().WalkTo({0.0f, 0.0f, -2.0f});
    stage.UntilDone(10.0f);
    EXPECT_LT(inHand(), 0.16f);
    const glm::vec3 shelf(0.25f, 1.1f, -2.4f);
    stage.Who().Put(Actor::Hand::Right, shelf, 0.6f);
    float fastest = 0.0f;
    glm::vec3 last = stage.world.Get<ecs::LocalTransform>(cup).translation;
    for (float time = 0.0f; time < 0.8f; time += kFrame) {
        stage.Step();
        const glm::vec3 now = stage.world.Get<ecs::LocalTransform>(cup).translation;
        fastest = std::max(fastest, glm::distance(now, last) / kFrame);
        last = now;
    }
    EXPECT_LT(fastest, 3.0f); // It is carried there, and does not jump.
    EXPECT_LT(glm::distance(last, shelf), 1e-4f);
    EXPECT_TRUE(stage.Who().Holds(Actor::Hand::Right).IsNull());
    EXPECT_NEAR(glm::angle(stage.world.Get<ecs::LocalTransform>(cup).rotation), 0.3f, 0.02f);
    stage.Run(1.0f);
    EXPECT_FALSE(stage.Who().Busy());
    EXPECT_EQ(stage.world.Get<ecs::LocalTransform>(cup).translation, last);
}

TEST(ActorTest, SkippedItIsWhereItWouldHaveBeen) {
    Stage stage;
    const ecs::Entity cup = stage.world.Create();
    stage.world.Add<ecs::LocalTransform>(cup, ecs::LocalTransform{{.translation = {0.2f, 1.0f, -0.4f}}});
    stage.Who().Take(Actor::Hand::Left, cup);
    stage.Run(1.0f);
    stage.Who().WalkTo({0.0f, 0.0f, -5.0f});
    stage.Who().TurnTo({.point = {4.0f, 0.0f, -5.0f}});
    stage.Who().Say(nullptr, 10.0f);
    stage.Who().Put(Actor::Hand::Left, {1.0f, 0.5f, -5.0f});
    stage.Run(0.2f);
    stage.Who().Finish(stage.world, stage.around);
    EXPECT_FALSE(stage.Who().Busy());
    EXPECT_EQ(stage.Who().Feet().translation, glm::vec3(0.0f, 0.0f, -5.0f));
    EXPECT_GT(stage.Faces().x, 0.999f);
    EXPECT_EQ(stage.world.Get<ecs::LocalTransform>(cup).translation, glm::vec3(1.0f, 0.5f, -5.0f));
    EXPECT_TRUE(stage.Who().Holds(Actor::Hand::Left).IsNull());
}

TEST(ActorTest, ActsAgainWithTheLayersOfItsFirstTime) {
    Stage stage;
    const std::size_t layers = stage.Body().LayerCount();
    stage.world.Remove<Actor>(stage.entity);
    ASSERT_TRUE(Actor::Make(stage.world, stage.entity, stage.model, {}).has_value());
    EXPECT_EQ(stage.Body().LayerCount(), layers);
}

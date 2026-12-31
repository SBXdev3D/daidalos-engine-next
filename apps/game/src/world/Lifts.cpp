// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/ecs/Transform.hpp>
#include <daidalos/logging/Log.hpp>
#include <daidalos/math/Axes.hpp>
#include <daidalos/math/Transform.hpp>
#include <daidalos/scene/Movers.hpp>

#include <game/world/Lifts.hpp>
#include <game/world/TagValues.hpp>
#include <glm/common.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace game {

using namespace daidalos;

namespace {

/// Seconds its doors take to open or to shut.
constexpr float kDoorsSeconds = 1.4f;
/// Seconds its doors stand open once someone inside has pressed a button.
constexpr float kHurried = 0.8f;
/// Meters around a doorway where someone's feet keep it open: half a body.
constexpr float kBody = 0.32f;

/// The name a door or a button gives of its lift, until they are joined.
struct OfLift {
    std::string name;
};

/// The motor of a lift, a loop heard from it, as loud as it goes fast.
struct LiftMotor {
    audio::VoiceHandle voice;
};

float Smooth(float x) {
    return x * x * (3.0f - (2.0f * x));
}

glm::vec3 DoorAt(const LiftDoor& door, float open) {
    return door.closed + (door.travel * Smooth(open));
}

std::vector<ecs::Entity> LiftsOf(ecs::World& world) {
    std::vector<ecs::Entity> lifts;
    world.Each<Lift>([&lifts](ecs::Entity entity, const Lift&) { lifts.push_back(entity); });
    return lifts;
}

} // namespace

std::optional<std::uint32_t> NextLanding(const std::vector<bool>& calls, std::span<const float> along, float at,
                                         float speed, float acceleration, bool& up) {
    constexpr float kThere = 0.001f;
    // The nearest called one way, past where it can stop.
    const auto nearest = [&](bool towardsLast) {
        const float going = towardsLast ? speed : -speed;
        const float braking = going > 0.0f ? going * going / (2.0f * acceleration) : 0.0f;
        std::optional<std::uint32_t> found;
        float best = std::numeric_limits<float>::max();
        for (std::uint32_t stop = 0; stop < along.size() && stop < calls.size(); ++stop) {
            const float ahead = towardsLast ? along[stop] - at : at - along[stop];
            // A little short of the braking way: it goes there already, and is braking for it.
            if (calls[stop] && ahead > -kThere && ahead >= (braking * 0.9f) - kThere && ahead < best) {
                best = ahead;
                found = stop;
            }
        }
        return found;
    };
    if (const std::optional<std::uint32_t> on = nearest(up)) {
        return on;
    }
    if (const std::optional<std::uint32_t> back = nearest(!up)) {
        up = !up;
        return back;
    }
    return std::nullopt;
}

LiftAnswer PressLiftButton(ecs::World& world, ecs::Entity entity, const Carrier& carrier,
                           const scene::PowerCircuits& power) {
    const LiftButton& button = world.Get<LiftButton>(entity);
    Lift* lift = world.IsAlive(button.lift) ? world.TryGet<Lift>(button.lift) : nullptr;
    if (lift == nullptr || (!lift->circuit.empty() && !power.IsOn(lift->circuit))) {
        return LiftAnswer::NoPower;
    }
    if (!lift->key.empty() && !Meets(carrier, LockItem(lift->key))) {
        return LiftAnswer::Locked;
    }
    const scene::Mover& mover = world.Get<scene::Mover>(button.lift);
    scene::MoverState& state = world.Get<scene::MoverState>(button.lift);
    std::uint32_t stop = button.stop.value_or(0);
    if (!button.stop.has_value()) {
        // The next landing, or the one behind it at the end of its way.
        const std::vector<float> along = scene::StopsAlong(mover);
        const std::uint32_t last = scene::StopCount(mover) - 1;
        std::uint32_t here = 0;
        for (std::uint32_t index = 0; index <= last; ++index) {
            if (std::abs(along[index] - state.along) < std::abs(along[here] - state.along)) {
                here = index;
            }
        }
        stop = (lift->up && here < last) || here == 0 ? std::min(here + 1, last) : here - 1;
    }
    if (stop < lift->calls.size()) {
        lift->calls[stop] = true;
    }
    lift->hurried = lift->hurried || button.inside;
    // One that a sequence halted goes on for who presses: no one is left between two floors.
    state.halted = state.halted && lift->cut;
    return LiftAnswer::Called;
}

namespace {

/// Whether someone, or something with no room, is where a lift's doors close.
bool InTheWay(const ecs::World& world, const physics::PhysicsWorld& physics, std::span<const ecs::Entity> doors,
              std::span<const glm::vec3> standing, float next) {
    std::vector<physics::KinematicMove> moves;
    for (const ecs::Entity entity : doors) {
        const LiftDoor& door = world.Get<LiftDoor>(entity);
        // Its place when shut, through its parents, and then where it is about to be.
        math::Transform local = world.Get<ecs::LocalTransform>(entity);
        glm::mat4 above(1.0f);
        if (const ecs::Entity parent = world.Parent(entity); !parent.IsNull()) {
            above = math::ToMatrix(scene::WorldPose(world, parent));
        }
        local.translation = door.closed;
        const glm::mat4 back = glm::inverse(above * math::ToMatrix(local));
        for (const glm::vec3& feet : standing) {
            const glm::vec3 at(back * glm::vec4(feet, 1.0f));
            if (at.x > door.low.x - kBody && at.x < door.high.x + kBody && at.z > door.low.z - kBody &&
                at.z < door.high.z + kBody && at.y > door.low.y - 0.5f && at.y < door.high.y) {
                return true;
            }
        }
        local.translation = DoorAt(door, next);
        const auto add = [&](ecs::Entity solid, const glm::mat4& placed) {
            const scene::KinematicBody* body = world.TryGet<scene::KinematicBody>(solid);
            if (body != nullptr) {
                const glm::mat3 axes(glm::normalize(glm::vec3(placed[0])), glm::normalize(glm::vec3(placed[1])),
                                     glm::normalize(glm::vec3(placed[2])));
                moves.push_back({body->id, glm::vec3(placed[3]), glm::quat_cast(axes)});
            }
        };
        std::vector<std::pair<ecs::Entity, glm::mat4>> stack{{entity, above * math::ToMatrix(local)}};
        while (!stack.empty()) {
            const auto [solid, placed] = stack.back();
            stack.pop_back();
            add(solid, placed);
            for (ecs::Entity child = world.FirstChild(solid); !child.IsNull(); child = world.NextSibling(child)) {
                stack.emplace_back(child, placed * math::ToMatrix(world.Get<ecs::LocalTransform>(child)));
            }
        }
    }
    return physics.Crushed(moves).IsValid();
}

/// A lift that stands at a landing: its doors, and whether it may go. Returns the landing it goes to, once it goes.
std::optional<std::uint32_t> Stand(ecs::World& world, const physics::PhysicsWorld& physics, ecs::Entity entity,
                                   std::uint32_t here, std::span<const ecs::Entity> doors, bool powered,
                                   std::span<const glm::vec3> standing, float step, std::vector<LiftEvent>& events) {
    Lift& lift = world.Get<Lift>(entity);
    scene::MoverState& state = world.Get<scene::MoverState>(entity);
    if (lift.riding) {
        lift.riding = false;
        lift.turnedBack = false;
        lift.calls[here] = true;
        lift.hurried = false;
        events.push_back({LiftEvent::Kind::Arrived, entity});
    }
    if (!powered) {
        // Its doors stay as they are.
        state.held = true;
        return std::nullopt;
    }
    // A sequence's ride is a call as any other (ADR-0218).
    if (const std::optional<std::uint32_t> sent = std::exchange(state.to, std::nullopt); sent.has_value()) {
        lift.calls[*sent] = true;
    }
    const auto open = [&] {
        if (!lift.opening && lift.hasDoors) {
            events.push_back({LiftEvent::Kind::DoorsOpen, entity});
        }
        lift.opening = true;
        lift.stood = 0.0f;
    };
    if (lift.calls[here]) {
        lift.calls[here] = false;
        open();
    }
    std::optional<std::uint32_t> next =
        NextLanding(lift.calls, scene::StopsAlong(world.Get<scene::Mover>(entity)), state.along, 0.0f, 1.0f, lift.up);
    if (!lift.hasDoors) {
        // A platform waits for no doors, but gives who rides the time to step off before it goes on.
        lift.stood += step;
        if (lift.opening && next.has_value() && lift.stood < (lift.hurried ? kHurried : lift.wait)) {
            next.reset();
        }
        lift.opening = lift.opening && !next.has_value() && lift.stood < lift.wait;
        state.held = !next.has_value();
        return next;
    }
    const float change = step / kDoorsSeconds;
    if (lift.opening) {
        lift.open = std::min(lift.open + change, 1.0f);
        if (lift.open >= 1.0f) {
            lift.stood += step;
            const bool leaves = next.has_value() && lift.hurried;
            if (lift.stood >= (leaves ? std::min(kHurried, lift.wait) : lift.wait) &&
                !InTheWay(world, physics, doors, standing, 1.0f - change)) {
                lift.opening = false;
                events.push_back({LiftEvent::Kind::DoorsClose, entity});
            }
        }
    } else if (lift.open > 0.0f) {
        const float less = std::max(lift.open - change, 0.0f);
        if (InTheWay(world, physics, doors, standing, less)) {
            open();
        } else {
            lift.open = less;
        }
    }
    const bool shut = !lift.opening && lift.open <= 0.0f;
    state.held = !shut || !next.has_value();
    return shut ? next : std::nullopt;
}

void StepLift(ecs::World& world, const physics::PhysicsWorld& physics, ecs::Entity entity,
              const scene::PowerCircuits& power, std::span<const glm::vec3> standing, float step,
              std::vector<LiftEvent>& events) {
    Lift& lift = world.Get<Lift>(entity);
    const scene::Mover& mover = world.Get<scene::Mover>(entity);
    scene::MoverState& state = world.Get<scene::MoverState>(entity);
    const bool powered = lift.circuit.empty() || power.IsOn(lift.circuit);
    const std::optional<std::uint32_t> here = state.blocked ? std::nullopt : scene::StopStoodAt(mover, state);
    // The doors open where it stands: the car's own, and that landing's.
    std::vector<ecs::Entity> doors;
    world.Each<LiftDoor>([&](ecs::Entity leaf, const LiftDoor& door) {
        if (door.lift == entity && (!door.stop.has_value() || door.stop == here)) {
            doors.push_back(leaf);
        }
    });
    if (here.has_value() && !(state.to.has_value() && !state.held && lift.riding)) {
        lift.cut = false;
        const std::optional<std::uint32_t> next =
            Stand(world, physics, entity, *here, doors, powered, standing, step, events);
        if (next.has_value()) {
            scene::SendMover(world, entity, *next);
            lift.riding = true;
            lift.hurried = false;
            events.push_back({LiftEvent::Kind::Left, entity});
        }
    } else if (!powered) {
        // Between two landings, in the dark, until there is power again.
        if (!state.halted) {
            scene::HaltMover(world, entity);
            lift.cut = true;
        }
    } else if (state.blocked) {
        if (!lift.turnedBack) {
            // It goes back to the landing it left, and opens: no one is shut in.
            lift.turnedBack = true;
            std::fill(lift.calls.begin(), lift.calls.end(), false);
            events.push_back({LiftEvent::Kind::Blocked, entity});
        }
    } else if (std::exchange(lift.cut, false) || (!state.halted && !lift.turnedBack)) {
        lift.riding = true;
        // Where a sequence sent it on its way is one more call.
        if (state.to.has_value()) {
            lift.calls[*state.to] = true;
        }
        const std::vector<float> along = scene::StopsAlong(mover);
        std::optional<std::uint32_t> next =
            NextLanding(lift.calls, along, state.along, state.speed, mover.acceleration, lift.up);
        if (!next.has_value() && !state.to.has_value()) {
            // Halted with nowhere to go: the nearest landing.
            next = 0;
            for (std::uint32_t stop = 1; stop < along.size(); ++stop) {
                if (std::abs(along[stop] - state.along) < std::abs(along[*next] - state.along)) {
                    next = stop;
                }
            }
        }
        if (next.has_value() && next != state.to) {
            scene::SendMover(world, entity, *next);
        }
    }
    for (const ecs::Entity leaf : doors) {
        world.Get<ecs::LocalTransform>(leaf).translation = DoorAt(world.Get<LiftDoor>(leaf), lift.open);
    }
}

} // namespace

void StepLifts(ecs::World& world, const physics::PhysicsWorld& physics, const scene::PowerCircuits& power,
               std::span<const glm::vec3> standing, float step, std::vector<LiftEvent>& events) {
    for (const ecs::Entity lift : LiftsOf(world)) {
        StepLift(world, physics, lift, power, standing, step, events);
    }
    // A button's lamp is lit while its call waits.
    world.Each<LiftButton, scene::Light>([&world](ecs::Entity, const LiftButton& button, scene::Light& lamp) {
        const Lift* lift = world.IsAlive(button.lift) ? world.TryGet<Lift>(button.lift) : nullptr;
        lamp.enabled = lift != nullptr && button.stop.has_value() && *button.stop < lift->calls.size() &&
                       lift->calls[*button.stop];
    });
}

/// What a lift's own sounds fill (ADR-0234): its floor and its car, around its place, so that they are around who
/// rides it. Its place alone if it has no body.
std::vector<audio::SoundBox> FilledBy(scene::Scene& scene, ecs::Entity lift) {
    const auto bounds = scene::CarriedBounds(scene.World(), scene.Physics(), lift);
    if (!bounds.has_value()) {
        return {};
    }
    const glm::vec3 place = scene::WorldPose(scene.World(), lift).translation;
    return {{.center = (0.5f * (bounds->first + bounds->second)) - place, .size = bounds->second - bounds->first}};
}

LiftSounds LoadLiftSounds(scene::Scene& scene, std::string_view directory) {
    const auto load = [&](std::string_view name) {
        core::Result<audio::ClipHandle> clip = scene.Sounds().Load(std::string(directory) + std::string(name));
        if (!clip) {
            DAI_LOG_WARNING("game", "{}", core::Format(clip.error()));
            return audio::ClipHandle{};
        }
        return *clip;
    };
    return {.motor = load("Lifts/motor.wav"),
            .stop = load("Lifts/stop.wav"),
            .chime = load("Lifts/chime.wav"),
            .button = load("Lifts/button.wav"),
            .doorStart = load("door_start.wav")};
}

void UpdateLifts(scene::Scene& scene, ecs::Entity listener, std::span<const glm::vec3> standing, float step) {
    ecs::World& world = scene.World();
    std::vector<LiftEvent> events;
    StepLifts(world, scene.Physics(), scene.Power(), standing, step, events);
    const LiftSounds* sounds = world.TryGet<LiftSounds>(listener);
    for (const LiftEvent& event : events) {
        const glm::vec3 place = scene::WorldPose(world, event.lift).translation + math::kUp;
        const auto say = [&](std::string_view caption) {
            scene.ShowCaption({.text = std::string(caption), .seconds = 2.0f, .position = place, .reach = 15.0f});
        };
        const auto play = [&](audio::ClipHandle LiftSounds::* clip, float volume) {
            if (sounds != nullptr && sounds->*clip) {
                scene.Sounds().Play(
                    sounds->*clip,
                    {.position = place - math::kUp, .volume = volume, .area = FilledBy(scene, event.lift)});
            }
        };
        switch (event.kind) {
        case LiftEvent::Kind::Left:
            say("caption.lift_moves");
            break;
        case LiftEvent::Kind::Arrived:
            play(&LiftSounds::stop, 0.7f);
            play(&LiftSounds::chime, 0.35f);
            say("caption.lift_arrives");
            break;
        case LiftEvent::Kind::Blocked:
            play(&LiftSounds::stop, 0.9f);
            break;
        case LiftEvent::Kind::DoorsOpen:
        case LiftEvent::Kind::DoorsClose:
            play(&LiftSounds::doorStart, 0.5f);
            break;
        }
    }
    if (sounds == nullptr || !sounds->motor) {
        return;
    }
    for (const ecs::Entity lift : LiftsOf(world)) {
        const glm::vec3 place = scene::WorldPose(world, lift).translation;
        const float share = std::abs(world.Get<scene::MoverState>(lift).speed) / world.Get<scene::Mover>(lift).speed;
        const float volume = 0.6f * std::sqrt(std::min(share, 1.0f));
        LiftMotor& motor = world.Has<LiftMotor>(lift) ? world.Get<LiftMotor>(lift) : world.Add<LiftMotor>(lift);
        if (volume <= 0.0f) {
            scene.Sounds().Stop(std::exchange(motor.voice, {}));
        } else if (!scene.Sounds().IsPlaying(motor.voice)) {
            motor.voice = scene.Sounds().Play(
                sounds->motor, {.position = place, .volume = volume, .loop = true, .area = FilledBy(scene, lift)});
        } else {
            scene.Sounds().SetPosition(motor.voice, place);
            scene.Sounds().SetVolume(motor.voice, volume);
        }
    }
}

bool AddLiftPart(ecs::World& world, ecs::Entity entity, const scene::Tags& tags) {
    const auto stop = [&tags]() -> std::optional<std::uint32_t> {
        return tags.Value("stop").empty() ? std::nullopt : std::optional(Number(tags, "stop", std::uint32_t{0}));
    };
    if (tags.kind == "lift") {
        const scene::Mover* mover = world.TryGet<scene::Mover>(entity);
        if (mover == nullptr) {
            DAI_LOG_WARNING("game", "A lift has no mover: it stays where it is");
            return true;
        }
        world.Add<Lift>(entity, Lift{.circuit = std::string(tags.Value("power")),
                                     .key = std::string(tags.Value("key")),
                                     .wait = Number(tags, "wait", 4.0f),
                                     .calls = std::vector<bool>(scene::StopCount(*mover), false)});
        // It goes where it is called, and is not a mover that goes by itself.
        world.Get<scene::Mover>(entity).cycle = false;
    } else if (tags.kind == "lift_door") {
        LiftDoor door{.stop = stop(),
                      .closed = world.Get<ecs::LocalTransform>(entity).translation,
                      .travel = Vector(tags, "travel")};
        // The box of what it is made of, which hangs from it.
        glm::vec3 low(std::numeric_limits<float>::max());
        glm::vec3 high(std::numeric_limits<float>::lowest());
        std::vector<std::pair<ecs::Entity, glm::mat4>> stack{{entity, glm::mat4(1.0f)}};
        while (!stack.empty()) {
            const auto [part, placed] = stack.back();
            stack.pop_back();
            if (const scene::CarriedMesh* mesh = world.TryGet<scene::CarriedMesh>(part)) {
                for (const glm::vec3& position : mesh->positions) {
                    const glm::vec3 at = math::TransformPoint(placed, position);
                    low = glm::min(low, at);
                    high = glm::max(high, at);
                }
            }
            for (ecs::Entity child = world.FirstChild(part); !child.IsNull(); child = world.NextSibling(child)) {
                stack.emplace_back(child, placed * math::ToMatrix(world.Get<ecs::LocalTransform>(child)));
            }
        }
        if (low.x <= high.x) {
            door.low = low;
            door.high = high;
        }
        world.Add<LiftDoor>(entity, door);
        world.Add<OfLift>(entity, OfLift{std::string(tags.Value("lift"))});
        if (!world.Has<scene::BetweenSteps>(entity)) {
            const math::Transform& at = world.Get<ecs::LocalTransform>(entity);
            world.Add<scene::BetweenSteps>(entity, scene::BetweenSteps{at, at});
        }
    } else if (tags.kind == "lift_button") {
        world.Add<LiftButton>(entity, LiftButton{.stop = stop(), .label = std::string(tags.Value("label"))});
        world.Add<OfLift>(entity, OfLift{std::string(tags.Value("lift"))});
    } else {
        return false;
    }
    return true;
}

void JoinLifts(ecs::World& world) {
    // The lift that carries it, or the one it names.
    const auto liftOf = [&world](ecs::Entity entity) {
        if (const ecs::Entity carried = scene::MoverOf(world, entity); !carried.IsNull() && world.Has<Lift>(carried)) {
            return carried;
        }
        const std::string& wanted = world.Get<OfLift>(entity).name;
        ecs::Entity found;
        world.Each<Lift, scene::NodeName>([&](ecs::Entity lift, const Lift&, const scene::NodeName& name) {
            if (found.IsNull() && name.value == wanted) {
                found = lift;
            }
        });
        if (found.IsNull()) {
            DAI_LOG_WARNING("game", "A lift's door or button names the lift '{}', which the level has not", wanted);
        }
        return found;
    };
    world.Each<LiftDoor>([&](ecs::Entity entity, LiftDoor& door) {
        door.lift = liftOf(entity);
        if (!door.lift.IsNull()) {
            world.Get<Lift>(door.lift).hasDoors = true;
        }
    });
    world.Each<LiftButton>([&](ecs::Entity entity, LiftButton& button) {
        button.lift = liftOf(entity);
        button.inside = !button.lift.IsNull() && world.IsDescendantOf(entity, button.lift);
        if (!button.lift.IsNull() && button.stop.value_or(0) >= world.Get<Lift>(button.lift).calls.size()) {
            DAI_LOG_WARNING("game", "A lift's button goes to its stop {}, which it has not", *button.stop);
        }
    });
}

std::vector<glm::vec3> LiftLandings(ecs::World& world) {
    std::vector<glm::vec3> places;
    for (const ecs::Entity lift : LiftsOf(world)) {
        const scene::Mover& mover = *world.TryGet<scene::Mover>(lift);
        const math::Transform& home = world.TryGet<scene::MoverState>(lift)->home;
        const ecs::Entity parent = world.Parent(lift);
        const glm::mat4 above = parent.IsNull() ? glm::mat4(1.0f) : math::ToMatrix(scene::WorldPose(world, parent));
        for (const float along : scene::StopsAlong(mover)) {
            places.push_back(math::TransformPoint(above, scene::MoverAt(mover, home, along).translation));
        }
    }
    return places;
}

void SaveLift(const Lift& lift, const std::string& prefix, scene::SaveData& data) {
    std::string calls;
    for (const bool call : lift.calls) {
        calls += call ? '1' : '0';
    }
    data.Put(prefix + ".calls", calls);
    data.Put(prefix + ".up", lift.up);
    data.Put(prefix + ".open", static_cast<double>(lift.open));
    data.Put(prefix + ".opening", lift.opening);
    data.Put(prefix + ".riding", lift.riding);
    data.Put(prefix + ".cut", lift.cut);
}

void LoadLift(Lift& lift, const std::string& prefix, const scene::SaveData& data) {
    const std::string calls = data.Text(prefix + ".calls").value_or(std::string{});
    for (std::size_t stop = 0; stop < lift.calls.size(); ++stop) {
        lift.calls[stop] = stop < calls.size() && calls[stop] == '1';
    }
    lift.up = data.Flag(prefix + ".up").value_or(true);
    lift.open = std::clamp(static_cast<float>(data.Number(prefix + ".open").value_or(0.0)), 0.0f, 1.0f);
    lift.opening = data.Flag(prefix + ".opening").value_or(false);
    lift.riding = data.Flag(prefix + ".riding").value_or(false);
    // One that was going back goes to the nearest landing.
    lift.turnedBack = false;
    lift.cut = data.Flag(prefix + ".cut").value_or(false);
    lift.stood = 0.0f;
    lift.hurried = false;
}

} // namespace game

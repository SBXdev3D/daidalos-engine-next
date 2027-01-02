// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/scene/Sequence.hpp>

#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>

#include <simdjson.h>

#include <algorithm>
#include <cmath>
#include <format>

#include "JsonTree.hpp"

namespace daidalos::scene {

namespace {

constexpr std::string_view kModule = "scene";
using Element = simdjson::dom::element;

// What a cue's object holds, read with the cue's name in errors.
class Reader {
public:
    Reader(std::string_view sequence, std::string_view cue, simdjson::dom::object object)
        : m_sequence(sequence), m_cue(cue), m_object(object) {}

    [[nodiscard]] tl::unexpected<core::Error> Invalid(std::string_view key, std::string_view what) const {
        return core::MakeError(core::ErrorCode::ParseError, kModule,
                               std::format("{}: {} \"{}\" {}", m_sequence, m_cue, key, what));
    }
    // Every key must be known.
    [[nodiscard]] core::Result<void> Only(std::initializer_list<std::string_view> keys) const {
        for (const auto field : m_object) {
            if (std::ranges::find(keys, field.key) == keys.end()) {
                return Invalid(field.key, "is not a known key");
            }
        }
        return {};
    }
    core::Result<void> Number(std::string_view key, float& out) const {
        Element value;
        if (m_object[key].get(value) != simdjson::SUCCESS) {
            return {};
        }
        double number = 0.0;
        if (value.get_double().get(number) != simdjson::SUCCESS || !detail::Fits(number)) {
            return Invalid(key, "must be a number");
        }
        out = static_cast<float>(number);
        return {};
    }
    core::Result<void> Text(std::string_view key, std::string& out, bool required = false) const {
        Element value;
        if (m_object[key].get(value) != simdjson::SUCCESS) {
            return required ? core::Result<void>(Invalid(key, "is missing")) : core::Result<void>{};
        }
        std::string_view text;
        if (value.get_string().get(text) != simdjson::SUCCESS) {
            return Invalid(key, "must be a string");
        }
        out = std::string(text);
        return {};
    }
    core::Result<void> Flag(std::string_view key, bool& out) const {
        Element value;
        if (m_object[key].get(value) != simdjson::SUCCESS) {
            return {};
        }
        if (value.get_bool().get(out) != simdjson::SUCCESS) {
            return Invalid(key, "must be true or false");
        }
        return {};
    }
    core::Result<void> Vector(std::string_view key, glm::vec3& out, bool required = false) const {
        Element value;
        if (m_object[key].get(value) != simdjson::SUCCESS) {
            return required ? core::Result<void>(Invalid(key, "is missing")) : core::Result<void>{};
        }
        simdjson::dom::array array;
        if (value.get_array().get(array) != simdjson::SUCCESS || array.size() != 3) {
            return Invalid(key, "must be a list of 3 numbers");
        }
        int index = 0;
        for (Element item : array) {
            double number = 0.0;
            if (item.get_double().get(number) != simdjson::SUCCESS || !detail::Fits(number)) {
                return Invalid(key, "must be a list of 3 numbers");
            }
            out[index++] = static_cast<float>(number);
        }
        return {};
    }
    [[nodiscard]] simdjson::dom::object Object() const { return m_object; }

private:
    std::string_view m_sequence;
    std::string_view m_cue;
    simdjson::dom::object m_object;
};

core::Result<Cue> ReadCue(std::string_view sequence, simdjson::dom::object cueObject, std::size_t index) {
    Cue cue;
    std::string_view kind;
    simdjson::dom::object body;
    bool hasEvent = false;
    for (const auto field : cueObject) {
        if (field.key == "at") {
            double at = 0.0;
            if (field.value.get_double().get(at) != simdjson::SUCCESS || at < 0.0 || !detail::Fits(at)) {
                return core::MakeError(
                    core::ErrorCode::ParseError, kModule,
                    std::format("{}: cue {} \"at\" must be a number of seconds, 0 or more", sequence, index));
            }
            cue.at = static_cast<float>(at);
        } else if (field.key == "event") {
            std::string_view name;
            if (field.value.get_string().get(name) != simdjson::SUCCESS) {
                return core::MakeError(core::ErrorCode::ParseError, kModule,
                                       std::format("{}: cue {} \"event\" must be a name", sequence, index));
            }
            cue.kind = Cue::Kind::Event;
            cue.name = std::string(name);
            hasEvent = true;
        } else if (!kind.empty() || hasEvent || field.value.get_object().get(body) != simdjson::SUCCESS) {
            return core::MakeError(
                core::ErrorCode::ParseError, kModule,
                std::format("{}: cue {} must be its time and one kind, as an object", sequence, index));
        } else {
            kind = field.key;
        }
    }
    if (hasEvent) {
        return cue;
    }
    if (kind.empty()) {
        return core::MakeError(core::ErrorCode::ParseError, kModule,
                               std::format("{}: cue {} has no kind", sequence, index));
    }
    const std::string label = std::format("cue {} ({})", index, kind);
    const Reader reader(sequence, label, body);
    if (kind == "power") {
        cue.kind = Cue::Kind::Power;
        DAI_TRY(reader.Only({"circuit", "on"}));
        DAI_TRY(reader.Text("circuit", cue.name, true));
        DAI_TRY(reader.Flag("on", cue.on));
    } else if (kind == "light" || kind == "visible") {
        cue.kind = kind == "light" ? Cue::Kind::Light : Cue::Kind::Visible;
        DAI_TRY(reader.Only({"entity", "on"}));
        DAI_TRY(reader.Text("entity", cue.name, true));
        DAI_TRY(reader.Flag("on", cue.on));
    } else if (kind == "sound") {
        cue.kind = Cue::Kind::Sound;
        DAI_TRY(reader.Only({"clip", "entity", "volume", "ducking", "caption"}));
        DAI_TRY(reader.Text("clip", cue.path, true));
        DAI_TRY(reader.Text("caption", cue.caption));
        DAI_TRY(reader.Text("entity", cue.name));
        DAI_TRY(reader.Number("volume", cue.volume));
        DAI_TRY(reader.Number("ducking", cue.ducking));
    } else if (kind == "subtitle") {
        cue.kind = Cue::Kind::Subtitle;
        DAI_TRY(reader.Only({"text", "speaker", "seconds"}));
        DAI_TRY(reader.Text("text", cue.caption, true));
        DAI_TRY(reader.Text("speaker", cue.name, true));
        cue.seconds = 3.0f;
        DAI_TRY(reader.Number("seconds", cue.seconds));
    } else if (kind == "particles") {
        cue.kind = Cue::Kind::Particles;
        DAI_TRY(reader.Only({"effect", "entity", "count"}));
        DAI_TRY(reader.Text("effect", cue.path, true));
        DAI_TRY(reader.Text("entity", cue.name, true));
        float count = 1.0f;
        DAI_TRY(reader.Number("count", count));
        cue.count = static_cast<std::uint32_t>(std::clamp(count, 1.0f, 1e6f));
    } else if (kind == "move") {
        cue.kind = Cue::Kind::Move;
        DAI_TRY(reader.Only({"entity", "to", "seconds"}));
        DAI_TRY(reader.Text("entity", cue.name, true));
        DAI_TRY(reader.Vector("to", cue.position, true));
        DAI_TRY(reader.Number("seconds", cue.seconds));
    } else if (kind == "shake") {
        cue.kind = Cue::Kind::Shake;
        DAI_TRY(reader.Only({"strength", "seconds"}));
        cue.strength = 0.5f;
        cue.seconds = 0.5f;
        DAI_TRY(reader.Number("strength", cue.strength));
        DAI_TRY(reader.Number("seconds", cue.seconds));
    } else if (kind == "mix") {
        cue.kind = Cue::Kind::Mix;
        DAI_TRY(reader.Only({"effects", "music", "ambience", "interface", "lowpass", "seconds"}));
        DAI_TRY(reader.Number("effects", cue.mix.buses[0]));
        DAI_TRY(reader.Number("music", cue.mix.buses[1]));
        DAI_TRY(reader.Number("ambience", cue.mix.buses[2]));
        DAI_TRY(reader.Number("interface", cue.mix.buses[3]));
        DAI_TRY(reader.Number("lowpass", cue.mix.lowpass));
        cue.seconds = 0.5f;
        DAI_TRY(reader.Number("seconds", cue.seconds));
    } else if (kind == "fade") {
        cue.kind = Cue::Kind::Fade;
        DAI_TRY(reader.Only({"to", "seconds", "color"}));
        cue.strength = 1.0f;
        cue.seconds = 1.0f;
        DAI_TRY(reader.Number("to", cue.strength));
        DAI_TRY(reader.Number("seconds", cue.seconds));
        DAI_TRY(reader.Vector("color", cue.color));
        if (cue.strength < 0.0f || cue.strength > 1.0f) {
            return reader.Invalid("to", "must be from 0 (clear) to 1 (covered)");
        }
        if (cue.seconds < 0.0f) {
            return reader.Invalid("seconds", "must be 0 or more");
        }
    } else if (kind == "blast") {
        // ADR-0127.
        cue.kind = Cue::Kind::Blast;
        DAI_TRY(reader.Only({"entity", "radius", "strength"}));
        DAI_TRY(reader.Text("entity", cue.name, true));
        cue.radius = 5.0f;
        cue.strength = 300.0f;
        DAI_TRY(reader.Number("radius", cue.radius));
        DAI_TRY(reader.Number("strength", cue.strength));
        if (cue.radius <= 0.0f) {
            return reader.Invalid("radius", "must be more than 0");
        }
        if (cue.strength < 0.0f) {
            return reader.Invalid("strength", "must be 0 or more");
        }
    } else if (kind == "impulse") {
        cue.kind = Cue::Kind::Impulse;
        DAI_TRY(reader.Only({"entity", "impulse", "point"}));
        DAI_TRY(reader.Text("entity", cue.name, true));
        DAI_TRY(reader.Vector("impulse", cue.vector, true));
        DAI_TRY(reader.Vector("point", cue.point));
    } else if (kind == "shot") {
        // ADR-0129: the game fires it, as its own weapon would, and says if it knows no such weapon.
        cue.kind = Cue::Kind::Shot;
        DAI_TRY(reader.Only({"entity", "point", "from", "weapon"}));
        DAI_TRY(reader.Text("entity", cue.name, true));
        DAI_TRY(reader.Vector("point", cue.point));
        DAI_TRY(reader.Vector("from", cue.position, true));
        cue.path = "handgun";
        DAI_TRY(reader.Text("weapon", cue.path));
        if (cue.path.empty()) {
            return reader.Invalid("weapon", "must name a weapon");
        }
    } else if (kind == "ragdoll") {
        // ADR-0132: the entity's model falls from where it stands, moving at this velocity.
        cue.kind = Cue::Kind::Ragdoll;
        DAI_TRY(reader.Only({"entity", "velocity"}));
        DAI_TRY(reader.Text("entity", cue.name, true));
        DAI_TRY(reader.Vector("velocity", cue.vector));
    } else if (kind == "release") {
        cue.kind = Cue::Kind::Release;
        DAI_TRY(reader.Only({"entity"}));
        DAI_TRY(reader.Text("entity", cue.name, true));
    } else if (kind == "ride") {
        // ADR-0218.
        cue.kind = Cue::Kind::Ride;
        DAI_TRY(reader.Only({"entity", "stop", "halt"}));
        DAI_TRY(reader.Text("entity", cue.name, true));
        float stop = -1.0f;
        bool halt = false;
        DAI_TRY(reader.Number("stop", stop));
        DAI_TRY(reader.Flag("halt", halt));
        if (halt == (stop != -1.0f)) {
            return reader.Invalid("stop", "must say where it goes, unless \"halt\" is true");
        }
        if (!halt && (stop < 0.0f || stop > 1e6f || stop != std::floor(stop))) {
            return reader.Invalid("stop",
                                  "must be the place of a stop in the mover's list, 0 where it stands at first");
        }
        cue.on = !halt;
        cue.stop = halt ? 0 : static_cast<std::uint32_t>(stop);
    } else if (kind == "break" || kind == "motor") {
        const bool motor = kind == "motor";
        cue.kind = motor ? Cue::Kind::Motor : Cue::Kind::Break;
        DAI_TRY(motor ? reader.Only({"entity", "joint", "mode", "target", "strength"})
                      : reader.Only({"entity", "joint"}));
        DAI_TRY(reader.Text("entity", cue.name, true));
        float joint = 0.0f;
        DAI_TRY(reader.Number("joint", joint));
        if (joint < 0.0f || joint > 1e6f || joint != std::floor(joint)) {
            return reader.Invalid("joint", "must be the place of a joint in the entity's list, from 0");
        }
        cue.joint = static_cast<std::uint32_t>(joint);
        if (motor) {
            std::string mode = "speed";
            DAI_TRY(reader.Text("mode", mode));
            if (mode == "speed") {
                cue.motor.mode = physics::MotorMode::Speed;
            } else if (mode == "position") {
                cue.motor.mode = physics::MotorMode::Position;
            } else if (mode == "off") {
                cue.motor.mode = physics::MotorMode::Off;
            } else {
                return reader.Invalid("mode", "must be \"speed\", \"position\" or \"off\"");
            }
            DAI_TRY(reader.Number("target", cue.motor.target));
            DAI_TRY(reader.Number("strength", cue.motor.strength));
        }
    } else if (kind == "act") {
        // ADR-0246, as all those of actors.
        cue.kind = Cue::Kind::Act;
        DAI_TRY(reader.Only({"actor", "clip", "blend", "speed", "upper", "loop", "hold"}));
        DAI_TRY(reader.Text("actor", cue.name, true));
        DAI_TRY(reader.Text("clip", cue.path));
        cue.seconds = 0.3f;
        cue.speed = 1.0f;
        DAI_TRY(reader.Number("blend", cue.seconds));
        DAI_TRY(reader.Number("speed", cue.speed));
        DAI_TRY(reader.Flag("upper", cue.upper));
        DAI_TRY(reader.Flag("loop", cue.loop));
        DAI_TRY(reader.Flag("hold", cue.hold));
        if (cue.seconds < 0.0f) {
            return reader.Invalid("blend", "must be 0 or more");
        }
        if (cue.speed <= 0.0f) {
            return reader.Invalid("speed", "must be more than 0");
        }
    } else if (kind == "walk") {
        cue.kind = Cue::Kind::Walk;
        DAI_TRY(reader.Only({"actor", "to", "pace"}));
        DAI_TRY(reader.Text("actor", cue.name, true));
        DAI_TRY(reader.Vector("to", cue.position, true));
        DAI_TRY(reader.Number("pace", cue.speed));
        if (cue.speed < 0.0f) {
            return reader.Invalid("pace", "must be 0 or more");
        }
    } else if (kind == "turn" || kind == "look") {
        const bool turn = kind == "turn";
        cue.kind = turn ? Cue::Kind::Turn : Cue::Kind::Look;
        DAI_TRY(reader.Only({"actor", "at", "to"}));
        DAI_TRY(reader.Text("actor", cue.name, true));
        DAI_TRY(reader.Text("at", cue.target));
        DAI_TRY(reader.Vector("to", cue.position));
        const bool point = body["to"].error() == simdjson::SUCCESS;
        if (point && !cue.target.empty()) {
            return reader.Invalid("to", "cannot be given with \"at\"");
        }
        cue.on = point || !cue.target.empty();
        if (turn && !cue.on) {
            return reader.Invalid("at", "is missing, or \"to\"");
        }
    } else if (kind == "say") {
        cue.kind = Cue::Kind::Say;
        DAI_TRY(reader.Only({"actor", "clip", "text", "speaker", "expression", "volume", "ducking", "seconds"}));
        DAI_TRY(reader.Text("actor", cue.name, true));
        DAI_TRY(reader.Text("clip", cue.path, true));
        DAI_TRY(reader.Text("text", cue.caption));
        DAI_TRY(reader.Text("speaker", cue.target));
        DAI_TRY(reader.Text("expression", cue.expression));
        DAI_TRY(reader.Number("volume", cue.volume));
        DAI_TRY(reader.Number("ducking", cue.ducking));
        cue.seconds = 3.0f;
        DAI_TRY(reader.Number("seconds", cue.seconds));
        if (cue.seconds <= 0.0f) {
            return reader.Invalid("seconds", "must be more than 0");
        }
    } else if (kind == "face") {
        cue.kind = Cue::Kind::Wear;
        DAI_TRY(reader.Only({"actor", "expression", "amount", "seconds"}));
        DAI_TRY(reader.Text("actor", cue.name, true));
        DAI_TRY(reader.Text("expression", cue.expression));
        cue.strength = 1.0f;
        cue.seconds = 0.35f;
        DAI_TRY(reader.Number("amount", cue.strength));
        DAI_TRY(reader.Number("seconds", cue.seconds));
        if (cue.strength < 0.0f || cue.strength > 1.0f) {
            return reader.Invalid("amount", "must be from 0 to 1");
        }
        if (cue.seconds <= 0.0f) {
            return reader.Invalid("seconds", "must be more than 0");
        }
    } else if (kind == "take" || kind == "put") {
        const bool take = kind == "take";
        cue.kind = take ? Cue::Kind::Take : Cue::Kind::Put;
        DAI_TRY(take ? reader.Only({"actor", "thing", "hand", "seconds"})
                     : reader.Only({"actor", "to", "hand", "seconds"}));
        DAI_TRY(reader.Text("actor", cue.name, true));
        if (take) {
            DAI_TRY(reader.Text("thing", cue.target, true));
        } else {
            DAI_TRY(reader.Vector("to", cue.position, true));
        }
        std::string hand = "right";
        DAI_TRY(reader.Text("hand", hand));
        if (hand != "right" && hand != "left") {
            return reader.Invalid("hand", "must be \"left\" or \"right\"");
        }
        cue.left = hand == "left";
        cue.seconds = 0.5f;
        DAI_TRY(reader.Number("seconds", cue.seconds));
        if (cue.seconds <= 0.0f) {
            return reader.Invalid("seconds", "must be more than 0");
        }
    } else if (kind == "camera") {
        cue.kind = Cue::Kind::Camera;
        DAI_TRY(reader.Only({"keys", "path"}));
        std::string path = "eased";
        DAI_TRY(reader.Text("path", path));
        if (path == "smooth") {
            cue.cameraPath = CameraPath::Smooth;
        } else if (path == "steady") {
            cue.cameraPath = CameraPath::Steady;
        } else if (path != "eased") {
            return reader.Invalid("path", "must be \"eased\", \"smooth\" or \"steady\"");
        }
        simdjson::dom::array keys;
        if (body["keys"].get_array().get(keys) != simdjson::SUCCESS || keys.size() == 0) {
            return reader.Invalid("keys", "must be a list of keys");
        }
        std::size_t keyIndex = 0;
        for (Element item : keys) {
            simdjson::dom::object keyObject;
            if (item.get_object().get(keyObject) != simdjson::SUCCESS) {
                return reader.Invalid("keys", "must hold objects");
            }
            const std::string keyLabel = std::format("{} key {}", label, keyIndex++);
            const Reader key(sequence, keyLabel, keyObject);
            DAI_TRY(key.Only({"at", "position", "target", "aperture", "focus"}));
            CameraKey camera;
            DAI_TRY(key.Number("at", camera.at));
            DAI_TRY(key.Vector("position", camera.position, true));
            DAI_TRY(key.Vector("target", camera.target, true));
            DAI_TRY(key.Number("aperture", camera.aperture));
            DAI_TRY(key.Number("focus", camera.focus));
            cue.keys.push_back(camera);
        }
        std::ranges::sort(cue.keys, {}, &CameraKey::at);
    } else {
        return reader.Invalid(kind, "is not a kind of cue");
    }
    return cue;
}

} // namespace

float Sequence::Length() const {
    float length = 0.0f;
    for (const Cue& cue : cues) {
        float end = cue.at + std::max(cue.seconds, 0.0f);
        if (cue.kind == Cue::Kind::Camera && !cue.keys.empty()) {
            end = cue.at + cue.keys.back().at;
        }
        length = std::max(length, end);
    }
    return length;
}

core::Result<Sequence> ParseSequence(std::string_view json, std::string_view name) {
    simdjson::dom::parser parser;
    simdjson::dom::element root;
    if (parser.parse(json.data(), json.size()).get(root) != simdjson::SUCCESS) {
        return core::MakeError(core::ErrorCode::ParseError, kModule, std::format("{}: not valid JSON", name));
    }
    simdjson::dom::object object;
    simdjson::dom::array cues;
    if (root.get_object().get(object) != simdjson::SUCCESS ||
        object["cues"].get_array().get(cues) != simdjson::SUCCESS) {
        return core::MakeError(core::ErrorCode::ParseError, kModule, std::format("{}: needs a list of \"cues\"", name));
    }
    Sequence sequence;
    if (std::string_view comment; object["comment"].get_string().get(comment) == simdjson::SUCCESS) {
        sequence.comment = std::string(comment);
    }
    for (const auto field : object) {
        if (field.key != "cues" && field.key != "comment") {
            return core::MakeError(core::ErrorCode::ParseError, kModule,
                                   std::format("{}: \"{}\" is not a known key", name, field.key));
        }
    }
    std::size_t index = 0;
    for (Element item : cues) {
        simdjson::dom::object cue;
        if (item.get_object().get(cue) != simdjson::SUCCESS) {
            return core::MakeError(core::ErrorCode::ParseError, kModule,
                                   std::format("{}: cue {} must be an object", name, index));
        }
        DAI_TRY_ASSIGN(Cue read, ReadCue(name, cue, index++));
        sequence.cues.push_back(std::move(read));
    }
    std::ranges::stable_sort(sequence.cues, {}, &Cue::at);
    return sequence;
}

std::string_view CueKindName(Cue::Kind kind) {
    switch (kind) {
    case Cue::Kind::Power:
        return "power";
    case Cue::Kind::Light:
        return "light";
    case Cue::Kind::Sound:
        return "sound";
    case Cue::Kind::Particles:
        return "particles";
    case Cue::Kind::Move:
        return "move";
    case Cue::Kind::Visible:
        return "visible";
    case Cue::Kind::Shake:
        return "shake";
    case Cue::Kind::Camera:
        return "camera";
    case Cue::Kind::Mix:
        return "mix";
    case Cue::Kind::Event:
        return "event";
    case Cue::Kind::Subtitle:
        return "subtitle";
    case Cue::Kind::Fade:
        return "fade";
    case Cue::Kind::Blast:
        return "blast";
    case Cue::Kind::Impulse:
        return "impulse";
    case Cue::Kind::Release:
        return "release";
    case Cue::Kind::Break:
        return "break";
    case Cue::Kind::Motor:
        return "motor";
    case Cue::Kind::Shot:
        return "shot";
    case Cue::Kind::Ragdoll:
        return "ragdoll";
    case Cue::Kind::Ride:
        return "ride";
    case Cue::Kind::Act:
        return "act";
    case Cue::Kind::Walk:
        return "walk";
    case Cue::Kind::Turn:
        return "turn";
    case Cue::Kind::Look:
        return "look";
    case Cue::Kind::Say:
        return "say";
    case Cue::Kind::Wear:
        return "face";
    case Cue::Kind::Take:
        return "take";
    case Cue::Kind::Put:
        return "put";
    }
    return "event";
}

bool IsForAnActor(Cue::Kind kind) {
    switch (kind) {
    case Cue::Kind::Act:
    case Cue::Kind::Walk:
    case Cue::Kind::Turn:
    case Cue::Kind::Look:
    case Cue::Kind::Say:
    case Cue::Kind::Wear:
    case Cue::Kind::Take:
    case Cue::Kind::Put:
        return true;
    default:
        return false;
    }
}

std::string WriteSequence(const Sequence& sequence) {
    using detail::Json;
    using detail::JsonArray;
    using detail::JsonObject;
    const auto number = [](float value) { return Json{static_cast<double>(value)}; };
    const auto text = [](const std::string& value) { return Json{value}; };
    const auto vector = [&number](const glm::vec3& value) {
        return Json{JsonArray{number(value.x), number(value.y), number(value.z)}};
    };
    std::vector<const Cue*> ordered;
    for (const Cue& cue : sequence.cues) {
        ordered.push_back(&cue);
    }
    std::ranges::stable_sort(ordered, {}, &Cue::at);
    JsonArray cues;
    for (const Cue* cue : ordered) {
        JsonObject object;
        object.emplace("at", number(cue->at));
        if (cue->kind == Cue::Kind::Event) {
            object.emplace("event", text(cue->name));
            cues.push_back(Json{std::move(object)});
            continue;
        }
        JsonObject body;
        switch (cue->kind) {
        case Cue::Kind::Power:
            body.emplace("circuit", text(cue->name));
            body.emplace("on", Json{cue->on});
            break;
        case Cue::Kind::Light:
        case Cue::Kind::Visible:
            body.emplace("entity", text(cue->name));
            body.emplace("on", Json{cue->on});
            break;
        case Cue::Kind::Sound:
            body.emplace("clip", text(cue->path));
            if (!cue->name.empty()) {
                body.emplace("entity", text(cue->name));
            }
            if (!cue->caption.empty()) {
                body.emplace("caption", text(cue->caption));
            }
            body.emplace("volume", number(cue->volume));
            body.emplace("ducking", number(cue->ducking));
            break;
        case Cue::Kind::Subtitle:
            body.emplace("text", text(cue->caption));
            body.emplace("speaker", text(cue->name));
            body.emplace("seconds", number(cue->seconds));
            break;
        case Cue::Kind::Particles:
            body.emplace("effect", text(cue->path));
            body.emplace("entity", text(cue->name));
            body.emplace("count", Json{static_cast<double>(cue->count)});
            break;
        case Cue::Kind::Move:
            body.emplace("entity", text(cue->name));
            body.emplace("to", vector(cue->position));
            body.emplace("seconds", number(cue->seconds));
            break;
        case Cue::Kind::Shake:
            body.emplace("strength", number(cue->strength));
            body.emplace("seconds", number(cue->seconds));
            break;
        case Cue::Kind::Fade:
            body.emplace("to", number(cue->strength));
            body.emplace("seconds", number(cue->seconds));
            if (cue->color != glm::vec3(0.0f)) {
                body.emplace("color", vector(cue->color));
            }
            break;
        case Cue::Kind::Blast:
            body.emplace("entity", text(cue->name));
            body.emplace("radius", number(cue->radius));
            body.emplace("strength", number(cue->strength));
            break;
        case Cue::Kind::Impulse:
            body.emplace("entity", text(cue->name));
            body.emplace("impulse", vector(cue->vector));
            if (cue->point != glm::vec3(0.0f)) {
                body.emplace("point", vector(cue->point));
            }
            break;
        case Cue::Kind::Release:
            body.emplace("entity", text(cue->name));
            break;
        case Cue::Kind::Ride:
            body.emplace("entity", text(cue->name));
            if (cue->on) {
                body.emplace("stop", Json{static_cast<double>(cue->stop)});
            } else {
                body.emplace("halt", Json{true});
            }
            break;
        case Cue::Kind::Ragdoll:
            body.emplace("entity", text(cue->name));
            if (cue->vector != glm::vec3(0.0f)) {
                body.emplace("velocity", vector(cue->vector));
            }
            break;
        case Cue::Kind::Shot:
            body.emplace("entity", text(cue->name));
            if (cue->point != glm::vec3(0.0f)) {
                body.emplace("point", vector(cue->point));
            }
            body.emplace("from", vector(cue->position));
            body.emplace("weapon", text(cue->path));
            break;
        case Cue::Kind::Break:
            body.emplace("entity", text(cue->name));
            body.emplace("joint", Json{static_cast<double>(cue->joint)});
            break;
        case Cue::Kind::Motor:
            body.emplace("entity", text(cue->name));
            body.emplace("joint", Json{static_cast<double>(cue->joint)});
            body.emplace("mode", text(cue->motor.mode == physics::MotorMode::Speed      ? "speed"
                                      : cue->motor.mode == physics::MotorMode::Position ? "position"
                                                                                        : "off"));
            body.emplace("target", number(cue->motor.target));
            body.emplace("strength", number(cue->motor.strength));
            break;
        case Cue::Kind::Mix:
            body.emplace("effects", number(cue->mix.buses[0]));
            body.emplace("music", number(cue->mix.buses[1]));
            body.emplace("ambience", number(cue->mix.buses[2]));
            body.emplace("interface", number(cue->mix.buses[3]));
            body.emplace("lowpass", number(cue->mix.lowpass));
            body.emplace("seconds", number(cue->seconds));
            break;
        case Cue::Kind::Camera: {
            JsonArray keys;
            for (const CameraKey& key : cue->keys) {
                JsonObject written;
                written.emplace("at", number(key.at));
                written.emplace("position", vector(key.position));
                written.emplace("target", vector(key.target));
                written.emplace("aperture", number(key.aperture));
                written.emplace("focus", number(key.focus));
                keys.push_back(Json{std::move(written)});
            }
            if (cue->cameraPath == CameraPath::Smooth) {
                body.emplace("path", text("smooth"));
            } else if (cue->cameraPath == CameraPath::Steady) {
                body.emplace("path", text("steady"));
            }
            body.emplace("keys", Json{std::move(keys)});
            break;
        }
        case Cue::Kind::Act:
            body.emplace("actor", text(cue->name));
            body.emplace("clip", text(cue->path));
            body.emplace("blend", number(cue->seconds));
            body.emplace("speed", number(cue->speed));
            for (const auto& [key, given] :
                 {std::pair("upper", cue->upper), std::pair("loop", cue->loop), std::pair("hold", cue->hold)}) {
                if (given) {
                    body.emplace(key, Json{true});
                }
            }
            break;
        case Cue::Kind::Walk:
            body.emplace("actor", text(cue->name));
            body.emplace("to", vector(cue->position));
            if (cue->speed > 0.0f) {
                body.emplace("pace", number(cue->speed));
            }
            break;
        case Cue::Kind::Turn:
        case Cue::Kind::Look:
            body.emplace("actor", text(cue->name));
            if (!cue->target.empty()) {
                body.emplace("at", text(cue->target));
            } else if (cue->on || cue->kind == Cue::Kind::Turn) {
                body.emplace("to", vector(cue->position));
            }
            break;
        case Cue::Kind::Say:
            body.emplace("actor", text(cue->name));
            body.emplace("clip", text(cue->path));
            for (const auto& [key, given] : {std::pair("text", &cue->caption), std::pair("speaker", &cue->target),
                                             std::pair("expression", &cue->expression)}) {
                if (!given->empty()) {
                    body.emplace(key, text(*given));
                }
            }
            body.emplace("volume", number(cue->volume));
            body.emplace("ducking", number(cue->ducking));
            body.emplace("seconds", number(cue->seconds));
            break;
        case Cue::Kind::Wear:
            body.emplace("actor", text(cue->name));
            body.emplace("expression", text(cue->expression));
            body.emplace("amount", number(cue->strength));
            body.emplace("seconds", number(cue->seconds));
            break;
        case Cue::Kind::Take:
        case Cue::Kind::Put:
            body.emplace("actor", text(cue->name));
            if (cue->kind == Cue::Kind::Take) {
                body.emplace("thing", text(cue->target));
            } else {
                body.emplace("to", vector(cue->position));
            }
            body.emplace("hand", text(cue->left ? "left" : "right"));
            body.emplace("seconds", number(cue->seconds));
            break;
        case Cue::Kind::Event:
            break;
        }
        object.emplace(std::string(CueKindName(cue->kind)), Json{std::move(body)});
        cues.push_back(Json{std::move(object)});
    }
    JsonObject root;
    if (!sequence.comment.empty()) {
        root.emplace("comment", Json{sequence.comment});
    }
    root.emplace("cues", Json{std::move(cues)});
    return detail::WriteJson(Json{std::move(root)});
}

namespace {

// Where a key looks, as angles: yaw about up from -Z, growing to the left, and pitch, up positive.
glm::vec2 LookAngles(const CameraKey& key) {
    const glm::vec3 forward = key.target - key.position;
    const float length = glm::length(forward);
    if (length < 1e-5f) {
        return glm::vec2(0.0f);
    }
    const glm::vec3 direction = forward / length;
    return {std::atan2(-direction.x, -direction.z), std::asin(std::clamp(direction.y, -1.0f, 1.0f))};
}

// A cubic Hermite segment, tangents in units per second over a span of seconds.
template <class T>
T Hermite(const T& a, const T& b, const T& ta, const T& tb, float span, float t) {
    const float t2 = t * t;
    const float t3 = t2 * t;
    return a * (2.0f * t3 - 3.0f * t2 + 1.0f) + ta * (span * (t3 - 2.0f * t2 + t)) + b * (-2.0f * t3 + 3.0f * t2) +
           tb * (span * (t3 - t2));
}

// The tangent at a key of a curve through values at the keys' times: the slope from the key before to the one
// after, and at rest at the first and last keys (a Catmull-Rom spline over uneven times).
template <class T>
T Tangent(const std::vector<CameraKey>& keys, const std::vector<T>& values, std::size_t index) {
    if (index == 0 || index + 1 >= keys.size()) {
        return T(0.0f);
    }
    const float span = std::max(keys[index + 1].at - keys[index - 1].at, 1e-4f);
    return (values[index + 1] - values[index - 1]) / span;
}

// As Tangent, but level at a key where a value turns back or holds (Fritsch-Carlson): the look does not swing
// past a key it stops at, as from straight up to straight up, where a swing would spin the picture.
glm::vec2 MonotoneTangent(const std::vector<CameraKey>& keys, const std::vector<glm::vec2>& values, std::size_t index) {
    glm::vec2 tangent = Tangent(keys, values, index);
    if (index == 0 || index + 1 >= keys.size()) {
        return tangent;
    }
    // Within a hundredth of a degree counts as holding: keys aimed the same way rarely give the same angle.
    constexpr float kHold = 2e-4f;
    for (int axis = 0; axis < 2; ++axis) {
        const float before = values[index][axis] - values[index - 1][axis];
        const float after = values[index + 1][axis] - values[index][axis];
        if (std::abs(before) < kHold || std::abs(after) < kHold || before * after < 0.0f) {
            tangent[axis] = 0.0f;
        }
    }
    return tangent;
}

CameraKey SmoothCameraAt(const std::vector<CameraKey>& keys, float time) {
    // The angles of each key, the yaw unwrapped so that each turn takes the shorter way.
    std::vector<glm::vec3> positions;
    std::vector<glm::vec2> angles;
    std::vector<glm::vec2> lens;
    positions.reserve(keys.size());
    angles.reserve(keys.size());
    lens.reserve(keys.size());
    for (const CameraKey& key : keys) {
        glm::vec2 look = LookAngles(key);
        if (!angles.empty()) {
            const float previous = angles.back().x;
            look.x = previous + std::remainder(look.x - previous, glm::two_pi<float>());
        }
        positions.push_back(key.position);
        angles.push_back(look);
        lens.emplace_back(key.aperture, key.focus);
    }
    std::size_t index = 1;
    while (index + 1 < keys.size() && time > keys[index].at) {
        ++index;
    }
    const std::size_t from = index - 1;
    const float span = std::max(keys[index].at - keys[from].at, 1e-4f);
    const float t = std::clamp((time - keys[from].at) / span, 0.0f, 1.0f);
    const glm::vec3 position = Hermite(positions[from], positions[index], Tangent(keys, positions, from),
                                       Tangent(keys, positions, index), span, t);
    glm::vec2 look = Hermite(angles[from], angles[index], MonotoneTangent(keys, angles, from),
                             MonotoneTangent(keys, angles, index), span, t);
    // A degree short of straight up or down, where looking at a point would leave no way to tell up.
    constexpr float kMostPitch = 89.0f * glm::pi<float>() / 180.0f;
    look.y = std::clamp(look.y, -kMostPitch, kMostPitch);
    const glm::vec3 direction{-std::sin(look.x) * std::cos(look.y), std::sin(look.y),
                              -std::cos(look.x) * std::cos(look.y)};
    const glm::vec2 lensNow =
        Hermite(lens[from], lens[index], Tangent(keys, lens, from), Tangent(keys, lens, index), span, t);
    return {.at = time,
            .position = position,
            .target = position + direction,
            .aperture = std::max(lensNow.x, 0.0f),
            .focus = std::max(lensNow.y, 0.1f)};
}

} // namespace

CameraKey CameraAt(const std::vector<CameraKey>& keys, float time, CameraPath path) {
    if (keys.empty()) {
        return {};
    }
    if (path == CameraPath::Smooth && keys.size() > 1) {
        return SmoothCameraAt(keys, std::clamp(time, keys.front().at, keys.back().at));
    }
    if (time <= keys.front().at) {
        return keys.front();
    }
    for (std::size_t index = 1; index < keys.size(); ++index) {
        if (time <= keys[index].at) {
            const CameraKey& a = keys[index - 1];
            const CameraKey& b = keys[index];
            const float span = std::max(b.at - a.at, 1e-4f);
            // Eased in and out, as a camera operator moves; or at an even pace, as a shot cut into and out of.
            float t = std::clamp((time - a.at) / span, 0.0f, 1.0f);
            if (path != CameraPath::Steady) {
                t = t * t * (3.0f - 2.0f * t);
            }
            return {.at = time,
                    .position = glm::mix(a.position, b.position, t),
                    .target = glm::mix(a.target, b.target, t),
                    .aperture = glm::mix(a.aperture, b.aperture, t),
                    .focus = glm::mix(a.focus, b.focus, t)};
        }
    }
    return keys.back();
}

} // namespace daidalos::scene

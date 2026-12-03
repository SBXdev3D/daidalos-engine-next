// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/app/InputScript.hpp>
#include <daidalos/input/Bindings.hpp>

#include <algorithm>
#include <charconv>
#include <format>
#include <optional>
#include <string>
#include <system_error>
#include <variant>

namespace daidalos::app {

namespace {

constexpr std::string_view kModule = "app";
// Seconds a tap holds its control down: long enough for a fixed step to see it.
constexpr double kTap = 0.1;

std::string_view NextWord(std::string_view& line) {
    const std::size_t start = line.find_first_not_of(" \t\r");
    if (start == std::string_view::npos) {
        line = {};
        return {};
    }
    const std::size_t end = line.find_first_of(" \t\r", start);
    const std::string_view word = line.substr(start, end == std::string_view::npos ? end : end - start);
    line = end == std::string_view::npos ? std::string_view{} : line.substr(end);
    return word;
}

std::optional<double> Number(std::string_view word) {
    double value = 0.0;
    const char* const end = word.data() + word.size();
    const auto [parsed, error] = std::from_chars(word.data(), end, value);
    if (word.empty() || error != std::errc{} || parsed != end) {
        return std::nullopt;
    }
    return value;
}

/// The event of a control going down or up, or nothing for a gamepad's button: a script plays no gamepad.
std::optional<platform::Event> EventOf(const input::ActionMap::Button& button, bool down) {
    if (const auto* key = std::get_if<platform::Key>(&button)) {
        return down ? platform::Event{platform::KeyPressed{.key = *key}}
                    : platform::Event{platform::KeyReleased{.key = *key}};
    }
    if (const auto* mouse = std::get_if<platform::MouseButton>(&button)) {
        return down ? platform::Event{platform::MouseButtonPressed{.button = *mouse}}
                    : platform::Event{platform::MouseButtonReleased{.button = *mouse}};
    }
    return std::nullopt;
}

} // namespace

core::Result<InputScript> InputScript::Parse(std::string_view text) {
    InputScript script;
    std::size_t number = 0;
    while (!text.empty()) {
        const std::size_t end = text.find('\n');
        std::string_view line = text.substr(0, end);
        text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
        ++number;
        line = line.substr(0, line.find('#'));
        const std::string_view first = NextWord(line);
        if (first.empty()) {
            continue;
        }
        const auto wrong = [number](std::string_view why) {
            return core::MakeError(core::ErrorCode::ParseError, kModule,
                                   std::format("Input script, line {}: {}", number, why));
        };
        const std::optional<double> time = Number(first);
        if (!time.has_value() || *time < 0.0) {
            return wrong(std::format("'{}' is not a time in seconds", first));
        }
        const std::string_view what = NextWord(line);
        if (what == "down" || what == "up" || what == "tap") {
            const std::string_view name = NextWord(line);
            const std::optional<input::ActionMap::Button> button = input::ParseButton(name);
            if (!button.has_value()) {
                return wrong(std::format("'{}' is not a control", name));
            }
            const std::optional<platform::Event> down = EventOf(*button, true);
            const std::optional<platform::Event> up = EventOf(*button, false);
            if (!down.has_value() || !up.has_value()) {
                return wrong(std::format("'{}' is a gamepad's: a script plays keys and mouse buttons", name));
            }
            if (what != "up") {
                script.m_presses.push_back({*time, *down});
            }
            if (what != "down") {
                script.m_presses.push_back({what == "tap" ? *time + kTap : *time, *up});
            }
        } else if (what == "look") {
            const std::optional<double> right = Number(NextWord(line));
            const std::optional<double> down = Number(NextWord(line));
            const std::string_view lasting = NextWord(line);
            const std::optional<double> seconds = lasting.empty() ? std::optional<double>(0.0) : Number(lasting);
            if (!right.has_value() || !down.has_value() || !seconds.has_value() || *seconds < 0.0) {
                return wrong("look takes the counts to the right, the counts down, and the seconds it takes");
            }
            script.m_looks.push_back({.start = *time,
                                      .end = *time + *seconds,
                                      .counts = {static_cast<float>(*right), static_cast<float>(*down)}});
        } else {
            return wrong(std::format("'{}' is not down, up, tap or look", what));
        }
        if (!NextWord(line).empty()) {
            return wrong("there is more on the line than it takes");
        }
    }
    // In order of time, and as written at the same time.
    std::ranges::stable_sort(script.m_presses, {}, &Press::time);
    for (const Press& press : script.m_presses) {
        script.m_length = std::max(script.m_length, press.time);
    }
    for (const Look& look : script.m_looks) {
        script.m_length = std::max(script.m_length, look.end);
    }
    return script;
}

void InputScript::Advance(double delta, platform::WindowId window, std::vector<platform::Event>& events) {
    const double from = m_time;
    m_time += std::max(delta, 0.0);
    // What a look moved in this time: its share of the whole, so that every count is given, once.
    glm::vec2 moved{0.0f};
    for (const Look& look : m_looks) {
        const auto share = [&look](double time) {
            if (look.end <= look.start) {
                return time >= look.start ? 1.0 : 0.0;
            }
            return std::clamp((time - look.start) / (look.end - look.start), 0.0, 1.0);
        };
        // The first frame starts before time zero, so that what happens at zero happens.
        const double before = m_started ? share(from) : 0.0;
        moved += look.counts * static_cast<float>(share(m_time) - before);
    }
    m_started = true;
    if (moved != glm::vec2(0.0f)) {
        events.emplace_back(platform::MouseMoved{.window = window, .delta = moved});
    }
    for (; m_nextPress < m_presses.size() && m_presses[m_nextPress].time <= m_time; ++m_nextPress) {
        platform::Event event = m_presses[m_nextPress].event;
        std::visit(
            [window](auto& made) {
                if constexpr (requires { made.window; }) {
                    made.window = window;
                }
            },
            event);
        events.push_back(std::move(event));
    }
}

bool InputScript::Done() const {
    return m_nextPress >= m_presses.size() && m_time >= m_length;
}

} // namespace daidalos::app

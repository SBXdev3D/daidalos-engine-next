// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0
#include <daidalos/app/RunFile.hpp>
#include <daidalos/core/Error.hpp>

#include <array>
#include <charconv>
#include <cmath>
#include <format>
#include <iterator>
#include <utility>

namespace daidalos::app {

namespace {

constexpr std::string_view kModule = "app";
constexpr std::string_view kMagic = "daidalos-run";
constexpr int kFormat = 1;

template <typename... Visitors>
struct Overloaded : Visitors... {
    using Visitors::operator()...;
};

/// A line's next word; empty at its end.
std::string_view NextWord(std::string_view& line) {
    const std::size_t space = line.find(' ');
    const std::string_view word = line.substr(0, space);
    line.remove_prefix(space == std::string_view::npos ? line.size() : space + 1);
    return word;
}

template <typename T>
std::optional<T> Number(std::string_view word) {
    T value{};
    const auto [end, error] = std::from_chars(word.data(), word.data() + word.size(), value);
    if (error != std::errc{} || end != word.data() + word.size() || word.empty()) {
        return std::nullopt;
    }
    if constexpr (std::is_floating_point_v<T>) {
        if (!std::isfinite(value)) {
            return std::nullopt;
        }
    }
    return value;
}

/// A code of the platform's, if it is below its count.
template <typename Code>
std::optional<Code> CodeBelow(std::string_view word, std::size_t count) {
    const std::optional<std::uint32_t> value = Number<std::uint32_t>(word);
    if (!value.has_value() || *value >= count) {
        return std::nullopt;
    }
    return static_cast<Code>(*value);
}

/// The event as a line, or nothing for one a run does not keep. The shortest text that reads back as the same number
/// is what std::format gives.
std::string LineOf(const platform::Event& event) {
    const auto id = [](auto code) { return static_cast<std::uint32_t>(code); };
    return std::visit(
        Overloaded{
            [&](const platform::KeyPressed& e) { return e.repeat ? std::string() : std::format("key+ {}", id(e.key)); },
            [&](const platform::KeyReleased& e) { return std::format("key- {}", id(e.key)); },
            [&](const platform::MouseMoved& e) {
                return std::format("mouse {} {} {} {}", e.position.x, e.position.y, e.delta.x, e.delta.y);
            },
            [&](const platform::MouseButtonPressed& e) {
                return std::format("click+ {} {} {}", id(e.button), e.position.x, e.position.y);
            },
            [&](const platform::MouseButtonReleased& e) {
                return std::format("click- {} {} {}", id(e.button), e.position.x, e.position.y);
            },
            [&](const platform::MouseWheelScrolled& e) { return std::format("wheel {} {}", e.delta.x, e.delta.y); },
            [&](const platform::GamepadConnected& e) { return std::format("pad+ {}", id(e.gamepad)); },
            [&](const platform::GamepadDisconnected& e) { return std::format("pad- {}", id(e.gamepad)); },
            [&](const platform::GamepadButtonPressed& e) {
                return std::format("button+ {} {}", id(e.gamepad), id(e.button));
            },
            [&](const platform::GamepadButtonReleased& e) {
                return std::format("button- {} {}", id(e.gamepad), id(e.button));
            },
            [&](const platform::GamepadAxisMoved& e) {
                return std::format("axis {} {} {}", id(e.gamepad), id(e.axis), e.value);
            },
            [](const platform::WindowFocusLost&) { return std::string("unfocused"); },
            [](const auto&) { return std::string(); },
        },
        event);
}

std::optional<glm::vec2> Vector(std::string_view& line) {
    const std::optional<float> x = Number<float>(NextWord(line));
    const std::optional<float> y = Number<float>(NextWord(line));
    return x.has_value() && y.has_value() ? std::optional(glm::vec2(*x, *y)) : std::nullopt;
}

std::optional<platform::Event> EventOf(std::string_view what, std::string_view& line) {
    using platform::GamepadId;
    if (what == "unfocused") {
        return platform::WindowFocusLost{};
    }
    if (what == "key+" || what == "key-") {
        const auto key = CodeBelow<platform::Key>(NextWord(line), platform::kKeyCount);
        if (!key.has_value()) {
            return std::nullopt;
        }
        return what == "key+" ? platform::Event(platform::KeyPressed{.key = *key})
                              : platform::Event(platform::KeyReleased{.key = *key});
    }
    if (what == "mouse") {
        const std::optional<glm::vec2> position = Vector(line);
        const std::optional<glm::vec2> delta = Vector(line);
        if (!position.has_value() || !delta.has_value()) {
            return std::nullopt;
        }
        return platform::MouseMoved{.position = *position, .delta = *delta};
    }
    if (what == "click+" || what == "click-") {
        const auto button = CodeBelow<platform::MouseButton>(NextWord(line), platform::kMouseButtonCount);
        const std::optional<glm::vec2> position = Vector(line);
        if (!button.has_value() || !position.has_value()) {
            return std::nullopt;
        }
        return what == "click+"
                   ? platform::Event(platform::MouseButtonPressed{.button = *button, .position = *position})
                   : platform::Event(platform::MouseButtonReleased{.button = *button, .position = *position});
    }
    if (what == "wheel") {
        const std::optional<glm::vec2> delta = Vector(line);
        return delta.has_value() ? std::optional<platform::Event>(platform::MouseWheelScrolled{.delta = *delta})
                                 : std::nullopt;
    }
    // The rest is a gamepad's.
    if (what != "pad+" && what != "pad-" && what != "button+" && what != "button-" && what != "axis") {
        return std::nullopt;
    }
    const std::optional<std::uint32_t> number = Number<std::uint32_t>(NextWord(line));
    if (!number.has_value()) {
        return std::nullopt;
    }
    const auto pad = static_cast<GamepadId>(*number);
    if (what == "pad+") {
        return platform::GamepadConnected{.gamepad = pad};
    }
    if (what == "pad-") {
        return platform::GamepadDisconnected{.gamepad = pad};
    }
    if (what == "axis") {
        const auto axis = CodeBelow<platform::GamepadAxis>(NextWord(line), platform::kGamepadAxisCount);
        const std::optional<float> value = Number<float>(NextWord(line));
        if (!axis.has_value() || !value.has_value()) {
            return std::nullopt;
        }
        return platform::GamepadAxisMoved{.gamepad = pad, .axis = *axis, .value = *value};
    }
    const auto button = CodeBelow<platform::GamepadButton>(NextWord(line), platform::kGamepadButtonCount);
    if (!button.has_value()) {
        return std::nullopt;
    }
    return what == "button+" ? platform::Event(platform::GamepadButtonPressed{.gamepad = pad, .button = *button})
                             : platform::Event(platform::GamepadButtonReleased{.gamepad = pad, .button = *button});
}

/// Text on one line: names and values may be anything the player typed.
std::string OneLine(std::string_view text) {
    std::string line;
    line.reserve(text.size());
    for (const char c : text) {
        switch (c) {
        case '\\':
            line += R"(\\)";
            break;
        case '\n':
            line += R"(\n)";
            break;
        case '\r':
            line += R"(\r)";
            break;
        default:
            line += c;
        }
    }
    return line;
}

std::string FromOneLine(std::string_view line) {
    std::string text;
    text.reserve(line.size());
    for (std::size_t at = 0; at < line.size(); ++at) {
        if (line[at] == '\\' && at + 1 < line.size()) {
            const char next = line[++at];
            text += next == 'n' ? '\n' : next == 'r' ? '\r' : next == 's' ? ' ' : next;
        } else {
            text += line[at];
        }
    }
    return text;
}

/// A name ends at its line's first space: its own are written otherwise.
std::string AsName(std::string_view name) {
    std::string made;
    for (const char c : OneLine(name)) {
        made += c == ' ' ? std::string_view(R"(\s)") : std::string_view(&c, 1);
    }
    return made;
}

} // namespace

bool RunKeeps(const platform::Event& event) {
    return !LineOf(event).empty();
}

RunState Changes(const RunState& from, const RunState& to) {
    RunState changes;
    for (const auto& [name, value] : to) {
        if (const auto was = from.find(name); was == from.end() || was->second != value) {
            changes.emplace(name, value);
        }
    }
    for (const auto& [name, value] : from) {
        if (!to.contains(name)) {
            changes.emplace(name, std::string());
        }
    }
    return changes;
}

core::Result<RecordedRun> RecordedRun::Parse(std::string_view text) {
    RecordedRun run;
    RunFrame frame;
    bool playing = false;
    std::size_t number = 0;
    while (!text.empty()) {
        const std::size_t end = text.find('\n');
        if (end == std::string_view::npos) {
            break; // Cut short.
        }
        std::string_view line = text.substr(0, end);
        text.remove_prefix(end + 1);
        ++number;
        if (line.ends_with('\r')) {
            line.remove_suffix(1);
        }
        const auto wrong = [&](std::string_view why) {
            return core::MakeError(core::ErrorCode::ParseError, kModule, std::format("Line {}: {}", number, why));
        };
        const std::string_view what = NextWord(line);
        if (number == 1) {
            const std::optional<int> format = Number<int>(NextWord(line));
            if (what != kMagic || !format.has_value() || *format < 1) {
                return wrong("not a recorded run");
            }
            if (*format > kFormat) {
                return core::MakeError(core::ErrorCode::NotSupported, kModule,
                                       std::format("A run of format {}, from a newer build", *format));
            }
            continue;
        }
        if (run.complete) {
            return wrong("there is more after the end");
        }
        if (!playing) {
            if (what == "game") {
                run.start.game = FromOneLine(line);
            } else if (what == "version") {
                run.start.version = FromOneLine(line);
            } else if (what == "seed") {
                const std::optional<std::uint32_t> seed = Number<std::uint32_t>(line);
                if (!seed.has_value()) {
                    return wrong("not a seed");
                }
                run.start.seed = *seed;
            } else if (what == "window") {
                const std::optional<std::uint32_t> width = Number<std::uint32_t>(NextWord(line));
                const std::optional<std::uint32_t> height = Number<std::uint32_t>(NextWord(line));
                if (!width.has_value() || !height.has_value()) {
                    return wrong("not a window's size");
                }
                run.start.window = {*width, *height};
            } else if (what == "fact" || what == "setting") {
                const std::string name = FromOneLine(NextWord(line));
                (what == "fact" ? run.start.facts : run.start.settings).insert_or_assign(name, FromOneLine(line));
            } else if (what == "save") {
                run.start.save += FromOneLine(line);
                run.start.save += '\n';
            } else if (what == "begin") {
                playing = true;
            } else {
                return wrong(std::format("'{}' says nothing of a run's start", what));
            }
            continue;
        }
        if (what == "end") {
            run.complete = true;
        } else if (what == "frame") {
            const std::optional<double> delta = Number<double>(NextWord(line));
            if (!delta.has_value() || *delta < 0.0) {
                return wrong("not a frame's time");
            }
            frame.delta = *delta;
            run.frames.push_back(std::exchange(frame, {}));
        } else if (what == "look" || what == "is") {
            // The state is the last frame's, at its end.
            if (run.frames.empty()) {
                return wrong("a state before the first frame");
            }
            std::optional<RunState>& state = run.frames.back().state;
            if (!state.has_value()) {
                state.emplace();
            }
            if (what == "is") {
                const std::string name = FromOneLine(NextWord(line));
                state->insert_or_assign(name, FromOneLine(line));
            }
        } else if (std::optional<platform::Event> event = EventOf(what, line)) {
            frame.events.push_back(std::move(*event));
        } else {
            return wrong(std::format("'{}' is not input, or not all of it", what));
        }
    }
    if (number == 0) {
        return core::MakeError(core::ErrorCode::ParseError, kModule, "An empty file, not a recorded run");
    }
    return run;
}

core::Result<RecordedRun> ReadRun(const std::filesystem::path& file) {
    std::ifstream stream(file, std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
    if (!stream.is_open() || stream.bad()) {
        return core::MakeError(core::ErrorCode::IoError, kModule,
                               std::format("Cannot read '{}'", file.generic_string()));
    }
    return RecordedRun::Parse(text);
}

core::Result<RunWriter> RunWriter::Create(const std::filesystem::path& file, const RunStart& start) {
    std::error_code error;
    if (file.has_parent_path()) {
        std::filesystem::create_directories(file.parent_path(), error);
    }
    RunWriter writer;
    writer.m_stream.open(file, std::ios::binary | std::ios::trunc);
    std::string text =
        std::format("{} {}\ngame {}\nversion {}\nseed {}\nwindow {} {}\n", kMagic, kFormat, OneLine(start.game),
                    OneLine(start.version), start.seed, start.window.width, start.window.height);
    for (const auto& [name, value] : start.facts) {
        text += std::format("fact {} {}\n", AsName(name), OneLine(value));
    }
    for (const auto& [name, value] : start.settings) {
        text += std::format("setting {} {}\n", AsName(name), OneLine(value));
    }
    std::string_view save = start.save;
    while (!save.empty()) {
        const std::size_t end = save.find('\n');
        text += std::format("save {}\n", OneLine(save.substr(0, end)));
        save.remove_prefix(end == std::string_view::npos ? save.size() : end + 1);
    }
    text += "begin\n";
    writer.m_stream << text << std::flush;
    if (!writer.m_stream.good()) {
        return core::MakeError(core::ErrorCode::IoError, kModule,
                               std::format("Cannot write '{}'", file.generic_string()));
    }
    return writer;
}

void RunWriter::Frame(const std::vector<platform::Event>& events, double delta) {
    std::string text;
    for (const platform::Event& event : events) {
        if (const std::string line = LineOf(event); !line.empty()) {
            text += line;
            text += '\n';
        }
    }
    text += std::format("frame {}\n", delta);
    m_stream << text << std::flush;
}

void RunWriter::State(const RunState& state) {
    std::string text = "look\n";
    for (const auto& [name, value] : Changes(m_last, state)) {
        text += std::format("is {} {}\n", AsName(name), OneLine(value));
    }
    m_last = state;
    m_stream << text << std::flush;
}

void RunWriter::End() {
    m_stream << "end\n" << std::flush;
}

} // namespace daidalos::app

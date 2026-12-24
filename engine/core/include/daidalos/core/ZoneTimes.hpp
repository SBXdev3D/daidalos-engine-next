// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <chrono>
#include <cstddef>
#include <deque>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace daidalos::core {

/// Milliseconds by the name of what took them.
using ZoneTimes = std::map<std::string, double, std::less<>>;

/// Adds times to others, name by name.
void AddTimes(ZoneTimes& to, const ZoneTimes& times);

/// Sums the time of the profiler's zones on one thread (ADR-0206), without a profiler: DAI_PROFILE_SCOPE feeds it when
/// one is recording on the thread, and costs a test when none is. Each zone's time is its own, without that of the
/// zones inside it, so that the times of a stretch add up to no more than it lasted.
class ZoneRecorder {
public:
    ZoneRecorder() = default;
    ZoneRecorder(const ZoneRecorder&) = delete;
    ZoneRecorder& operator=(const ZoneRecorder&) = delete;
    ~ZoneRecorder();

    /// Records the zones that open on this thread from now on, in place of any other recorder.
    void Start();
    /// Stops. Zones still open are left out from here on. On the thread it was started on.
    void Stop();
    [[nodiscard]] bool IsRecording() const;

    /// The times since the last call. A zone still open has what it took so far, and goes on.
    [[nodiscard]] ZoneTimes Take();

    /// The one recording on this thread, or null.
    [[nodiscard]] static ZoneRecorder* Current();

private:
    friend class ZoneScope;
    using Clock = std::chrono::steady_clock;

    void Open(std::string_view name);
    void Close();
    /// Gives the innermost open zone the time since the last change.
    void Charge();

    /// Never moved: the map's keys are views of the names.
    std::deque<std::string> m_names;
    std::map<std::string_view, std::size_t> m_indices;
    std::vector<double> m_milliseconds;
    std::vector<std::size_t> m_open;
    Clock::time_point m_last{};
};

/// A zone of the recorder of its thread, if there is one, for as long as it lives. Used through DAI_PROFILE_SCOPE.
class ZoneScope {
public:
    explicit ZoneScope(std::string_view name) : m_recorder(ZoneRecorder::Current()) {
        if (m_recorder != nullptr) {
            m_recorder->Open(name);
        }
    }
    ZoneScope(const ZoneScope&) = delete;
    ZoneScope& operator=(const ZoneScope&) = delete;
    ~ZoneScope() {
        // Not of one stopped, or started, in the meantime.
        if (m_recorder != nullptr && m_recorder == ZoneRecorder::Current()) {
            m_recorder->Close();
        }
    }

private:
    ZoneRecorder* m_recorder;
};

} // namespace daidalos::core

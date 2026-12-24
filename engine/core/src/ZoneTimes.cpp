// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/core/ZoneTimes.hpp>

#include <utility>

namespace daidalos::core {

namespace {

thread_local ZoneRecorder* t_current = nullptr;

} // namespace

void AddTimes(ZoneTimes& to, const ZoneTimes& times) {
    for (const auto& [name, milliseconds] : times) {
        to[name] += milliseconds;
    }
}

ZoneRecorder* ZoneRecorder::Current() {
    return t_current;
}

ZoneRecorder::~ZoneRecorder() {
    if (IsRecording()) {
        t_current = nullptr;
    }
}

bool ZoneRecorder::IsRecording() const {
    return t_current == this;
}

void ZoneRecorder::Start() {
    if (!IsRecording()) {
        m_open.clear();
        t_current = this;
    }
}

void ZoneRecorder::Stop() {
    if (IsRecording()) {
        Charge();
        m_open.clear();
        t_current = nullptr;
    }
}

void ZoneRecorder::Charge() {
    const Clock::time_point now = Clock::now();
    if (!m_open.empty()) {
        m_milliseconds[m_open.back()] += std::chrono::duration<double, std::milli>(now - m_last).count();
    }
    m_last = now;
}

void ZoneRecorder::Open(std::string_view name) {
    Charge();
    auto found = m_indices.find(name);
    if (found == m_indices.end()) {
        found = m_indices.emplace(m_names.emplace_back(name), m_milliseconds.size()).first;
        m_milliseconds.push_back(0.0);
    }
    m_open.push_back(found->second);
}

void ZoneRecorder::Close() {
    // One opened before the recorder was stopped and started again is not in the list.
    if (!m_open.empty()) {
        Charge();
        m_open.pop_back();
    }
}

ZoneTimes ZoneRecorder::Take() {
    Charge();
    ZoneTimes times;
    for (std::size_t index = 0; index < m_names.size(); ++index) {
        if (const double milliseconds = std::exchange(m_milliseconds[index], 0.0); milliseconds > 0.0) {
            times.emplace(m_names[index], milliseconds);
        }
    }
    return times;
}

} // namespace daidalos::core

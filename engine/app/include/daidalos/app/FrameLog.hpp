// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/core/Result.hpp>
#include <daidalos/core/ZoneTimes.hpp>

#include <glm/vec3.hpp>

#include <cstddef>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace daidalos::app {

/// What a zone of the CPU's or a group of the GPU's passes took of a frame (ADR-0206): its place in the PartNames.
struct FramePart {
    std::uint16_t name = 0;
    float milliseconds = 0.0f;
};

/// The parts met in a run's frames, each named once.
class PartNames {
public:
    /// "cpu" or "gpu", and the zone's or the group's name.
    [[nodiscard]] std::uint16_t Of(std::string_view where, std::string_view name);
    [[nodiscard]] const std::deque<std::string>& All() const { return m_names; }

private:
    std::deque<std::string> m_names;
    std::map<std::string, std::uint16_t, std::less<>> m_places;
};

/// A frame of a level, as the frame log keeps it (ADR-0168).
struct FrameSample {
    /// Seconds since the first frame kept.
    double seconds = 0.0;
    /// From this frame to the next, on the clock: what the player sees, and what the CPU's parts below were part of.
    double frameMilliseconds = 0.0;
    /// The GPU's time for the passes of the last frame it finished: a few frames behind this one.
    double gpuMilliseconds = 0.0;
    /// Render size over the output's: what dynamic resolution was at.
    float renderScale = 1.0f;
    /// Where the camera was, to tell which place a slow frame was in.
    glm::vec3 eye{0.0f};
    /// The CPU's parts of the frame, to tell where a slow one was spent: the fixed steps it ran and their time,
    /// the frame's update (the game's and the scene's), and the rendering, which waits for the GPU and the
    /// display when they are behind.
    std::uint32_t fixedSteps = 0;
    double fixedMilliseconds = 0.0;
    double updateMilliseconds = 0.0;
    double renderMilliseconds = 0.0;
    /// Each zone's own time on the main thread, and each group of passes' on the GPU.
    std::vector<FramePart> parts;
};

/// What a run's frames say together.
struct FrameSummary {
    std::size_t frames = 0;
    double seconds = 0.0;
    /// Frames over seconds.
    double meanFps = 0.0;
    /// The rate of the slowest hundredth of the frames, taken together: what stutters feel like.
    double lowFps = 0.0;
    /// The share of frames that took longer than the budget, from 0 to 1.
    double overBudget = 0.0;
    double meanGpuMilliseconds = 0.0;
    /// The GPU time 99 frames in 100 stay under.
    double highGpuMilliseconds = 0.0;
    float meanRenderScale = 1.0f;
    float lowestRenderScale = 1.0f;
};

/// Sums frames up against a frame's budget in milliseconds. A frame is over it when it took a tenth longer: a
/// frame held to the budget by the display lands a little on either side of it.
[[nodiscard]] FrameSummary Summarize(std::span<const FrameSample> samples, double budgetMilliseconds);

/// What times add up to, then the longest of them a line each, those under a hundredth of the whole left out. The rest
/// of the whole is what no zone timed, or a thread that waited.
[[nodiscard]] std::string DescribeTimes(std::string_view whose, const core::ZoneTimes& times, double wholeMilliseconds);

/// The summary as one line for a log.
[[nodiscard]] std::string Describe(const FrameSummary& summary, double budgetMilliseconds);

/// Writes the frames as CSV, a header then a line each: seconds, frame_ms, gpu_ms, render_scale, x, y, z,
/// fixed_steps, fixed_ms, update_ms, render_ms, then a column for each name.
[[nodiscard]] core::Result<void> WriteFrameLog(const std::filesystem::path& file, std::span<const FrameSample> samples,
                                               const PartNames& names = {});

} // namespace daidalos::app

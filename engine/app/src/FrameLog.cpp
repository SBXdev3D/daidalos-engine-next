// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/app/FrameLog.hpp>

#include <algorithm>
#include <cmath>
#include <format>
#include <fstream>
#include <functional>
#include <system_error>
#include <vector>

namespace daidalos::app {

namespace {

constexpr std::string_view kModule = "app";
// A frame is late when it took this much of the budget.
constexpr double kLate = 1.1;

} // namespace

FrameSummary Summarize(std::span<const FrameSample> samples, double budgetMilliseconds) {
    FrameSummary summary;
    summary.frames = samples.size();
    if (samples.empty()) {
        return summary;
    }
    std::vector<double> frames;
    std::vector<double> gpu;
    frames.reserve(samples.size());
    gpu.reserve(samples.size());
    double scales = 0.0;
    double gpuSum = 0.0;
    std::size_t late = 0;
    summary.lowestRenderScale = samples.front().renderScale;
    for (const FrameSample& sample : samples) {
        frames.push_back(sample.frameMilliseconds);
        gpu.push_back(sample.gpuMilliseconds);
        summary.seconds += sample.frameMilliseconds / 1000.0;
        gpuSum += sample.gpuMilliseconds;
        scales += sample.renderScale;
        summary.lowestRenderScale = std::min(summary.lowestRenderScale, sample.renderScale);
        late += sample.frameMilliseconds > budgetMilliseconds * kLate ? 1 : 0;
    }
    const auto count = static_cast<double>(samples.size());
    summary.meanFps = summary.seconds > 0.0 ? count / summary.seconds : 0.0;
    summary.overBudget = static_cast<double>(late) / count;
    summary.meanGpuMilliseconds = gpuSum / count;
    summary.meanRenderScale = static_cast<float>(scales / count);

    // The slowest hundredth, one frame at least, as the rate they would give alone.
    std::ranges::sort(frames, std::greater{});
    const std::size_t slowest = std::max<std::size_t>(1, samples.size() / 100);
    double slowestMilliseconds = 0.0;
    for (std::size_t index = 0; index < slowest; ++index) {
        slowestMilliseconds += frames[index];
    }
    summary.lowFps = slowestMilliseconds > 0.0 ? 1000.0 * static_cast<double>(slowest) / slowestMilliseconds : 0.0;

    std::ranges::sort(gpu);
    const auto rank = static_cast<std::size_t>(std::ceil(0.99 * count));
    summary.highGpuMilliseconds = gpu[std::clamp<std::size_t>(rank, 1, gpu.size()) - 1];
    return summary;
}

std::string DescribeTimes(std::string_view whose, const core::ZoneTimes& times, double wholeMilliseconds) {
    std::vector<std::pair<double, std::string_view>> longest;
    double sum = 0.0;
    for (const auto& [name, milliseconds] : times) {
        sum += milliseconds;
        if (milliseconds >= wholeMilliseconds / 100.0) {
            longest.emplace_back(milliseconds, name);
        }
    }
    std::ranges::sort(longest, std::greater{});
    std::string text = std::format("{}: {:.1f} s timed of {:.1f}", whose, sum / 1000.0, wholeMilliseconds / 1000.0);
    for (const auto& [milliseconds, name] : longest) {
        text += std::format("\n  {:8.2f} s  {}", milliseconds / 1000.0, name);
    }
    return text;
}

std::string Describe(const FrameSummary& summary, double budgetMilliseconds) {
    return std::format("{} frames over {:.1f} s: {:.1f} fps, {:.1f} fps for the slowest hundredth, {:.1f}% over "
                       "{:.1f} ms; GPU {:.2f} ms, {:.2f} ms for 99 in 100; render scale {:.2f}, {:.2f} at its lowest",
                       summary.frames, summary.seconds, summary.meanFps, summary.lowFps, summary.overBudget * 100.0,
                       budgetMilliseconds, summary.meanGpuMilliseconds, summary.highGpuMilliseconds,
                       summary.meanRenderScale, summary.lowestRenderScale);
}

std::uint16_t PartNames::Of(std::string_view where, std::string_view name) {
    std::string full = std::format("{} {}", where, name);
    // A column's name in a file whose columns are parted by commas.
    std::ranges::replace(full, ',', ' ');
    const auto [found, added] = m_places.try_emplace(std::move(full), static_cast<std::uint16_t>(m_names.size()));
    if (added) {
        m_names.push_back(found->first);
    }
    return found->second;
}

core::Result<void> WriteFrameLog(const std::filesystem::path& file, std::span<const FrameSample> samples,
                                 const PartNames& names) {
    if (file.has_parent_path()) {
        std::error_code ignored;
        std::filesystem::create_directories(file.parent_path(), ignored);
    }
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    if (!out) {
        return core::MakeError(core::ErrorCode::IoError, kModule,
                               std::format("Cannot write the frame log '{}'", file.generic_string()));
    }
    out << "seconds,frame_ms,gpu_ms,render_scale,x,y,z,fixed_steps,fixed_ms,update_ms,render_ms";
    for (const std::string& name : names.All()) {
        out << ',' << name;
    }
    out << '\n';
    std::vector<float> parts(names.All().size());
    for (const FrameSample& sample : samples) {
        out << std::format("{:.4f},{:.3f},{:.3f},{:.3f},{:.2f},{:.2f},{:.2f},{},{:.3f},{:.3f},{:.3f}", sample.seconds,
                           sample.frameMilliseconds, sample.gpuMilliseconds, sample.renderScale, sample.eye.x,
                           sample.eye.y, sample.eye.z, sample.fixedSteps, sample.fixedMilliseconds,
                           sample.updateMilliseconds, sample.renderMilliseconds);
        std::ranges::fill(parts, 0.0f);
        for (const FramePart& part : sample.parts) {
            parts[part.name] += part.milliseconds;
        }
        for (const float milliseconds : parts) {
            out << std::format(",{:.3f}", milliseconds);
        }
        out << '\n';
    }
    out.flush();
    if (!out) {
        return core::MakeError(core::ErrorCode::IoError, kModule,
                               std::format("Writing the frame log '{}' failed", file.generic_string()));
    }
    return {};
}

} // namespace daidalos::app

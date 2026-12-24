// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/core/Profile.hpp>
#include <daidalos/core/WorkerPool.hpp>
#include <daidalos/core/ZoneTimes.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <memory>
#include <string>
#include <thread>

using namespace daidalos;

namespace {

void Last(int milliseconds) {
    std::this_thread::sleep_for(std::chrono::milliseconds(milliseconds));
}

double Sum(const core::ZoneTimes& times) {
    double sum = 0.0;
    for (const auto& [name, milliseconds] : times) {
        sum += milliseconds;
    }
    return sum;
}

} // namespace

TEST(ZoneTimesTest, AZonesTimeIsItsOwnWithoutThoseInside) {
    core::ZoneRecorder recorder;
    recorder.Start();
    const auto start = std::chrono::steady_clock::now();
    {
        DAI_PROFILE_SCOPE("Outer");
        Last(4);
        for (int time = 0; time < 2; ++time) {
            DAI_PROFILE_SCOPE("Inner");
            Last(10);
        }
    }
    const double lasted = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    const core::ZoneTimes times = recorder.Take();
    ASSERT_EQ(times.size(), 2U);
    EXPECT_GE(times.at("Inner"), 20.0) << "Both times it ran";
    EXPECT_GE(times.at("Outer"), 4.0);
    EXPECT_LE(Sum(times), lasted) << "Nothing is counted twice";
    EXPECT_TRUE(recorder.Take().empty()) << "Taken once";
}

TEST(ZoneTimesTest, NothingIsRecordedBeforeItStartsNorAfterItStops) {
    core::ZoneRecorder recorder;
    {
        DAI_PROFILE_SCOPE("Opened before");
        recorder.Start();
        Last(1);
    }
    {
        DAI_PROFILE_SCOPE("Stopped inside");
        Last(1);
        recorder.Stop();
        Last(1);
    }
    {
        DAI_PROFILE_SCOPE("After");
        Last(1);
    }
    const core::ZoneTimes times = recorder.Take();
    ASSERT_EQ(times.size(), 1U);
    EXPECT_TRUE(times.contains("Stopped inside"));
    EXPECT_EQ(core::ZoneRecorder::Current(), nullptr);
}

TEST(ZoneTimesTest, AZoneStillOpenGivesWhatItTookSoFarAndGoesOn) {
    core::ZoneRecorder recorder;
    recorder.Start();
    const std::string name = "A name made at run time";
    DAI_PROFILE_SCOPE_TEXT(name);
    Last(2);
    EXPECT_GE(recorder.Take().at(name), 2.0);
    Last(2);
    EXPECT_GE(recorder.Take().at(name), 2.0);
}

TEST(ZoneTimesTest, ARecorderDestroyedStopsFirst) {
    {
        core::ZoneRecorder recorder;
        recorder.Start();
    }
    EXPECT_EQ(core::ZoneRecorder::Current(), nullptr);
    DAI_PROFILE_SCOPE("Of no one");
}

TEST(ZoneTimesTest, TheWorkersJobsAreSummedWhenAsked) {
    core::WorkerPool workers(2);
    const auto work = [&workers] {
        for (int job = 0; job < 4; ++job) {
            workers.Submit(
                [] {
                    DAI_PROFILE_SCOPE("Job");
                    Last(3);
                    return 0;
                },
                [](int) {});
        }
        workers.Finish();
    };
    work();
    EXPECT_TRUE(workers.TakeZones().empty());
    workers.RecordZones(true);
    work();
    const core::ZoneTimes times = workers.TakeZones();
    ASSERT_EQ(times.size(), 1U);
    EXPECT_GE(times.at("Job"), 12.0);
    workers.RecordZones(false);
    work();
    EXPECT_TRUE(workers.TakeZones().empty());
}

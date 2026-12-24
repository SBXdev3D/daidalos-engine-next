// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

// Profiling macros (ADR-0015). They time their scope for the thread's core::ZoneRecorder, in every build (ADR-0206):
// a test and nothing more while none records. Built with DAI_ENABLE_PROFILER (the *-profile presets), they are Tracy's
// zones too; its client runs on demand and records nothing until the Tracy profiler connects.
//
//   void Renderer::Render() {
//       DAI_PROFILE_SCOPE("renderer::Render");
//       { DAI_PROFILE_SCOPE("renderer::Culling"); ... }
//   }
//
// DAI_PROFILE_SCOPE takes a string literal. DAI_PROFILE_SCOPE_TEXT takes a name known only at run
// time (a std::string or std::string_view, copied); it costs a little more.

#include <daidalos/core/ZoneTimes.hpp>

#define DAI_PROFILE_JOIN_(first, second) first##second
#define DAI_PROFILE_JOIN(first, second) DAI_PROFILE_JOIN_(first, second)
#define DAI_PROFILE_ZONE(name) const ::daidalos::core::ZoneScope DAI_PROFILE_JOIN(daiProfileZone, __LINE__)(name)

#if defined(DAI_PROFILER_ENABLED)

#include <tracy/Tracy.hpp>

/// Marks the end of a frame. Called once per frame by the application loop.
#define DAI_PROFILE_FRAME() FrameMark
/// Times the enclosing scope under the given name.
#define DAI_PROFILE_SCOPE(name)                                                                                        \
    ZoneScopedN(name);                                                                                                 \
    DAI_PROFILE_ZONE(name)
/// Times the enclosing scope under a name built at run time.
#define DAI_PROFILE_SCOPE_TEXT(text)                                                                                   \
    ZoneScoped;                                                                                                        \
    ZoneName((text).data(), (text).size());                                                                            \
    DAI_PROFILE_ZONE(text)

#else

#define DAI_PROFILE_FRAME() static_cast<void>(0)
#define DAI_PROFILE_SCOPE(name) DAI_PROFILE_ZONE(name)
#define DAI_PROFILE_SCOPE_TEXT(text) DAI_PROFILE_ZONE(text)

#endif

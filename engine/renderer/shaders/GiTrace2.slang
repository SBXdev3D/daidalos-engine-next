// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

// The indirect light's pass (GiTrace.slangh) for renderer.gi_bounces 2: one shader per number of bounces,
// so that the compiler unrolls the bounce loop and drops what that number never runs (ADR-0134).

#define DAI_GI_BOUNCES 2
#include "GiTrace.slangh"

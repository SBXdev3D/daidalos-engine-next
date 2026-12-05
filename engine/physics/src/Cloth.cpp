// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/physics/Cloth.hpp>

#include <glm/geometric.hpp>
#include <glm/vec4.hpp>

#include <algorithm>
#include <cmath>

namespace daidalos::physics {

namespace {

// The longest step it takes at once: a frame that took longer moves it as one of this length. Three frames at 60
// a second, for cloths that take turns (ADR-0187).
constexpr float kLongestStep = 1.0f / 20.0f;
// Meters between a point and what it lies against.
constexpr float kThickness = 0.03f;
// Newtons on a square meter of cloth for each (m/s)² of air square on it: half the air's density times a sheet's
// drag.
constexpr float kPressure = 0.6f;
// The share of the air's velocity past a point it takes up each second, for a cloth of 1 kg/m²: what stills it.
constexpr float kDrag = 0.25f;
// Meters a second squared the air pushes it at most: a gale does not tear it off its rail.
constexpr float kMostPush = 60.0f;
// Meters its rail moves in a step beyond which it is hung again there, not dragged.
constexpr float kMoved = 1.0f;
constexpr float kTwoPi = 6.2831853f;
// The share of its speed a cloth that is left to settle loses each second.
constexpr float kSettling = 3.0f;
// How much a link to the next point but one gives, in meters a newton for a point of 1 kg: for a cloth stiff as
// card, and for one limp as silk. Between the two it goes by powers, as stiffness does.
constexpr float kStiffBend = 2e-4f;
constexpr float kLimpBend = 2e-1f;
// And a link across a square, for a cloth half limp.
constexpr float kShear = 4e-5f;

ClothDesc Checked(ClothDesc desc) {
    desc.columns = std::clamp(desc.columns, 2U, 64U);
    desc.rows = std::clamp(desc.rows, 2U, 64U);
    desc.width = std::max(desc.width, 0.05f);
    desc.height = std::max(desc.height, 0.05f);
    desc.gather = std::clamp(desc.gather, 0.3f, 1.0f);
    // A fold needs four points across to be one.
    desc.folds = std::min(desc.folds, (desc.columns - 1) / 4);
    if (desc.gather < 0.99f) {
        desc.folds = std::max(desc.folds, 1U);
    }
    desc.weight = std::max(desc.weight, 0.02f);
    desc.limp = std::clamp(desc.limp, 0.0f, 1.0f);
    return desc;
}

// A place on the line the top edge hangs along, from 0 at its -X end to 1, with folds so deep.
glm::vec3 OnRail(const ClothDesc& desc, float across, float depth) {
    return {(across - 0.5f) * desc.width * desc.gather, 0.0f,
            depth * std::sin(kTwoPi * static_cast<float>(desc.folds) * across)};
}

// How finely the line is walked between two points.
constexpr std::uint32_t kRailSteps = 32;

// Where the top edge's points hang along that line: each as far from the last, straight, as two points are in the
// cloth, so the edge is neither stretched nor slack. `reached` is how far along the line the last one is: 1 when
// the folds are as deep as takes the cloth's whole width.
std::vector<glm::vec3> HangRail(const ClothDesc& desc, float depth, float& reached) {
    const float between = desc.width / static_cast<float>(desc.columns - 1);
    const float pace = 1.0f / static_cast<float>((desc.columns - 1) * kRailSteps);
    std::vector<glm::vec3> rail{OnRail(desc, 0.0f, depth)};
    float across = 0.0f;
    glm::vec3 last = rail.front();
    // A line too short for the cloth is walked on past its end, twice over at most.
    while (rail.size() < desc.columns && across < 4.0f) {
        const glm::vec3 here = OnRail(desc, across + pace, depth);
        const float before = glm::distance(rail.back(), last);
        const float after = glm::distance(rail.back(), here);
        if (after >= between && after > before) {
            const float share = (between - before) / (after - before);
            rail.push_back(glm::mix(last, here, share));
            reached = across + (pace * share);
            // The same piece may hold the next point too: it is walked again from here.
            last = rail.back();
            across = reached;
            continue;
        }
        across += pace;
        last = here;
    }
    rail.resize(desc.columns, last);
    return rail;
}

} // namespace

glm::vec3 ClothFlat(const ClothDesc& desc, std::uint32_t column, std::uint32_t row) {
    const float across = desc.columns > 1 ? static_cast<float>(column) / static_cast<float>(desc.columns - 1) : 0.5f;
    const float down = desc.rows > 1 ? static_cast<float>(row) / static_cast<float>(desc.rows - 1) : 0.0f;
    return {(across - 0.5f) * desc.width, -down * desc.height, 0.0f};
}

Cloth::Cloth(const ClothDesc& desc, const glm::mat4& world) : m_desc(Checked(desc)) {
    // Folds as deep as takes the cloth's whole width over what it hangs from.
    float reached = 1.0f;
    if (m_desc.folds > 0 && m_desc.gather < 0.99f) {
        float shallow = 0.0f;
        float deep = m_desc.width;
        for (int halving = 0; halving < 24; ++halving) {
            const float middle = (shallow + deep) * 0.5f;
            HangRail(m_desc, middle, reached);
            (reached > 1.0f ? shallow : deep) = middle;
        }
        m_foldDepth = (shallow + deep) * 0.5f;
    }
    m_rail = HangRail(m_desc, m_foldDepth, reached);
    const std::size_t count = static_cast<std::size_t>(m_desc.columns) * m_desc.rows;
    m_points.resize(count);
    m_velocities.assign(count, glm::vec3(0.0f));
    m_normals.assign(count, glm::vec3(0.0f, 0.0f, 1.0f));
    const float down = m_desc.height / static_cast<float>(m_desc.rows - 1);
    for (std::uint32_t row = 0; row < m_desc.rows; ++row) {
        for (std::uint32_t column = 0; column < m_desc.columns; ++column) {
            const glm::vec3 hung = Hung(column) - glm::vec3(0.0f, down * static_cast<float>(row), 0.0f);
            m_points[Index(column, row)] = glm::vec3(world * glm::vec4(hung, 1.0f));
        }
    }
    m_previous = m_points;

    // What holds it together, kind by kind, in the order a step goes through them, what gives first and what
    // holds last, so what holds has the last word: each point to the next but one, which gives by how limp the
    // cloth is, so it folds; across the squares, which gives a little, so it shears as cloth does; then to the next
    // across and the next down, which do not give. Kind by kind, and not point by point: a pass that took a point's
    // links together pulled the whole cloth to one side as it fell.
    const float bend = kStiffBend * std::pow(kLimpBend / kStiffBend, m_desc.limp);
    const float shear = kShear * (0.25f + m_desc.limp);
    const auto each = [this](const auto& link) {
        for (std::uint32_t row = 0; row < m_desc.rows; ++row) {
            for (std::uint32_t column = 0; column < m_desc.columns; ++column) {
                link(column, row, static_cast<std::uint32_t>(Index(column, row)));
            }
        }
    };
    each([&](std::uint32_t column, std::uint32_t row, std::uint32_t here) {
        if (column + 2 < m_desc.columns) {
            Link2(here, here + 2, bend);
        }
        if (row + 2 < m_desc.rows) {
            Link2(here, here + (2 * m_desc.columns), bend);
        }
    });
    // The two across a square follow one another: a step holds them together.
    m_firstShear = m_links.size();
    each([&](std::uint32_t column, std::uint32_t row, std::uint32_t here) {
        if (column + 1 < m_desc.columns && row + 1 < m_desc.rows) {
            Link2(here, here + m_desc.columns + 1, shear);
            Link2(here + 1, here + m_desc.columns, shear);
        }
    });
    m_firstHeld = m_links.size();
    each([&](std::uint32_t column, std::uint32_t /*row*/, std::uint32_t here) {
        if (column + 1 < m_desc.columns) {
            Link2(here, here + 1, 0.0f);
        }
    });
    each([&](std::uint32_t /*column*/, std::uint32_t row, std::uint32_t here) {
        if (row + 1 < m_desc.rows) {
            Link2(here, here + m_desc.columns, 0.0f);
        }
    });
    Measure();
}

glm::vec3 Cloth::Hung(std::uint32_t column) const {
    return m_rail[std::min<std::size_t>(column, m_rail.size() - 1)];
}

void Cloth::Link2(std::uint32_t first, std::uint32_t second, float compliance) {
    // As long as the two are apart in the cloth laid flat.
    const glm::vec3 from = ClothFlat(m_desc, first % m_desc.columns, first / m_desc.columns);
    const glm::vec3 to = ClothFlat(m_desc, second % m_desc.columns, second / m_desc.columns);
    m_links.push_back({.first = first, .second = second, .length = glm::distance(from, to), .compliance = compliance});
}

void Cloth::Measure() {
    m_lowest = m_points.front();
    m_highest = m_points.front();
    for (std::uint32_t row = 0; row < m_desc.rows; ++row) {
        for (std::uint32_t column = 0; column < m_desc.columns; ++column) {
            const std::size_t index = Index(column, row);
            m_normals[index] = Frame(column, row)[2];
            m_lowest = glm::min(m_lowest, m_points[index]);
            m_highest = glm::max(m_highest, m_points[index]);
        }
    }
}

glm::mat3 Cloth::Frame(std::uint32_t column, std::uint32_t row) const {
    column = std::min(column, m_desc.columns - 1);
    row = std::min(row, m_desc.rows - 1);
    const glm::vec3 right =
        m_points[Index(std::min(column + 1, m_desc.columns - 1), row)] - m_points[Index(std::max(column, 1U) - 1, row)];
    const glm::vec3 above =
        m_points[Index(column, std::max(row, 1U) - 1)] - m_points[Index(column, std::min(row + 1, m_desc.rows - 1))];
    const float width = glm::length(right);
    const glm::vec3 across = width > 1e-6f ? right / width : glm::vec3(1.0f, 0.0f, 0.0f);
    const glm::vec3 face = glm::cross(across, above);
    const float area = glm::length(face);
    // A point whose neighbours lie in one line has no face: it looks the way the cloth is across, turned.
    const glm::vec3 out =
        area > 1e-6f ? face / area : glm::normalize(glm::cross(across, glm::vec3(0.0f, 1.0f, 0.0f)) + 1e-6f);
    return {across, glm::cross(out, across), out};
}

int ClothSubsteps(float seconds) {
    // A hair under, so that a step of exactly 1/30 s is not taken as needing a fifth.
    const float needed = (std::min(seconds, kLongestStep) / kClothLongestSubstep) - 1e-3f;
    return std::max(kClothSubsteps, static_cast<int>(std::ceil(needed)));
}

void Cloth::Step(const ClothStep& step) {
    const float seconds = std::min(step.seconds, kLongestStep);
    if (seconds <= 0.0f) {
        return;
    }
    const int substeps = ClothSubsteps(seconds);
    const std::uint32_t columns = m_desc.columns;
    const std::size_t count = m_points.size();

    // Its rail: where the top edge is held now. Moved far at once, the cloth is hung again there.
    std::vector<glm::vec3>& rail = m_held;
    rail.resize(columns);
    float moved = 0.0f;
    for (std::uint32_t column = 0; column < columns; ++column) {
        rail[column] = glm::vec3(step.world * glm::vec4(Hung(column), 1.0f));
        moved = std::max(moved, glm::distance(rail[column], m_points[column]));
    }
    if (moved > kMoved) {
        *this = Cloth(m_desc, step.world);
        return;
    }

    const float h = seconds / static_cast<float>(substeps);
    const float down = m_desc.height / static_cast<float>(m_desc.rows - 1);
    const float stiffen = 1.0f / (h * h);
    const float drag = std::min(kDrag / m_desc.weight, 0.5f / h);
    const float kept = std::max(1.0f - (step.damping * h), 0.0f);
    std::vector<std::uint8_t>& touched = m_touched;
    touched.assign(count, 0);
    for (int substep = 0; substep < substeps; ++substep) {
        // The top edge goes with its rail, a share of the way each time.
        const float share = 1.0f / static_cast<float>(substeps - substep);
        for (std::uint32_t column = 0; column < columns; ++column) {
            m_previous[column] = m_points[column];
            m_points[column] += (rail[column] - m_points[column]) * share;
            m_velocities[column] = glm::vec3(0.0f);
        }
        // The rest falls, and the air pushes on its face and drags it along.
        for (std::size_t index = columns; index < count; ++index) {
            const glm::vec3 air = step.air.empty() ? glm::vec3(0.0f) : step.air[step.air.size() == count ? index : 0];
            const glm::vec3 past = air - m_velocities[index];
            const float square = glm::dot(past, m_normals[index]);
            const float push = std::clamp(kPressure * square * std::abs(square) / m_desc.weight, -kMostPush, kMostPush);
            const glm::vec3 velocity =
                m_velocities[index] + ((step.gravity + (m_normals[index] * push) + (past * drag)) * h);
            m_previous[index] = m_points[index];
            m_points[index] += velocity * h;
        }
        // The links take back what that stretched, or squeezed.
        const auto pull = [&](const Link& link) {
            const float first = link.first < columns ? 0.0f : 1.0f;
            const float second = link.second < columns ? 0.0f : 1.0f;
            const glm::vec3 apart = m_points[link.second] - m_points[link.first];
            const float length = glm::length(apart);
            if (first + second <= 0.0f || length < 1e-6f) {
                return glm::vec3(0.0f);
            }
            return apart * ((length - link.length) / (length * (first + second + (link.compliance * stiffen))));
        };
        const auto hold = [&](const Link& link, const glm::vec3& by) {
            m_points[link.first] += link.first < columns ? glm::vec3(0.0f) : by;
            m_points[link.second] -= link.second < columns ? glm::vec3(0.0f) : by;
        };
        for (std::size_t link = 0; link < m_firstShear; ++link) {
            hold(m_links[link], pull(m_links[link]));
        }
        // The two across a square pull together, from where the four corners are: one after the other, the first
        // would turn the square.
        for (std::size_t link = m_firstShear; link + 1 < m_firstHeld; link += 2) {
            const glm::vec3 one = pull(m_links[link]);
            const glm::vec3 other = pull(m_links[link + 1]);
            hold(m_links[link], one);
            hold(m_links[link + 1], other);
        }
        for (std::size_t link = m_firstHeld; link < m_links.size(); ++link) {
            hold(m_links[link], pull(m_links[link]));
        }
        // And no point is further from where its column hangs than the cloth between them is long: what the links
        // pass on one row a step is brought back at once, all the way down, so it never hangs like rubber.
        for (std::size_t index = columns; index < count; ++index) {
            const glm::vec3 from = m_points[index] - m_points[index % columns];
            const float reach = down * static_cast<float>(index / columns);
            const float length = glm::length(from);
            if (length > reach) {
                m_points[index] = m_points[index % columns] + (from * (reach / length));
            }
        }
        // It stays out of what it lies against.
        for (std::size_t index = columns; index < count; ++index) {
            glm::vec3& point = m_points[index];
            for (const ClothCapsule& capsule : step.capsules) {
                const glm::vec3 axis = capsule.to - capsule.from;
                const float squared = glm::dot(axis, axis);
                const float along =
                    squared > 1e-8f ? std::clamp(glm::dot(point - capsule.from, axis) / squared, 0.0f, 1.0f) : 0.0f;
                const glm::vec3 nearest = capsule.from + (axis * along);
                const glm::vec3 away = point - nearest;
                const float distance = glm::length(away);
                const float reach = capsule.radius + kThickness;
                if (distance < reach) {
                    point = nearest + ((distance > 1e-5f ? away / distance : m_normals[index]) * reach);
                    touched[index] = 1;
                }
            }
            for (const ClothPlane& plane : step.planes) {
                const float above = glm::dot(plane.normal, point) - plane.distance - kThickness;
                if (above < 0.0f) {
                    point -= plane.normal * above;
                    touched[index] = 1;
                }
            }
        }
        for (std::size_t index = columns; index < count; ++index) {
            m_velocities[index] = (m_points[index] - m_previous[index]) * (kept / h);
            // What it lies against takes its speed: it does not spring off.
            if (touched[index] != 0) {
                m_velocities[index] *= 0.8f;
            }
        }
    }
    Measure();
    m_speed = 0.0f;
    for (std::size_t index = columns; index < count; ++index) {
        m_speed = std::max(m_speed, glm::length(m_velocities[index]));
    }
}

void Cloth::Settle(ClothStep step, float seconds) {
    step.seconds = 1.0f / 60.0f;
    step.air = {};
    step.damping = std::max(step.damping, kSettling);
    for (float time = 0.0f; time < seconds; time += step.seconds) {
        Step(step);
    }
}

} // namespace daidalos::physics

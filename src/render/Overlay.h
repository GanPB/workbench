#pragma once

#include <cmath>
#include <vector>

#include <glm/glm.hpp>

#include "kernel/types.h"

namespace wb {
namespace overlay {

// Overlay geometry is written straight into the interleaved buffers the
// viewport hands the renderer: three floats of position relative to a reference
// point, then three of colour. Moving it out of the viewport keeps the shapes in
// one place and lets the render check build exactly what the app builds.

inline void appendLine(std::vector<float>& data, const Vec3& origin, const Vec3& a, const Vec3& b,
                       const glm::vec3& color)
{
    const Vec3 points[2] = {a, b};
    for (const Vec3& point : points) {
        const Vec3 local = point - origin;
        data.push_back(static_cast<float>(local.x));
        data.push_back(static_cast<float>(local.y));
        data.push_back(static_cast<float>(local.z));
        data.push_back(color.r);
        data.push_back(color.g);
        data.push_back(color.b);
    }
}

inline void appendCircle(std::vector<float>& data, const Vec3& origin, const Vec3& center,
                         double radius, const Vec3& normal, const glm::vec3& color)
{
    constexpr int kSegments = 16;
    const Vec3 helper = std::abs(normal.z) < 0.9 ? Vec3(0.0, 0.0, 1.0) : Vec3(0.0, 1.0, 0.0);
    const Vec3 u = glm::normalize(glm::cross(normal, helper));
    const Vec3 v = glm::normalize(glm::cross(normal, u));

    for (int i = 0; i < kSegments; ++i) {
        const double first =
            6.2831853071795864769 * static_cast<double>(i) / static_cast<double>(kSegments);
        const double second =
            6.2831853071795864769 * static_cast<double>(i + 1) / static_cast<double>(kSegments);
        const Vec3 a = center + radius * (std::cos(first) * u + std::sin(first) * v);
        const Vec3 b = center + radius * (std::cos(second) * u + std::sin(second) * v);
        appendLine(data, origin, a, b, color);
    }
}

inline void appendDisc(std::vector<float>& data, const Vec3& origin, const Vec3& center,
                       double radius, const Vec3& normal, const glm::vec3& color)
{
    constexpr int kSegments = 24;
    const Vec3 helper = std::abs(normal.z) < 0.9 ? Vec3(0.0, 0.0, 1.0) : Vec3(0.0, 1.0, 0.0);
    const Vec3 u = glm::normalize(glm::cross(normal, helper));
    const Vec3 v = glm::normalize(glm::cross(normal, u));

    const auto appendPoint = [&data, &color, &origin](const Vec3& point) {
        const Vec3 local = point - origin;
        data.push_back(static_cast<float>(local.x));
        data.push_back(static_cast<float>(local.y));
        data.push_back(static_cast<float>(local.z));
        data.push_back(color.r);
        data.push_back(color.g);
        data.push_back(color.b);
    };

    for (int i = 0; i < kSegments; ++i) {
        const double first =
            6.2831853071795864769 * static_cast<double>(i) / static_cast<double>(kSegments);
        const double second =
            6.2831853071795864769 * static_cast<double>(i + 1) / static_cast<double>(kSegments);
        appendPoint(center);
        appendPoint(center + radius * (std::cos(first) * u + std::sin(first) * v));
        appendPoint(center + radius * (std::cos(second) * u + std::sin(second) * v));
    }
}

/// A snap marker: a disc in the inference's own colour inside a thin dark ring.
/// The ring is what makes it read on both the pale grid and a dark solid — the
/// colour alone either washed out or lost its edge. `radius` and `ringRadius` are
/// world sizes with the ring a pixel or so larger, so the outline keeps its
/// weight on screen at every zoom level.
inline void appendPointMarker(std::vector<float>& lines, std::vector<float>& fill,
                             const Vec3& origin, const Vec3& center, double radius,
                             double ringRadius, const Vec3& normal, const glm::vec3& color,
                             const glm::vec3& ringColor)
{
    if (ringRadius > radius) appendDisc(fill, origin, center, ringRadius, normal, ringColor);
    appendDisc(fill, origin, center, radius, normal, color);
    appendCircle(lines, origin, center, radius, normal, color);
}

}  // namespace overlay
}  // namespace wb

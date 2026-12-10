#pragma once

#include <glm/glm.hpp>

namespace wb {

/// The kernel works in double precision. Only vertex buffers handed to the GPU
/// are narrowed to float.
using Vec3 = glm::dvec3;

/// A straight edge between two points. Geometry that is not part of a face yet
/// (a line drawn in empty space) is stored as segments until a loop closes.
struct Segment {
    Vec3 a{0.0};
    Vec3 b{0.0};
    /// Drawn as dashes rather than a solid line. Protractor guides set it so a
    /// measured angle reads as reference instead of drawn geometry; every other
    /// segment leaves it false.
    bool dotted = false;
};

/// A point drawn on its own: a marker the user can select, move and erase. It
/// is not part of a mesh, so it never splits, cuts or pushes anything; it exists
/// to hold a location the user cares about, and other geometry can snap to it.
struct PointMarker {
    Vec3 position{0.0};
};

/// Tolerance for exact-ish geometric comparisons (orientation, coplanarity).
inline constexpr double kGeometryEpsilon = 1e-9;

/// Distance at which two vertices are considered the same point when drawing.
/// 1e-6 world units is 1 micrometre at 1 unit = 1 metre: far below anything a
/// user can click, far above floating point noise.
inline constexpr double kWeldTolerance = 1e-6;

}  // namespace wb

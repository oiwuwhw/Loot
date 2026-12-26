#pragma once

// Pure projection math, independent of any game.
// Conventions: clip = M * (x, y, z, 1)^T. A point in front of the camera has clip.w > 0 in
// OpenGL, Metal and D3D alike, so that is the only depth test used here.
// Screen output: origin top-left, x right, y down, in the units of the viewport passed in (UIKit points).
// Which Layout the game's matrix uses is a measured fact, not an assumption: confirm it on the real matrix.

#include <array>
#include <cmath>
#include <optional>

namespace math {

struct Vec2 { float x; float y; };
struct Vec3 { float x; float y; float z; };
struct Rect { float left; float top; float right; float bottom; };

enum class Layout {
    ColumnMajor,  // element (row r, column c) is m[c * 4 + r]
    RowMajor,     // element (row r, column c) is m[r * 4 + c]
};

struct Mat4 { std::array<float, 16> m; };

namespace detail {

inline float Element(const Mat4& a, Layout layout, int row, int col) {
    return layout == Layout::ColumnMajor ? a.m[col * 4 + row] : a.m[row * 4 + col];
}

inline float Row(const Mat4& a, Layout layout, int row, const Vec3& p) {
    return Element(a, layout, row, 0) * p.x + Element(a, layout, row, 1) * p.y +
           Element(a, layout, row, 2) * p.z + Element(a, layout, row, 3);
}

inline bool Finite(const Vec3& p) { return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z); }

}  // namespace detail

// nullopt when the point is on or behind the camera plane, or when any input or result is not finite.
inline std::optional<Vec2> ProjectPoint(const Mat4& matrix, Layout layout, const Vec3& point,
                                        float viewportWidth, float viewportHeight) {
    if (!(viewportWidth > 0.0f) || !(viewportHeight > 0.0f)) return std::nullopt;
    if (!std::isfinite(viewportWidth) || !std::isfinite(viewportHeight)) return std::nullopt;
    if (!detail::Finite(point)) return std::nullopt;

    const float clipX = detail::Row(matrix, layout, 0, point);
    const float clipY = detail::Row(matrix, layout, 1, point);
    const float clipW = detail::Row(matrix, layout, 3, point);
    if (!std::isfinite(clipX) || !std::isfinite(clipY) || !std::isfinite(clipW)) return std::nullopt;
    if (clipW <= 1e-6f) return std::nullopt;

    const float ndcX = clipX / clipW;
    const float ndcY = clipY / clipW;
    return Vec2{(ndcX * 0.5f + 0.5f) * viewportWidth, (1.0f - (ndcY * 0.5f + 0.5f)) * viewportHeight};
}

// 2D bounding rectangle of an axis-aligned box. A box with any corner on or behind the camera plane
// is dropped (nullopt), not clipped.
inline std::optional<Rect> ProjectBox(const Mat4& matrix, Layout layout, const Vec3& boxMin, const Vec3& boxMax,
                                      float viewportWidth, float viewportHeight) {
    if (!detail::Finite(boxMin) || !detail::Finite(boxMax)) return std::nullopt;
    if (boxMin.x > boxMax.x || boxMin.y > boxMax.y || boxMin.z > boxMax.z) return std::nullopt;

    std::optional<Rect> result;
    for (int corner = 0; corner < 8; ++corner) {
        const Vec3 point{(corner & 1) ? boxMax.x : boxMin.x, (corner & 2) ? boxMax.y : boxMin.y,
                         (corner & 4) ? boxMax.z : boxMin.z};
        const auto screen = ProjectPoint(matrix, layout, point, viewportWidth, viewportHeight);
        if (!screen) return std::nullopt;
        if (!result) {
            result = Rect{screen->x, screen->y, screen->x, screen->y};
        } else {
            result->left = std::fmin(result->left, screen->x);
            result->top = std::fmin(result->top, screen->y);
            result->right = std::fmax(result->right, screen->x);
            result->bottom = std::fmax(result->bottom, screen->y);
        }
    }
    return result;
}

}  // namespace math

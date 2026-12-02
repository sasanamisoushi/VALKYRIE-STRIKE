#pragma once

#include "engine/math/MyMath.h"
#include <algorithm>
#include <cmath>

// カメラ用の幾何判定。描画や入力に依存せず、表裏どちらの面も遮蔽物として扱う。
namespace CameraTerrainCollision {
inline Vector3 Subtract(const Vector3& a, const Vector3& b) {
    return { a.x - b.x, a.y - b.y, a.z - b.z };
}
inline float Dot(const Vector3& a, const Vector3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
inline Vector3 Cross(const Vector3& a, const Vector3& b) {
    return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
}

inline bool IntersectSegment(const Vector3& start, const Vector3& end, const Triangle& triangle, float& t) {
    const Vector3 direction = Subtract(end, start);
    const Vector3 edge1 = Subtract(triangle.p[1], triangle.p[0]);
    const Vector3 edge2 = Subtract(triangle.p[2], triangle.p[0]);
    const Vector3 p = Cross(direction, edge2);
    const float determinant = Dot(edge1, p);
    if (std::abs(determinant) < 0.000001f) return false;
    const float inverse = 1.0f / determinant;
    const Vector3 fromVertex = Subtract(start, triangle.p[0]);
    const float u = Dot(fromVertex, p) * inverse;
    if (u < 0.0f || u > 1.0f) return false;
    const Vector3 q = Cross(fromVertex, edge1);
    const float v = Dot(direction, q) * inverse;
    if (v < 0.0f || u + v > 1.0f) return false;
    t = Dot(edge2, q) * inverse;
    return t >= 0.0f && t <= 1.0f;
}

inline bool GetHeight(const Triangle& triangle, float x, float z, float& height) {
    const Vector3& a = triangle.p[0];
    const Vector3& b = triangle.p[1];
    const Vector3& c = triangle.p[2];
    const float determinant = (b.z - c.z) * (a.x - c.x) + (c.x - b.x) * (a.z - c.z);
    if (std::abs(determinant) < 0.000001f) return false;
    const float u = ((b.z - c.z) * (x - c.x) + (c.x - b.x) * (z - c.z)) / determinant;
    const float v = ((c.z - a.z) * (x - c.x) + (a.x - c.x) * (z - c.z)) / determinant;
    if (u < -0.0001f || v < -0.0001f || u + v > 1.0001f) return false;
    height = u * a.y + v * b.y + (1.0f - u - v) * c.y;
    return true;
}

inline void RaiseAboveSurface(Vector3& camera, const Triangle& triangle, float clearance, float maxFloorHeight) {
    // 中心だけでなく近クリップ面の周囲にも余裕を持たせ、斜面・稜線での透けを防ぐ。
    const Vector2 offsets[] = { {0, 0}, {clearance, 0}, {-clearance, 0}, {0, clearance}, {0, -clearance} };
    for (const Vector2& offset : offsets) {
        float height = 0.0f;
        if (GetHeight(triangle, camera.x + offset.x, camera.z + offset.y, height) && height <= maxFloorHeight) {
            camera.y = (std::max)(camera.y, height + clearance);
        }
    }
}
}

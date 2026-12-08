#pragma once

#include "engine/math/MyMath.h"

#include <algorithm>
#include <cmath>

namespace MissileDirectionLimit {
inline Vector3 ClampDownward(const Vector3& direction, const Vector3& fallback, float minimumY) {
	const auto horizontalDirection = [](const Vector3& value) {
		const float lengthSq = value.x * value.x + value.z * value.z;
		if (lengthSq <= 0.0001f) return Vector3{ 0.0f, 0.0f, 1.0f };
		const float inverseLength = 1.0f / std::sqrt(lengthSq);
		return Vector3{ value.x * inverseLength, 0.0f, value.z * inverseLength };
	};
	const float lengthSq = direction.x * direction.x + direction.y * direction.y + direction.z * direction.z;
	const Vector3 source = lengthSq > 0.0001f ? direction : fallback;
	const float sourceLengthSq = source.x * source.x + source.y * source.y + source.z * source.z;
	if (sourceLengthSq <= 0.0001f) return { 0.0f, 0.0f, 1.0f };
	const float inverseLength = 1.0f / std::sqrt(sourceLengthSq);
	const Vector3 normalized{ source.x * inverseLength, source.y * inverseLength, source.z * inverseLength };
	const float clampedMinimumY = std::clamp(minimumY, -1.0f, 0.0f);
	if (normalized.y >= clampedMinimumY) return normalized;
	// 真下付近では微小な水平成分で発射方向が反転しないよう機体の前方を使う。
	const float horizontalLengthSq = normalized.x * normalized.x + normalized.z * normalized.z;
	const Vector3 horizontal = horizontalLengthSq >= 0.04f
		? horizontalDirection(normalized) : horizontalDirection(fallback);
	const float horizontalScale = std::sqrt((std::max)(0.0f, 1.0f - clampedMinimumY * clampedMinimumY));
	return { horizontal.x * horizontalScale, clampedMinimumY, horizontal.z * horizontalScale };
}
} // namespace MissileDirectionLimit

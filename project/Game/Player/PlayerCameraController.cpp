#include "engine/Utility/ObjectView.h"
#include "Player.h"
#include "CameraTerrainCollision.h"
#include "Game/obstacle/Obstacle.h"
#include "engine/Camera/Camera.h"
#include "engine/Input/Input.h"

#include <algorithm>
#include <cmath>

namespace {
	float LengthSq(const Vector3& value) {
		return value.x * value.x + value.y * value.y + value.z * value.z;
	}

	float Length(const Vector3& value) {
		return std::sqrt(LengthSq(value));
	}

	Vector3 Add(const Vector3& a, const Vector3& b) {
		return { a.x + b.x, a.y + b.y, a.z + b.z };
	}

	Vector3 Scale(const Vector3& value, float scalar) {
		return { value.x * scalar, value.y * scalar, value.z * scalar };
	}

	Vector3 Lerp(const Vector3& from, const Vector3& to, float t) {
		return {
			from.x + (to.x - from.x) * t,
			from.y + (to.y - from.y) * t,
			from.z + (to.z - from.z) * t,
		};
	}

	Vector3 NormalizeOrZero(const Vector3& value) {
		const float length = Length(value);
		if (length <= 0.0001f) {
			return { 0.0f, 0.0f, 0.0f };
		}
		return Scale(value, 1.0f / length);
	}

	Quaternion MakeNoRollLookQuaternion(const Vector3& forward) {
		Vector3 normalizedForward = NormalizeOrZero(forward);
		if (LengthSq(normalizedForward) <= 0.0001f) {
			normalizedForward = { 0.0f, 0.0f, 1.0f };
		}

		const float clampedY = std::clamp(normalizedForward.y, -1.0f, 1.0f);
		const float pitch = -std::asin(clampedY);
		const float yaw = std::atan2(normalizedForward.x, normalizedForward.z);
		Quaternion qPitch = MyMath::MakeAxisAngle({ 1.0f, 0.0f, 0.0f }, pitch);
		Quaternion qYaw = MyMath::MakeAxisAngle({ 0.0f, 1.0f, 0.0f }, yaw);
		return MyMath::Normalize(MyMath::Multiply(qYaw, qPitch));
	}

	Vector3 MakeForwardFromFlatAndPitch(const Vector3& flatForward, float pitch) {
		Vector3 normalizedFlat = NormalizeOrZero({ flatForward.x, 0.0f, flatForward.z });
		if (LengthSq(normalizedFlat) <= 0.0001f) {
			normalizedFlat = { 0.0f, 0.0f, 1.0f };
		}

		const float yaw = std::atan2(normalizedFlat.x, normalizedFlat.z);
		Quaternion qPitch = MyMath::MakeAxisAngle({ 1.0f, 0.0f, 0.0f }, pitch);
		Quaternion qYaw = MyMath::MakeAxisAngle({ 0.0f, 1.0f, 0.0f }, yaw);
		return MyMath::RotateVector({ 0.0f, 0.0f, 1.0f }, MyMath::Normalize(MyMath::Multiply(qYaw, qPitch)));
	}
}

void Player::UpdateCamera(Camera* camera, const Vector3* targetPos, bool allowInput,
	ObjectView<const Obstacle> obstacles) {
	if (!camera) return;
	// 離脱タイムライン中は捕捉対象への自動旋回より離脱方向を優先する。
	if (transformChargeFramesRemaining_ > 0 || transformBoostFramesRemaining_ > 0) targetPos = nullptr;
	Vector3 playerForward = NormalizeOrZero(GetForwardVector());
	if (LengthSq(playerForward) <= 0.0001f) {
		playerForward = { 0.0f, 0.0f, 1.0f };
	}
	Vector3 flatForward = NormalizeOrZero({ playerForward.x, 0.0f, playerForward.z });
	if (LengthSq(flatForward) <= 0.0001f) {
		flatForward = { 0.0f, 0.0f, 1.0f };
	}

	Vector3 cameraDirection;
	Vector3 lookTarget = GetOBB().center;
	if (isSpecialAttackActive_ && specialAttackCameraPending_) {
		specialAttackCameraStartOffset_ = {
			camera->GetTranslate().x - lookTarget.x,
			camera->GetTranslate().y - lookTarget.y,
			camera->GetTranslate().z - lookTarget.z};
		specialAttackCameraStartFov_ = camera->GetFovY();
		specialAttackCameraPending_ = false;
	}

	if (isSpecialAttackActive_) {
		cameraDirection = GetAttackDirection();
	} else if (targetPos) {
		Vector3 toTarget = { targetPos->x - lookTarget.x, targetPos->y - lookTarget.y, targetPos->z - lookTarget.z };
		Vector3 flatToTarget = { toTarget.x, 0.0f, toTarget.z };
		float distToTargetSq = LengthSq(flatToTarget);

		Vector3 targetDir;
		if (distToTargetSq > 0.0001f) {
			targetDir = NormalizeOrZero(flatToTarget);
		} else {
			targetDir = flatForward;
		}

		cameraDirection = targetDir;
		// ロック対象との高低差で視点が急角度にならないよう、カメラ台の傾きは抑える。
		float pitchBlend = std::clamp(toTarget.y / 50.0f, -0.28f, 0.28f);
		cameraDirection.y = pitchBlend;
		cameraDirection = NormalizeOrZero(cameraDirection);

		float t = 0.35f;
		Vector3 blendTarget = {
			lookTarget.x + toTarget.x * t,
			lookTarget.y + toTarget.y * t,
			lookTarget.z + toTarget.z * t
		};

		float maxLookAhead = 15.0f;
		Vector3 toBlend = { blendTarget.x - lookTarget.x, blendTarget.y - lookTarget.y, blendTarget.z - lookTarget.z };
		if (LengthSq(toBlend) > maxLookAhead * maxLookAhead) {
			toBlend = NormalizeOrZero(toBlend);
			lookTarget = {
				lookTarget.x + toBlend.x * maxLookAhead,
				lookTarget.y + toBlend.y * maxLookAhead,
				lookTarget.z + toBlend.z * maxLookAhead
			};
		} else {
			lookTarget = blendTarget;
		}
	} else {
		Vector3 rawDirection = {
			playerForward.x,
			// 機体のピッチをそのまま視点に反映すると、急上昇・急降下で
			// 地平線が大きく動いて酔いやすくなるため、追従角を制限する。
			std::clamp(playerForward.y, -0.28f, 0.28f),
			playerForward.z
		};
		if (LengthSq({ rawDirection.x, 0.0f, rawDirection.z }) <= 0.0001f) {
			rawDirection.x = flatForward.x * 0.35f;
			rawDirection.z = flatForward.z * 0.35f;
		}
		cameraDirection = NormalizeOrZero(rawDirection);
		if (LengthSq(cameraDirection) <= 0.0001f) {
			cameraDirection = flatForward;
		}
	}

	// 敵をロックしていた視線を解除と同時に自機の正面へ戻すと、注視点とカメラ位置が
	// 同フレームに大きく飛んでしまう。最後のロックオン視線を短時間だけ残して自然に戻す。
	const bool isNormalLockOnCamera = targetPos && !isSpecialAttackActive_;
	if (isNormalLockOnCamera) {
		wasCameraLockOnActive_ = true;
		cameraLockReleaseProgress_ = 1.0f;
		cameraLockReleaseDirection_ = cameraDirection;
		const Vector3 playerCenter = GetOBB().center;
		cameraLockReleaseFocusOffset_ = {
			lookTarget.x - playerCenter.x,
			lookTarget.y - playerCenter.y,
			lookTarget.z - playerCenter.z,
		};
	} else if (wasCameraLockOnActive_ && !isSpecialAttackActive_) {
		wasCameraLockOnActive_ = false;
		cameraLockReleaseProgress_ = 0.0f;
	}

	if (!isSpecialAttackActive_ && cameraLockReleaseProgress_ < 1.0f) {
		constexpr float kLockReleaseCameraBlendSpeed = 0.14f;
		cameraLockReleaseProgress_ = (std::min)(
			1.0f, cameraLockReleaseProgress_ + kLockReleaseCameraBlendSpeed);
		const float t = cameraLockReleaseProgress_ * cameraLockReleaseProgress_ *
			(3.0f - 2.0f * cameraLockReleaseProgress_);

		cameraDirection = NormalizeOrZero(Add(
			Scale(cameraLockReleaseDirection_, 1.0f - t),
			Scale(cameraDirection, t)));
		if (LengthSq(cameraDirection) <= 0.0001f) {
			cameraDirection = flatForward;
		}
		lookTarget = Add(GetOBB().center, Scale(cameraLockReleaseFocusOffset_, 1.0f - t));
	}

	// 必殺技中を含め、カメラ位置に使う上下方向を常に穏やかに保つ。
	// 注視点自体は維持するため、敵を画面外へ逃がさずに地平線の揺れだけを減らす。
	cameraDirection.y = std::clamp(cameraDirection.y, -0.28f, 0.28f);
	cameraDirection = NormalizeOrZero(cameraDirection);
	if (LengthSq(cameraDirection) <= 0.0001f) {
		cameraDirection = flatForward;
	}

	float backDistance = 12.0f;
	const float heightOffset = 2.5f;
	float speed = Length(velocity_);

	if (currentMode_ == PlayerMode::Fighter) {
		backDistance = 12.0f + (speed * 1.5f);
	}
	const float burstFrames = (std::max)(1.0f, std::ceil(transformPhysicsParams_.gfBoostDuration * 60.0f));
	const float burstWeight = transformBoostFramesRemaining_ > 0
		? std::clamp(static_cast<float>(transformBoostFramesRemaining_) / burstFrames, 0.0f, 1.0f) : 0.0f;
	// 飛び出し直後の離れ具合を保ちつつ、後半は早めに通常距離へ戻す。
	const float burstCameraWeight = std::pow(burstWeight, 1.6f);
	backDistance += transformPhysicsParams_.gfCameraExtraBack * burstCameraWeight;

	// ファイター→ガウォークの急制動時、一瞬だけ機体へグッとのめり込むカメラ演出。
	float brakeSurge = 0.0f;
	if (currentMode_ == PlayerMode::Gerwalk && transformBrakeCameraFramesRemaining_ > 0) {
		const float brakeProgress = 1.0f - static_cast<float>(transformBrakeCameraFramesRemaining_) /
			static_cast<float>((std::max)(1, transformBrakeCameraTotalFrames_));
		brakeSurge = std::sin(std::pow(std::clamp(brakeProgress, 0.0f, 1.0f), 0.55f) * 3.14159265f);
	}

	// 必殺技の一斉発射中は通常より少しワイドに引き、弾幕と機体全体を見せる。
	float specialFireWideWeight = 0.0f;
	if (isSpecialAttackActive_ && !IsSpecialAttackCutIn()) {
		const float fireFadeOut = std::clamp(
			static_cast<float>(specialAttackFiringDuration_ - specialAttackFiringFrame_) / 24.0f, 0.0f, 1.0f);
		specialFireWideWeight = fireFadeOut;
		backDistance += 2.6f * specialFireWideWeight;
	}

	// 狭すぎる画角は高速移動時に周辺視野が失われ、酔いにつながりやすい。
	float targetFov = 0.60f;
	if (currentMode_ == PlayerMode::Fighter) {
		targetFov = 0.60f + (speed * 0.15f);
		targetFov = std::clamp(targetFov, 0.60f, 0.78f);
	}
	float currentFov = camera->GetFovY();
	targetFov += transformPhysicsParams_.gfCameraFovDegrees * (3.14159265f / 180.0f) * burstCameraWeight;
	targetFov -= 0.06f * brakeSurge;
	targetFov += 0.06f * specialFireWideWeight;
	camera->SetFovY(currentFov + (targetFov - currentFov) * 0.1f);

	Vector3 cameraBackOffset = Scale(cameraDirection, -backDistance);
	Vector3 playerOBBCenter = GetOBB().center;
	Vector3 desiredCameraPosition = {
		playerOBBCenter.x + cameraBackOffset.x,
		playerOBBCenter.y + heightOffset + cameraBackOffset.y,
		playerOBBCenter.z + cameraBackOffset.z
	};
	const float cameraBlendProgress = 1.0f - static_cast<float>(transformCameraFramesRemaining_) /
		static_cast<float>(transformCameraTotalFrames_);
	const float cameraBlend = cameraBlendProgress * cameraBlendProgress * (3.0f - 2.0f * cameraBlendProgress);
	if (transformCameraFramesRemaining_ > 0) {
		desiredCameraPosition = Lerp(Add(position_, transformCameraStartOffset_), desiredCameraPosition, cameraBlend);
	}
	if (brakeSurge > 0.0f) {
		desiredCameraPosition = Add(desiredCameraPosition, Scale(cameraDirection, 3.8f * brakeSurge));
	}

	// 必殺技の開始だけ、前方斜めから機体を中心に見せる。
	// 発射方向はGetAttackDirectionのまま保ち、カメラの回り込みで照準を変えない。
	const auto ease = [](float t) { t = std::clamp(t, 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); };
	const auto easeOutCubic = [](float t) { t = std::clamp(t, 0.0f, 1.0f); const float inv = 1.0f - t; return 1.0f - inv * inv * inv; };
	constexpr int kSpecialCameraPullBackFrames = 18;
	const bool specialCameraActive = isSpecialAttackActive_ && (IsSpecialAttackCutIn() || specialAttackFiringFrame_ < kSpecialCameraPullBackFrames);
	float specialCameraEntry = 1.0f;
	if (specialCameraActive) {
		const Vector3 aim = NormalizeOrZero({cameraDirection.x, 0.0f, cameraDirection.z});
		const Vector3 right = {aim.z, 0.0f, -aim.x};
		const float pushIn = ease(specialAttackCutInProgress_);
		// 機体サイズに合わせて距離を確保しつつ、発動直前にグッと機体へズームインする。
		const float framingScale = (std::max)(1.0f, Length(GetOBB().size) / 3.0f);
		const Vector3 closeOffset = Add(Scale(aim, (4.1f - pushIn * 1.1f) * framingScale),
			Add(Scale(right, (5.9f - pushIn * 1.7f) * framingScale), {0.0f, (1.9f - pushIn * 0.35f) * framingScale, 0.0f}));
		const Vector3 cutInPosition = Add(playerOBBCenter, closeOffset);
		const float cutInFov = 0.52f - 0.06f * pushIn;
		if (IsSpecialAttackCutIn()) {
			specialCameraEntry = ease(specialAttackCutInProgress_ / 0.25f);
			desiredCameraPosition = Lerp(Add(playerOBBCenter, specialAttackCameraStartOffset_), cutInPosition, specialCameraEntry);
			camera->SetFovY(specialAttackCameraStartFov_ + (cutInFov - specialAttackCameraStartFov_) * specialCameraEntry);
		} else {
			// 一斉発射の瞬間にスッとワイドへ引き、決めカットから弾幕全景へ切り替える。
			const float returnBlend = easeOutCubic(static_cast<float>(specialAttackFiringFrame_) / static_cast<float>(kSpecialCameraPullBackFrames));
			desiredCameraPosition = Lerp(cutInPosition, desiredCameraPosition, returnBlend);
			camera->SetFovY(0.46f + (targetFov - 0.46f) * returnBlend);
		}
		lookTarget = playerOBBCenter;
	}

	// 通常時は少し遅れて追従させ、急な進行方向の変更による画面の跳ねを抑える。
	// ロックオン中は敵を見失わないよう、通常より速く目標位置へ寄せる。
	constexpr float kNormalCameraFollowBlend = 0.16f;
	constexpr float kLockOnCameraFollowBlend = 0.24f;
	const float normalFollowBlend = isNormalLockOnCamera ? kLockOnCameraFollowBlend : kNormalCameraFollowBlend;
	const float burstFollowBlend = 1.0f - std::exp(-transformPhysicsParams_.gfCameraFollowSpeed / 60.0f);
	const float baseFollowBlend = brakeSurge > 0.0f
		? normalFollowBlend + ((std::max)(normalFollowBlend, 0.28f) - normalFollowBlend) * brakeSurge
		: normalFollowBlend;
	const float followBlend = specialCameraActive ? 1.0f
		: baseFollowBlend + (burstFollowBlend - baseFollowBlend) * burstCameraWeight;
	const bool wasInitialized = isCameraFollowInitialized_;
	if (!isCameraFollowInitialized_) {
		cameraFollowPosition_ = desiredCameraPosition;
		isCameraFollowInitialized_ = true;
	} else {
		cameraFollowPosition_ = Lerp(cameraFollowPosition_, desiredCameraPosition, followBlend);
	}
	if (obstacles) {
		constexpr float kCameraClearance = 0.35f;
		const Vector3 anchor = Add(playerOBBCenter, { 0.0f, kCameraClearance, 0.0f });
		const Vector3 candidate = cameraFollowPosition_;
		const Vector3 boom = CameraTerrainCollision::Subtract(candidate, anchor);
		const float boomLength = Length(boom);
		float closestFraction = 1.0f;
		Sphere search{};
		search.center = Scale(Add(anchor, candidate), 0.5f);
		search.radius = boomLength * 0.5f + kCameraClearance;
		for (const auto& obstacle : obstacles) {
			if (!obstacle || obstacle->IsStageBounds() || !obstacle->IsCollisionEnabled() || !obstacle->IsUseMeshCollider()) continue;
			const auto& triangles = obstacle->GetWorldTriangles();
			for (const size_t index : obstacle->GetNearbyWorldTriangleIndices(search)) {
				float hitFraction = 0.0f;
				if (CameraTerrainCollision::IntersectSegment(anchor, candidate, triangles[index], hitFraction)) {
					closestFraction = (std::min)(closestFraction, (std::max)(0.0f,
						hitFraction - kCameraClearance / (std::max)(boomLength, 0.0001f)));
				}
			}
		}
		// 外周の地面スカートはプレイヤーの移動を妨げない描画専用メッシュだが、
		// カメラが裏側へ入り込むと画面を覆ってしまう。そのためカメラだけは遮蔽物として扱う。
		for (const auto& obstacle : obstacles) {
			if (!obstacle) continue;
			for (const Triangle& triangle : obstacle->GetCameraOnlyGroundTriangles()) {
				float hitFraction = 0.0f;
				if (CameraTerrainCollision::IntersectSegment(anchor, candidate, triangle, hitFraction)) {
					closestFraction = (std::min)(closestFraction, (std::max)(0.0f,
						hitFraction - kCameraClearance / (std::max)(boomLength, 0.0001f)));
				}
			}
		}
		cameraFollowPosition_ = Add(anchor, Scale(boom, closestFraction));
		// 補間後の実カメラを補正する。目標位置だけ直すと移動途中に地面へ潜る。
		search.center = cameraFollowPosition_;
		search.radius = kCameraClearance;
		for (const auto& obstacle : obstacles) {
			if (!obstacle || obstacle->IsStageBounds() || !obstacle->IsCollisionEnabled() || !obstacle->IsUseMeshCollider()) continue;
			const auto& triangles = obstacle->GetWorldTriangles();
			for (const size_t index : obstacle->GetNearbyWorldTriangleIndices(search)) {
				// 頭上の屋根を地面として扱わない。高い遮蔽物は上の線分判定で手前へ寄せる。
				CameraTerrainCollision::RaiseAboveSurface(cameraFollowPosition_, triangles[index],
					kCameraClearance, anchor.y + kCameraClearance);
			}
		}
		for (const auto& obstacle : obstacles) {
			if (!obstacle) continue;
			for (const Triangle& triangle : obstacle->GetCameraOnlyGroundTriangles()) {
				CameraTerrainCollision::RaiseAboveSurface(cameraFollowPosition_, triangle,
					kCameraClearance, anchor.y + kCameraClearance);
			}
		}
	}
	const Vector3 camPos = cameraFollowPosition_;
	Vector3 lookForward = NormalizeOrZero({
		lookTarget.x - camPos.x,
		lookTarget.y - camPos.y,
		lookTarget.z - camPos.z
	});
	if (LengthSq(lookForward) <= 0.0001f) {
		lookForward = flatForward;
	}
	Quaternion cameraRotation = MakeNoRollLookQuaternion(lookForward);

	if (currentMode_ == PlayerMode::Fighter) {

		if (!allowInput) {
			// タイトル背景などではA/Dをカメラのバンクへ渡さない。
			currentCameraRoll = 0.0f;
		} else {
			auto input = Input::GetInstance();
			float rollAngle = 0.0f;
			// 回避キーの長押しでは視点を傾けない。回避ロールは機体の描画だけで表す。
			if (input->PushAction(PlayerAction::TurnLeft)) {
				rollAngle = 0.08f;
			} else if (input->PushAction(PlayerAction::TurnRight)) {
				rollAngle = -0.08f;
			}
			// バンクは方向転換の手掛かりとして残しつつ、視界の回転を最小限にする。
			currentCameraRoll = currentCameraRoll + (rollAngle - currentCameraRoll) * 0.06f;
		}

		Quaternion rollQ = MyMath::MakeAxisAngle({ 0.0f, 0.0f, 1.0f }, currentCameraRoll);
		cameraRotation = MyMath::Multiply(cameraRotation, rollQ);
	}

	if (transformCameraFramesRemaining_ > 0) {
		cameraRotation = MyMath::Slerp(transformCameraStartRotation_, cameraRotation, cameraBlend);
	}
	// 通常操作では従来どおり注視方向を即時反映する。
	// 変形専用の追い遅れを通常旋回へ持ち越さない。
	cameraFollowRotation_ = wasInitialized && IsTransformCameraActive()
		? MyMath::Normalize(MyMath::Slerp(cameraFollowRotation_, cameraRotation, 0.22f)) : cameraRotation;
	lastCameraDirection_ = IsTransformCameraActive()
		? MyMath::RotateVector({ 0.0f, 0.0f, 1.0f }, cameraFollowRotation_) : cameraDirection;
	camera->SetTranslate(camPos);
	camera->SetRotate({ 0, 0, 0 });
	camera->SetQuaternion(cameraFollowRotation_);
}

Vector3 Player::GetForwardVector() const {
	Vector3 bodyForward = MyMath::RotateVector({ 0.0f, 0.0f, 1.0f }, quaternion_);
	if (currentMode_ == PlayerMode::Fighter) {
		return bodyForward;
	}

	return MakeForwardFromFlatAndPitch(bodyForward, cameraPitch_);
}

Vector3 Player::GetAttackDirection() const {
	if (!isSpecialAttackActive_) {
		return GetForwardVector();
	}

	const Vector3 flatAimForward = {
		std::sin(specialAttackCameraYaw_),
		0.0f,
		std::cos(specialAttackCameraYaw_)
	};
	return MakeForwardFromFlatAndPitch(flatAimForward, specialAttackCameraPitch_);
}

void Player::SyncRotationToLastCameraDirection() {
	if (LengthSq(lastCameraDirection_) > 0.0001f) {
		float pitch = -std::asin(std::clamp(lastCameraDirection_.y, -1.0f, 1.0f));
		float yaw = std::atan2(lastCameraDirection_.x, lastCameraDirection_.z);
		// Update pitch and yaw based on last camera direction (keep roll as 0 to snap flat)
		SetRotation({ pitch, yaw, 0.0f });
	}
}

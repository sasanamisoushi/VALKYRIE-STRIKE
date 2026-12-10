#include "engine/Utility/ObjectView.h"
#include "Player.h"
#include "CameraTerrainCollision.h"
#include "Game/obstacle/Obstacle.h"
#include "engine/Camera/Camera.h"
#include "engine/Input/Input.h"

#include <algorithm>
#include <cmath>

namespace {
	// LookAt の Up ベクトル破綻を防ぐため、カメラのピッチ角を ±80度 に制限する。
	constexpr float kMaxCameraPitch = 80.0f * (3.14159265f / 180.0f);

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

	Quaternion MakeNoRollLookQuaternion(const Vector3& forward, float fallbackYaw = 0.0f) {
		Vector3 normalizedForward = NormalizeOrZero(forward);
		if (LengthSq(normalizedForward) <= 0.0001f) {
			normalizedForward = { std::sin(fallbackYaw), 0.0f, std::cos(fallbackYaw) };
		}

		const float clampedY = std::clamp(normalizedForward.y, -1.0f, 1.0f);
		const float pitch = std::clamp(-std::asin(clampedY), -kMaxCameraPitch, kMaxCameraPitch);
		const float horizontalLenSq = normalizedForward.x * normalizedForward.x + normalizedForward.z * normalizedForward.z;
		const float yaw = horizontalLenSq > 0.0001f
			? std::atan2(normalizedForward.x, normalizedForward.z)
			: fallbackYaw;
		Quaternion qPitch = CG2::Engine::MyMath::MakeAxisAngle({ 1.0f, 0.0f, 0.0f }, pitch);
		Quaternion qYaw = CG2::Engine::MyMath::MakeAxisAngle({ 0.0f, 1.0f, 0.0f }, yaw);
		return CG2::Engine::MyMath::Normalize(CG2::Engine::MyMath::Multiply(qYaw, qPitch));
	}

	Vector3 MakeForwardFromFlatAndPitch(const Vector3& flatForward, float pitch) {
		Vector3 normalizedFlat = NormalizeOrZero({ flatForward.x, 0.0f, flatForward.z });
		if (LengthSq(normalizedFlat) <= 0.0001f) {
			normalizedFlat = { 0.0f, 0.0f, 1.0f };
		}

		const float yaw = std::atan2(normalizedFlat.x, normalizedFlat.z);
		Quaternion qPitch = CG2::Engine::MyMath::MakeAxisAngle({ 1.0f, 0.0f, 0.0f }, pitch);
		Quaternion qYaw = CG2::Engine::MyMath::MakeAxisAngle({ 0.0f, 1.0f, 0.0f }, yaw);
		return CG2::Engine::MyMath::RotateVector({ 0.0f, 0.0f, 1.0f }, CG2::Engine::MyMath::Normalize(CG2::Engine::MyMath::Multiply(qYaw, qPitch)));
	}
}

void Player::UpdateCamera(CG2::Engine::Camera* camera, const Vector3* targetPos, bool allowInput,
	CG2::Engine::ObjectView<const Obstacle> obstacles) {
	if (!camera) return;
	// 離脱タイムライン中は捕捉対象への自動旋回より離脱方向を優先する。
	if (transformChargeFramesRemaining_ > 0 || transformBoostFramesRemaining_ > 0) targetPos = nullptr;
	const bool fighterBehindCamera = currentMode_ == PlayerMode::Fighter &&
		fighterCameraMode_ == FighterCameraMode::Behind;
	if (fighterBehindCamera) {
		// ロックオンはUIと誘導弾に残し、カメラだけ機首の後方へ戻す。
		targetPos = nullptr;
		wasCameraLockOnActive_ = false;
		cameraLockReleaseProgress_ = 1.0f;
	}
	Vector3 playerForward = NormalizeOrZero(GetForwardVector());
	if (LengthSq(playerForward) <= 0.0001f) {
		playerForward = { 0.0f, 0.0f, 1.0f };
	}
	Vector3 lastFlatDirection = NormalizeOrZero({ lastCameraDirection_.x, 0.0f, lastCameraDirection_.z });
	if (LengthSq(lastFlatDirection) <= 0.0001f) {
		lastFlatDirection = { 0.0f, 0.0f, 1.0f };
	}
	Vector3 flatForward = NormalizeOrZero({ playerForward.x, 0.0f, playerForward.z });
	if (LengthSq(flatForward) <= 0.0001f) {
		flatForward = lastFlatDirection;
	}
	const float fallbackCameraYaw = std::atan2(flatForward.x, flatForward.z);

	Vector3 cameraDirection;
	// バンクで回るOBB中心を追うと機体が小刻みに揺れる。通常のファイターは飛行原点を使う。
	const Vector3 playerOBBCenter = currentMode_ == PlayerMode::Fighter && !isSpecialAttackActive_
		? position_ : GetOBB().center;
	Vector3 lookTarget = currentMode_ == PlayerMode::Fighter && !isSpecialAttackActive_
		? Add(Add(playerOBBCenter, Scale(flatForward, 8.0f)), { 0.0f, 0.2f, 0.0f })
		: playerOBBCenter;
	if (isSpecialAttackActive_ && specialAttackCameraPending_) {
		specialAttackCameraStartOffset_ = {
			camera->GetTranslate().x - playerOBBCenter.x,
			camera->GetTranslate().y - playerOBBCenter.y,
			camera->GetTranslate().z - playerOBBCenter.z};
		specialAttackCameraStartFov_ = camera->GetFovY();
		specialAttackCameraPending_ = false;
	}

	if (isSpecialAttackActive_) {
		cameraDirection = GetAttackDirection();
	} else if (targetPos) {
		Vector3 toTarget = { targetPos->x - playerOBBCenter.x, targetPos->y - playerOBBCenter.y, targetPos->z - playerOBBCenter.z };
		Vector3 flatToTarget = { toTarget.x, 0.0f, toTarget.z };
		float distToTargetSq = LengthSq(flatToTarget);

		Vector3 targetDir;
		if (distToTargetSq > 0.0001f) {
			targetDir = NormalizeOrZero(flatToTarget);
		} else {
			targetDir = flatForward;
		}

		// ロック対象との高低差で視点が急角度にならないよう、カメラ台の傾きは抑える。
		float pitchBlend = std::clamp(toTarget.y / 50.0f, -0.28f, 0.28f);
		if (currentMode_ == PlayerMode::Fighter) {
			// マクロスΔスクランブル風：機体の真後ろ65% + 敵の反対方向35%でブレンドし、
			// 自機と敵を1画面に収めつつ進行方向を見失わないようにする。
			const float clampedForwardY = std::clamp(playerForward.y, -0.28f, 0.28f);
			const float horizontalScale = std::sqrt((std::max)(0.0f, 1.0f - clampedForwardY * clampedForwardY));
			const Vector3 forwardDirection = {
				flatForward.x * horizontalScale, clampedForwardY, flatForward.z * horizontalScale };
			const Vector3 targetDirection = NormalizeOrZero({ targetDir.x, pitchBlend, targetDir.z });
			cameraDirection = NormalizeOrZero(Lerp(forwardDirection, targetDirection, 0.35f));
			if (LengthSq(cameraDirection) <= 0.0001f) cameraDirection = forwardDirection;
			// 敵が遠くても注視点を無制限に引っ張らず、自機を画面内に残す。
			const Vector3 toTargetLook = {
				targetPos->x - playerOBBCenter.x,
				targetPos->y - playerOBBCenter.y,
				targetPos->z - playerOBBCenter.z
			};
			const Vector3 boundedTargetLook = Add(playerOBBCenter, {
				std::clamp(toTargetLook.x, -10.0f, 10.0f),
				std::clamp(toTargetLook.y, -3.5f, 3.5f),
				std::clamp(toTargetLook.z, -10.0f, 10.0f)
			});
			lookTarget = Lerp(lookTarget, boundedTargetLook, 0.30f);
		} else {
			cameraDirection = NormalizeOrZero({ targetDir.x, pitchBlend, targetDir.z });
			float t = 0.35f;
			Vector3 blendTarget = {
				playerOBBCenter.x + toTarget.x * t,
				playerOBBCenter.y + toTarget.y * t,
				playerOBBCenter.z + toTarget.z * t
			};
			float maxLookAhead = 15.0f;
			Vector3 toBlend = { blendTarget.x - playerOBBCenter.x, blendTarget.y - playerOBBCenter.y, blendTarget.z - playerOBBCenter.z };
			if (LengthSq(toBlend) > maxLookAhead * maxLookAhead) {
				toBlend = NormalizeOrZero(toBlend);
				lookTarget = Add(playerOBBCenter, Scale(toBlend, maxLookAhead));
			} else {
				lookTarget = blendTarget;
			}
		}
	} else {
		// 機体のピッチをそのまま視点に反映すると、急上昇・急降下で
		// 地平線が大きく動いて酔いやすくなるため、追従角を制限する。
		// 高ピッチ角で水平成分が極小になっても向きが飛ばないよう、flatForward から構成する。
		const float clampedForwardY = std::clamp(playerForward.y, -0.28f, 0.28f);
		const float horizontalScale = std::sqrt((std::max)(0.0f, 1.0f - clampedForwardY * clampedForwardY));
		cameraDirection = {
			flatForward.x * horizontalScale,
			clampedForwardY,
			flatForward.z * horizontalScale
		};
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
		const Vector3 lockReleaseLookTarget = Add(playerOBBCenter, cameraLockReleaseFocusOffset_);
		lookTarget = Lerp(lockReleaseLookTarget, lookTarget, t);
	}

	// 必殺技中を含め、カメラ位置に使う上下方向を常に穏やかに保つ。
	// 注視点自体は維持するため、敵を画面外へ逃がさずに地平線の揺れだけを減らす。
	cameraDirection.y = std::clamp(cameraDirection.y, -0.28f, 0.28f);
	cameraDirection = NormalizeOrZero(cameraDirection);
	if (LengthSq(cameraDirection) <= 0.0001f) {
		cameraDirection = flatForward;
	}

	constexpr float kDegToRad = 3.14159265f / 180.0f;
	const float heightOffset = currentMode_ == PlayerMode::Fighter && !isSpecialAttackActive_ ? 2.1f : 2.5f;
	const bool isBoosting = currentMode_ == PlayerMode::Fighter && IsBoosting();

	float targetDistance = 13.5f;
	if (currentMode_ == PlayerMode::Fighter) {
		// 周囲と機体を見渡しやすい距離を保ち、ブースト時は少し引く。
		targetDistance = isBoosting ? 9.5f : 8.0f;
	}
	const float burstFrames = (std::max)(1.0f, std::ceil(transformPhysicsParams_.gfBoostDuration * 60.0f));
	const float burstWeight = transformBoostFramesRemaining_ > 0
		? std::clamp(static_cast<float>(transformBoostFramesRemaining_) / burstFrames, 0.0f, 1.0f) : 0.0f;
	// 飛び出し直後の離れ具合を保ちつつ、後半は早めに通常距離へ戻す。
	const float burstCameraWeight = std::pow(burstWeight, 1.6f);
	targetDistance += (currentMode_ == PlayerMode::Fighter
		? (std::min)(transformPhysicsParams_.gfCameraExtraBack, 0.6f)
		: transformPhysicsParams_.gfCameraExtraBack) * burstCameraWeight;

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
		targetDistance += 2.6f * specialFireWideWeight;
	}
	currentCameraDistance_ = isCameraFollowInitialized_
		? currentCameraDistance_ + (targetDistance - currentCameraDistance_) *
			(currentMode_ == PlayerMode::Fighter ? 0.18f : 0.10f)
		: targetDistance;
	const float backDistance = currentCameraDistance_;

	// ブーストに合わせて視野角（FOV）を動的に変化させ、スピード感と緩急を出す。
	float targetFov = 0.60f;
	if (currentMode_ == PlayerMode::Fighter) {
		// 通常飛行: 48° / ブースト: 62°
		const float targetFovDegrees = isBoosting ? 62.0f : 48.0f;
		targetFov = targetFovDegrees * kDegToRad;
	}
	float currentFov = camera->GetFovY();
	targetFov += transformPhysicsParams_.gfCameraFovDegrees * kDegToRad * burstCameraWeight;
	targetFov -= 0.06f * brakeSurge;
	targetFov += 0.06f * specialFireWideWeight;
	camera->SetFovY(currentFov + (targetFov - currentFov) * 0.1f);

	// ファイターは機体のピッチと独立した水平の後方腕を使い、急上昇・急降下でも
	// 自機の画面上の高さを安定させる。
	const Vector3 cameraArmDirection = currentMode_ == PlayerMode::Fighter && !isSpecialAttackActive_
		? NormalizeOrZero({ cameraDirection.x, 0.0f, cameraDirection.z }) : cameraDirection;
	Vector3 cameraBackOffset = Scale(cameraArmDirection, -backDistance);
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

	// ファイターは自機を即時に追い、後方腕の方向だけを滑らかに変える。
	// 他形態は従来の追従を使う。
	constexpr float kFighterCameraFollowBlend = 0.24f;
	constexpr float kNormalCameraFollowBlend = 0.16f;
	constexpr float kLockOnCameraFollowBlend = 0.24f;
	const float normalFollowBlend = currentMode_ == PlayerMode::Fighter
		? kFighterCameraFollowBlend
		: (isNormalLockOnCamera ? kLockOnCameraFollowBlend : kNormalCameraFollowBlend);
	const float burstFollowBlend = 1.0f - std::exp(-transformPhysicsParams_.gfCameraFollowSpeed / 60.0f);
	const float baseFollowBlend = brakeSurge > 0.0f
		? normalFollowBlend + ((std::max)(normalFollowBlend, 0.28f) - normalFollowBlend) * brakeSurge
		: normalFollowBlend;
	const float followBlend = specialCameraActive ? 1.0f
		: baseFollowBlend + (burstFollowBlend - baseFollowBlend) * burstCameraWeight;
	const bool wasInitialized = isCameraFollowInitialized_;
	if (!isCameraFollowInitialized_) {
		cameraFollowPosition_ = desiredCameraPosition;
		cameraFollowLookTarget_ = lookTarget;
		cameraFollowOffset_ = Add(desiredCameraPosition, Scale(playerOBBCenter, -1.0f));
		cameraFollowLookOffset_ = Add(lookTarget, Scale(playerOBBCenter, -1.0f));
		isCameraFollowInitialized_ = true;
	} else if (currentMode_ == PlayerMode::Fighter && !specialCameraActive) {
		const Vector3 desiredOffset = Add(desiredCameraPosition, Scale(playerOBBCenter, -1.0f));
		Vector3 blendedOffset = Lerp(cameraFollowOffset_, desiredOffset, 0.24f);
		const Vector3 previousArm = NormalizeOrZero(cameraFollowOffset_);
		const Vector3 desiredArm = NormalizeOrZero(desiredOffset);
		if (CG2::Engine::MyMath::Dot(previousArm, desiredArm) < -0.95f) {
			// ほぼ真逆の腕を線形補間すると方向が更新されず止まるため、横へ回り込む。
			Vector3 side = NormalizeOrZero(CG2::Engine::MyMath::Cross({ 0.0f, 1.0f, 0.0f }, previousArm));
			if (LengthSq(side) <= 0.0001f) side = { 1.0f, 0.0f, 0.0f };
			if (CG2::Engine::MyMath::Dot(side, desiredArm) < 0.0f) side = Scale(side, -1.0f);
			blendedOffset = Add(Scale(previousArm, std::cos(0.18f)), Scale(side, std::sin(0.18f)));
		}
		// 旋回中に直線補間で腕が縮み、機体へ寄り過ぎるのを防ぐ。
		if (LengthSq(blendedOffset) <= 0.0001f) blendedOffset = desiredOffset;
		cameraFollowOffset_ = Scale(NormalizeOrZero(blendedOffset), Length(desiredOffset));
		cameraFollowPosition_ = Add(playerOBBCenter, cameraFollowOffset_);
		const Vector3 desiredLookOffset = Add(lookTarget, Scale(playerOBBCenter, -1.0f));
		cameraFollowLookOffset_ = Lerp(cameraFollowLookOffset_, desiredLookOffset, 0.24f);
		cameraFollowLookTarget_ = Add(playerOBBCenter, cameraFollowLookOffset_);
	} else {
		cameraFollowPosition_ = Lerp(cameraFollowPosition_, desiredCameraPosition, followBlend);
		const float lookTargetBlend = specialCameraActive ? 1.0f
			: (currentMode_ == PlayerMode::Fighter ? 0.15f : 0.24f);
		cameraFollowLookTarget_ = Lerp(cameraFollowLookTarget_, lookTarget, lookTargetBlend);
	}
	// 急旋回やロック切替時の直線補間でカメラが機体へめり込み、ドアップや反転が起きるのを防ぐ。
	if (!specialCameraActive && brakeSurge <= 0.0f && transformCameraFramesRemaining_ == 0) {
		const float minCameraDistance = backDistance * 0.55f;
		const Vector3 offsetFromPlayer = {
			cameraFollowPosition_.x - playerOBBCenter.x,
			cameraFollowPosition_.y - playerOBBCenter.y,
			cameraFollowPosition_.z - playerOBBCenter.z
		};
		const float currentDistance = Length(offsetFromPlayer);
		if (currentDistance < minCameraDistance) {
			Vector3 safeDir = NormalizeOrZero(offsetFromPlayer);
			if (LengthSq(safeDir) <= 0.0001f) {
				safeDir = NormalizeOrZero({ -cameraDirection.x, 0.0f, -cameraDirection.z });
				if (LengthSq(safeDir) <= 0.0001f) {
					safeDir = Scale(flatForward, -1.0f);
				}
			}
			cameraFollowPosition_ = Add(playerOBBCenter, Scale(safeDir, minCameraDistance));
		}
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
	cameraFollowOffset_ = Add(cameraFollowPosition_, Scale(playerOBBCenter, -1.0f));
	cameraFollowLookOffset_ = Add(cameraFollowLookTarget_, Scale(playerOBBCenter, -1.0f));
	const Vector3 camPos = cameraFollowPosition_;
	const Vector3 effectiveLookTarget = cameraFollowLookTarget_;
	Vector3 lookForward = NormalizeOrZero({
		effectiveLookTarget.x - camPos.x,
		effectiveLookTarget.y - camPos.y,
		effectiveLookTarget.z - camPos.z
	});
	if (LengthSq(lookForward) <= 0.0001f) {
		lookForward = flatForward;
	}
	// 機体がどれだけバンクしても、カメラ自体はロールさせず常に水平（worldUp = (0, 1, 0)）を保つ。
	currentCameraRoll = 0.0f;
	Quaternion cameraRotation = MakeNoRollLookQuaternion(lookForward, fallbackCameraYaw);

	if (transformCameraFramesRemaining_ > 0) {
		cameraRotation = CG2::Engine::MyMath::Slerp(transformCameraStartRotation_, cameraRotation, cameraBlend);
	}
	// 通常操作では従来どおり注視方向を即時反映する。
	// 変形専用の追い遅れを通常旋回へ持ち越さない。
	cameraFollowRotation_ = wasInitialized && IsTransformCameraActive()
		? CG2::Engine::MyMath::Normalize(CG2::Engine::MyMath::Slerp(cameraFollowRotation_, cameraRotation, 0.22f)) : cameraRotation;
	lastCameraDirection_ = IsTransformCameraActive()
		? CG2::Engine::MyMath::RotateVector({ 0.0f, 0.0f, 1.0f }, cameraFollowRotation_) : cameraDirection;
	camera->SetTranslate(camPos);
	camera->SetRotate({ 0, 0, 0 });
	camera->SetQuaternion(cameraFollowRotation_);
}

Vector3 Player::GetForwardVector() const {
	Vector3 bodyForward = CG2::Engine::MyMath::RotateVector({ 0.0f, 0.0f, 1.0f }, quaternion_);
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

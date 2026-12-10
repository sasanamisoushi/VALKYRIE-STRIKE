#include "LockOnManager.h"
#include "MissilePresetManager.h"
#include "MultiLockChargeState.h"
#include "MultiLockController.h"
#include "TargetSelectionState.h"
#include "TutorialPhaseController.h"
#include "TutorialProgressTracker.h"
#include "GamePlaySceneHelpers.h"
#include <externals/imgui/imgui.h>
#include <fstream>
#include <algorithm>
#include <cmath>
#include "engine/Input/Input.h"
#include "engine/math/MyMath.h"

namespace {
constexpr float kLockOnHoldDistanceMultiplier = 1.15f;
constexpr float kLockOnReleaseRearDot = -0.60f;
constexpr float kFighterLockReleaseFrontDot = 0.0f;
constexpr float kFighterLockSafetyMargin = 6.0f;
constexpr float kFighterLockWarningDistance = 36.0f;
constexpr int kFighterReacquireCooldownFrames = 45;
// 最初の1件は押下直後にロックし、以降は長押し中に1件ずつ追加する。
constexpr int kMultiLockTargetAcquireIntervalFrames = 30;

// ガウォークのロックカメラと同じ配置で、自機と敵の中心が両方収まるか予測する。
bool CanFrameGerwalkTarget(const Player& player, const Vector3& target, float aspectRatio) {
	if (aspectRatio <= 0.0f) return false;
	const Vector3 center = player.GetOBB().center;
	const Vector3 toTarget = SubtractVector3(target, center);
	Vector3 flatDirection{ toTarget.x, 0.0f, toTarget.z };
	if (LengthSqVector3(flatDirection) <= 0.0001f) {
		const Vector3 forward = player.GetForwardVector();
		flatDirection = { forward.x, 0.0f, forward.z };
	}
	if (LengthSqVector3(flatDirection) <= 0.0001f) return false;
	flatDirection = CG2::Engine::MyMath::Normalize(flatDirection);
	const Vector3 cameraDirection = CG2::Engine::MyMath::Normalize(Vector3{
		flatDirection.x, std::clamp(toTarget.y / 50.0f, -0.28f, 0.28f), flatDirection.z });
	const Vector3 eye{
		center.x - cameraDirection.x * 12.0f,
		center.y + 2.5f - cameraDirection.y * 12.0f,
		center.z - cameraDirection.z * 12.0f };
	Vector3 lookOffset{ toTarget.x * 0.35f, toTarget.y * 0.35f, toTarget.z * 0.35f };
	const float offsetLengthSq = LengthSqVector3(lookOffset);
	if (offsetLengthSq > 15.0f * 15.0f) {
		const float scale = 15.0f / std::sqrt(offsetLengthSq);
		lookOffset = { lookOffset.x * scale, lookOffset.y * scale, lookOffset.z * scale };
	}
	const Vector3 viewForward = CG2::Engine::MyMath::Normalize(Vector3{
		center.x + lookOffset.x - eye.x,
		center.y + lookOffset.y - eye.y,
		center.z + lookOffset.z - eye.z });
	Vector3 viewRight = CG2::Engine::MyMath::Cross({ 0.0f, 1.0f, 0.0f }, viewForward);
	if (LengthSqVector3(viewRight) <= 0.0001f) return false;
	viewRight = CG2::Engine::MyMath::Normalize(viewRight);
	const Vector3 viewUp = CG2::Engine::MyMath::Cross(viewForward, viewRight);
	const float halfHeightTangent = std::tan(0.60f * 0.5f);
	const float halfWidthTangent = halfHeightTangent * aspectRatio;
	const auto fits = [&](const Vector3& point, float margin) {
		const Vector3 fromEye = SubtractVector3(point, eye);
		const float depth = CG2::Engine::MyMath::Dot(fromEye, viewForward);
		if (depth <= 0.1f) return false;
		const float x = CG2::Engine::MyMath::Dot(fromEye, viewRight) / (depth * halfWidthTangent);
		const float y = CG2::Engine::MyMath::Dot(fromEye, viewUp) / (depth * halfHeightTangent);
		return std::isfinite(x) && std::isfinite(y) && std::abs(x) <= margin && std::abs(y) <= margin;
	};
	return fits(center, 0.70f) && fits(target, 0.80f);
}

bool AreBothVisibleInCamera(const CG2::Engine::Camera& camera, const Vector3& playerCenter,
	const Vector3& target, float width, float height) {
	if (width <= 0.0f || height <= 0.0f) return false;
	const auto isVisible = [&](const Vector3& point, float margin) {
		const Vector3 screen = CG2::Engine::MyMath::WorldToScreen(
			point, camera.GetViewProjectionMatrix(), width, height);
		const float halfWidth = width * 0.5f;
		const float halfHeight = height * 0.5f;
		return std::isfinite(screen.x) && std::isfinite(screen.y) && std::isfinite(screen.z) &&
			screen.z >= 0.0f && screen.z <= 1.0f &&
			std::abs(screen.x - halfWidth) <= halfWidth * margin &&
			std::abs(screen.y - halfHeight) <= halfHeight * margin;
	};
	return isVisible(playerCenter, 0.85f) && isVisible(target, 0.95f);
}
}

LockOnManager::LockOnManager(LockOnSceneContext context) : context_(std::move(context)) {}

bool LockOnManager::IsFighterReacquireBlocked(const Enemy *enemy) const {
	return fighterReacquireCooldownFrames_ > 0 && enemy == fighterRecentlyReleasedEnemy_;
}

void LockOnManager::ReleaseCurrentLock(bool preventImmediateReacquire) {
	if (preventImmediateReacquire && context_.targetSelection->HasLockedEnemy()) {
		fighterRecentlyReleasedEnemy_ = context_.targetSelection->GetLockedEnemy();
		fighterReacquireCooldownFrames_ = kFighterReacquireCooldownFrames;
	}
	context_.targetSelection->ClearAll();
	if (context_.resetCinematicLockOnCamera) { context_.resetCinematicLockOnCamera(); }
	isFighterLockDanger_ = false;
}

bool LockOnManager::ShouldKeepCurrentLock(CG2::Engine::Camera *activeCamera, bool &outTooClose) {
	outTooClose = false;
	isFighterLockDanger_ = false;
	if (!context_.player || !activeCamera || !context_.targetSelection->HasLockedEnemy() || context_.player->IsDead()) {
		return false;
	}

	const PlayerMode mode = context_.player->GetCurrentMode();
	const PlayerModeParams params = context_.player->GetModeParams(mode);
	const Vector3 toEnemy = SubtractVector3(GetLockedTargetPosition(), context_.player->GetPosition());
	const float distanceSq = LengthSqVector3(toEnemy);
	if (distanceSq <= 0.0001f) {
		outTooClose = (mode == PlayerMode::Fighter);
		return false;
	}

	float maxHoldDistance = params.maxLockOnDistance * kLockOnHoldDistanceMultiplier;
	if (IsPlayerJammed(activeCamera)) {
		maxHoldDistance *= 0.20f;
	}
	if (distanceSq > maxHoldDistance * maxHoldDistance) {
		return false;
	}

	const Vector3 playerForward = CG2::Engine::MyMath::Normalize(context_.player->GetForwardVector());
	const float forwardDot = CG2::Engine::MyMath::Dot(playerForward, CG2::Engine::MyMath::Normalize(toEnemy));
	if (mode == PlayerMode::Fighter ? forwardDot <= kFighterLockReleaseFrontDot
		: forwardDot < kLockOnReleaseRearDot) {
		return false;
	}

	if (mode != PlayerMode::Fighter) {
		return true;
	}

	const float releaseDistance = context_.player->GetCollisionRadius()
		+ GetLockedTargetRadius()
		+ kFighterLockSafetyMargin;
	const float warningDistance = (std::max)(kFighterLockWarningDistance, releaseDistance + 12.0f);
	isFighterLockDanger_ = distanceSq <= warningDistance * warningDistance;
	outTooClose = distanceSq <= releaseDistance * releaseDistance;
	return !outTooClose;
}

void LockOnManager::UpdateLockOn(CG2::Engine::Camera *activeCamera, bool shouldUpdateGame) {
	CG2::Engine::Input *input = CG2::Engine::Input::GetInstance();
	if (!input) return;

	// タイトル画面のキー・マウス操作はメニュー専用。本編背景のロックオンへ渡さない。
	const bool canUsePlayerInput = !(context_.isTitleBackgroundMode && context_.isTitleBackgroundMode()) &&
		!IsImGuiKeyboardCaptureActive() && !IsImGuiMouseCaptureActive();
	if (shouldUpdateGame && fighterReacquireCooldownFrames_ > 0) {
		--fighterReacquireCooldownFrames_;
		if (fighterReacquireCooldownFrames_ == 0) {
			fighterRecentlyReleasedEnemy_ = nullptr;
		}
	}

	if (canUsePlayerInput && input->TriggerAction(CG2::Engine::PlayerAction::LockToggle)) {
		autoLockOnEnabled_ = !autoLockOnEnabled_;
		if (!autoLockOnEnabled_) {
			ReleaseCurrentLock(false);
		}
	}

	if (!autoLockOnEnabled_) {
		// OFF中は固定ロックと照準アシストを残さない。
		context_.targetSelection->ClearAll();
		return;
	}
	const bool specialAttackActive = context_.player && context_.player->IsSpecialAttackActive();

	if (!IsLockedEnemyAlive()) {
		// 撃破済み・無効化済みの対象だけを解除する。ボス部位も自動では別部位へ切り替えない。
		ReleaseCurrentLock(false);
	} else if (shouldUpdateGame && !specialAttackActive) {
		// 射程外では解除する。ファイターは機体の後方へ抜けた時も解除する。
		// 取得距離より15%長く保持し、境界付近でのロック点滅を防ぐ。
		const PlayerModeParams params = context_.player->GetModeParams(context_.player->GetCurrentMode());
		float maxHoldDistance = params.maxLockOnDistance * kLockOnHoldDistanceMultiplier;
		if (IsPlayerJammed(activeCamera)) maxHoldDistance *= 0.20f;
		const Vector3 toTarget = SubtractVector3(GetLockedTargetPosition(), context_.player->GetPosition());
		if (LengthSqVector3(toTarget) > maxHoldDistance * maxHoldDistance) {
			ReleaseCurrentLock(true);
		} else {
			bool invalidGerwalkFraming = false;
			if (context_.player->GetCurrentMode() == PlayerMode::Gerwalk && activeCamera) {
				float minX = 0.0f, minY = 0.0f, maxX = 0.0f, maxY = 0.0f;
				if (GetOverlayBounds(minX, minY, maxX, maxY) && maxX > minX && maxY > minY) {
					const Vector3 target = GetLockedTargetPosition();
					const float width = maxX - minX;
					const float height = maxY - minY;
					invalidGerwalkFraming = !CanFrameGerwalkTarget(*context_.player, target, width / height) ||
						!AreBothVisibleInCamera(*activeCamera, context_.player->GetOBB().center, target, width, height);
				}
			}
			bool tooClose = false;
			const bool keepLock = ShouldKeepCurrentLock(activeCamera, tooClose);
			// ガウォークは両者を収められない角度で解除する。
			// ファイターは後方へ抜けた場合だけ解除し、近距離の維持は従来どおり。
			if (invalidGerwalkFraming ||
				(context_.player->GetCurrentMode() == PlayerMode::Fighter && !keepLock && !tooClose)) {
				ReleaseCurrentLock(true);
			}
		}
	}

	if (!context_.targetSelection->HasLockedEnemy() && shouldUpdateGame && !specialAttackActive) {
		// ファイターは機首前方、他形態は画面中央を優先して自動取得する。
		// FindLockOnTarget内でファイター時の安全距離も判定する。
		context_.targetSelection->SetLockedTarget(FindLockOnTarget(activeCamera), -1);
		if (context_.targetSelection->HasLockedEnemy()) {
			SelectBossTurretForLock(activeCamera);
			if (context_.resetCinematicLockOnCamera) { context_.resetCinematicLockOnCamera(); }
		}
	}

	context_.targetSelection->ClearAimAssist();
	if (!context_.targetSelection->HasLockedEnemy() && shouldUpdateGame) {
		context_.targetSelection->SetAimAssistEnemy(FindAimAssistTarget(activeCamera));
	}

	if (!shouldUpdateGame) {
		return;
	}

	if (canUsePlayerInput && input->TriggerAction(CG2::Engine::PlayerAction::LockRelease)) {
		// 自動ロックが保持している対象は、明示操作時だけ次の候補へ変更する。
		// それ以外のフレームで有効な対象を切り替えることはない。
		if (context_.targetSelection->HasLockedEnemy() && IsLockedEnemyAlive()) {
			if (specialAttackActive) SwitchSpecialAttackTarget();
			else SwitchLockOnTarget(activeCamera);
		}
	}

	if (const Enemy* lockedEnemy = context_.targetSelection->GetLockedEnemy()) {
		if (context_.notifyEnemyLocked) context_.notifyEnemyLocked(lockedEnemy);
	}
}

void LockOnManager::SwitchSpecialAttackTarget() {
	const auto enemies = context_.readEnemies ? context_.readEnemies() : CG2::Engine::ObjectView<const Enemy>{};
	std::vector<const Enemy*> candidates;
	for (const auto& enemy : enemies) {
		if (enemy && !enemy->IsDead()) candidates.push_back(enemy);
	}
	if (candidates.size() <= 1) return;
	const Enemy* current = context_.targetSelection->GetLockedEnemy();
	auto currentIt = std::find(candidates.begin(), candidates.end(), current);
	auto nextIt = currentIt == candidates.end() || ++currentIt == candidates.end()
		? candidates.begin() : currentIt;
	context_.targetSelection->SetLockedTarget(*nextIt, -1);
	context_.targetSelection->ClearAimAssist();
	if (context_.notifyEnemyLocked) context_.notifyEnemyLocked(*nextIt);
}

void LockOnManager::SwitchLockOnTarget(CG2::Engine::Camera *activeCamera) {
	const auto enemies = context_.readEnemies ? context_.readEnemies() : CG2::Engine::ObjectView<const Enemy>{};

	if (!context_.player || !activeCamera || context_.player->IsDead()) {
		ReleaseCurrentLock(false);
		return;
	}

	PlayerModeParams p = context_.player->GetModeParams(context_.player->GetCurrentMode());
	const bool isFighter = context_.player->GetCurrentMode() == PlayerMode::Fighter;
	const Vector3 playerPosition = context_.player->GetPosition();
	const Vector3 playerForward = CG2::Engine::MyMath::Normalize(context_.player->GetForwardVector());

	float maxDistSq = p.maxLockOnDistance * p.maxLockOnDistance;
	const bool isJammed = IsPlayerJammed(activeCamera);
	if (isJammed) {
		maxDistSq *= 0.04f;
	}

	float minX = 0.0f;
	float minY = 0.0f;
	float maxX = 0.0f;
	float maxY = 0.0f;
	if (!GetOverlayBounds(minX, minY, maxX, maxY)) {
		ReleaseCurrentLock(false);
		return;
	}
	const float screenWidth = maxX - minX;
	const float screenHeight = maxY - minY;
	if (screenWidth <= 0.0f || screenHeight <= 0.0f) {
		ReleaseCurrentLock(false);
		return;
	}

	struct Candidate {
		const Enemy*enemy = nullptr;
		int turretIndex = -1;
		Vector3 worldPos{};
		Vector3 screenPos{};
	};

	std::vector<Candidate> candidates;

	auto addCandidateIfValid = [&](const Enemy*enemy, int turretIndex, const Vector3 &worldPos) {
		const Vector3 lockPoint = turretIndex >= 0 ? worldPos : enemy->GetBodyLockOnPosition();
		if (context_.player->GetCurrentMode() == PlayerMode::Gerwalk &&
			(!CanFrameGerwalkTarget(*context_.player, lockPoint, screenWidth / screenHeight) ||
			 !AreBothVisibleInCamera(*activeCamera, context_.player->GetOBB().center,
				 lockPoint, screenWidth, screenHeight))) return;
		const Vector3 toTarget = SubtractVector3(worldPos, playerPosition);
		const float distSq = LengthSqVector3(toTarget);
		if (distSq > maxDistSq) {
			return;
		}

		if (context_.player->GetCurrentMode() == PlayerMode::Fighter) {
			const float minimumDistance = context_.player->GetCollisionRadius()
				+ enemy->GetCollisionRadius() + kFighterLockSafetyMargin;
			if (distSq <= minimumDistance * minimumDistance) return;
		}

		const Vector3 direction = CG2::Engine::MyMath::Normalize(toTarget);
		const float forwardDot = CG2::Engine::MyMath::Dot(playerForward, direction);
		const float minimumForwardDot = isFighter
			? (std::max)(p.lockOnAngleDot - 0.25f, 0.0f)
			: p.lockOnAngleDot - 0.25f;
		if (forwardDot < minimumForwardDot) {
			return;
		}

		Vector3 screenPos = CG2::Engine::MyMath::WorldToScreen(
			worldPos,
			activeCamera->GetViewProjectionMatrix(),
			screenWidth,
			screenHeight);

		if (screenPos.z < 0.0f || screenPos.z > 1.0f) {
			return;
		}

		if (screenPos.x < -20.0f || screenPos.x > screenWidth + 20.0f ||
			screenPos.y < -20.0f || screenPos.y > screenHeight + 20.0f) {
			return;
		}

		candidates.push_back({ enemy, turretIndex, worldPos, screenPos });
	};

	for (const auto &enemy : (enemies)) {
		if (!enemy || enemy->IsDead()) continue;
		if (IsFighterReacquireBlocked(enemy)) continue;

		const size_t partCount = enemy->GetLockOnPartCount();
		if (partCount > 0) {
			for (size_t i = 0; i < partCount; ++i) {
				if (enemy->IsLockOnPartAvailable(i)) {
					addCandidateIfValid(enemy, static_cast<int>(i), enemy->GetLockOnPartPosition(i));
				}
			}
			addCandidateIfValid(enemy, -1, enemy->GetBodyLockOnPosition());
		} else {
			addCandidateIfValid(enemy, -1, enemy->GetAimPosition());
		}
	}

	if (candidates.empty()) {
		ReleaseCurrentLock(false);
		return;
	}

	// 画面のX座標（左から右へ）でソート
	std::sort(candidates.begin(), candidates.end(), [](const Candidate &a, const Candidate &b) {
		return a.screenPos.x < b.screenPos.x;
	});

	// 現在のロック対象のインデックスを特定
	int currentIndex = -1;
	for (int i = 0; i < static_cast<int>(candidates.size()); ++i) {
		if (candidates[i].enemy == context_.targetSelection->GetLockedEnemy() &&
			candidates[i].turretIndex == context_.targetSelection->GetLockedBossTurretIndex()) {
			currentIndex = i;
			break;
		}
	}

	if (currentIndex >= 0) {
		if (candidates.size() == 1) {
			// 切替先がない場合は現在のロックを維持する。
			return;
		}
		// 次の対象へ切り替え
		int nextIndex = (currentIndex + 1) % static_cast<int>(candidates.size());
		context_.targetSelection->SetLockedTarget(candidates[nextIndex].enemy, candidates[nextIndex].turretIndex);
	} else {
		// 画面中央に最も近い対象を選択
		const float centerX = screenWidth * 0.5f;
		const float centerY = screenHeight * 0.5f;
		int bestIdx = 0;
		float bestDistSq = (std::numeric_limits<float>::max)();
		for (int i = 0; i < static_cast<int>(candidates.size()); ++i) {
			float dx = candidates[i].screenPos.x - centerX;
			float dy = candidates[i].screenPos.y - centerY;
			float d2 = dx * dx + dy * dy;
			if (d2 < bestDistSq) {
				bestDistSq = d2;
				bestIdx = i;
			}
		}
		context_.targetSelection->SetLockedTarget(candidates[bestIdx].enemy, candidates[bestIdx].turretIndex);
	}

	if (const Enemy* lockedEnemy = context_.targetSelection->GetLockedEnemy()) {
		if (context_.notifyEnemyLocked) context_.notifyEnemyLocked(lockedEnemy);
	}
	context_.targetSelection->ClearAimAssist();
	if (context_.resetCinematicLockOnCamera) { context_.resetCinematicLockOnCamera(); }
}

const Enemy*LockOnManager::FindLockOnTarget(CG2::Engine::Camera *activeCamera) {
	const auto enemies = context_.readEnemies ? context_.readEnemies() : CG2::Engine::ObjectView<const Enemy>{};

	if (!context_.player || !activeCamera || context_.player->IsDead()) {
		return nullptr;
	}
	const Vector3 playerPosition = context_.player->GetPosition();
	const Vector3 playerForward = CG2::Engine::MyMath::Normalize(context_.player->GetForwardVector());
	const bool isFighter = context_.player->GetCurrentMode() == PlayerMode::Fighter;
	const Enemy*nearestAliveEnemy = nullptr;
	float nearestAliveDistSq = (std::numeric_limits<float>::max)();
	const Enemy*bestFrontEnemy = nullptr;
	float bestFrontScore = (std::numeric_limits<float>::max)();
	const Enemy*bestScreenEnemy = nullptr;
	float bestScreenScore = (std::numeric_limits<float>::max)();

	PlayerModeParams p = context_.player->GetModeParams(context_.player->GetCurrentMode());
	float maxDistSq = p.maxLockOnDistance * p.maxLockOnDistance;
	
	const bool isJammed = IsPlayerJammed(activeCamera);
	const float maxJammedDistanceSq = maxDistSq * 0.04f;
	const float effectiveMaxDistSq = isJammed ? maxJammedDistanceSq : maxDistSq;

	float minX = 0.0f;
	float minY = 0.0f;
	float maxX = 0.0f;
	float maxY = 0.0f;
	const bool hasOverlayBounds = activeCamera && GetOverlayBounds(minX, minY, maxX, maxY);
	const float screenWidth = maxX - minX;
	const float screenHeight = maxY - minY;
	const bool isGerwalk = context_.player->GetCurrentMode() == PlayerMode::Gerwalk;

	for (const auto &enemy : (enemies)) {
		if (!enemy || enemy->IsDead()) continue;
		if (IsFighterReacquireBlocked(enemy)) continue;
		if (isGerwalk) {
			if (!hasOverlayBounds || screenWidth <= 0.0f || screenHeight <= 0.0f) continue;
			const Vector3 target = enemy->GetBodyLockOnPosition();
			if (!CanFrameGerwalkTarget(*context_.player, target, screenWidth / screenHeight) ||
				!AreBothVisibleInCamera(*activeCamera, context_.player->GetOBB().center,
					target, screenWidth, screenHeight)) continue;
		}

		const Vector3 toEnemy = SubtractVector3(enemy->GetPosition(), playerPosition);
		const float distSq = LengthSqVector3(toEnemy);
		if (distSq > effectiveMaxDistSq) {
			continue;
		}
		if (context_.player->GetCurrentMode() == PlayerMode::Fighter) {
			const float minimumDistance = context_.player->GetCollisionRadius()
				+ enemy->GetCollisionRadius() + kFighterLockSafetyMargin;
			if (distSq <= minimumDistance * minimumDistance) continue;
		}

		const Vector3 direction = CG2::Engine::MyMath::Normalize(toEnemy);
		const float forwardDot = CG2::Engine::MyMath::Dot(playerForward, direction);
		// ファイターは機首前方のロック角度内だけを自動取得する。
		// 角度設定が負でも背後の敵を候補に入れない。
		if (isFighter && forwardDot < (std::max)(p.lockOnAngleDot, 0.0f)) continue;
		if (distSq < nearestAliveDistSq) {
			nearestAliveDistSq = distSq;
			nearestAliveEnemy = enemy;
		}
		if (forwardDot >= p.lockOnAngleDot) {
			const float frontScore = isFighter
				? (1.0f - forwardDot) * 1000.0f + distSq * 0.001f
				: distSq * 0.01f - forwardDot * 1000.0f;
			if (frontScore < bestFrontScore) {
				bestFrontScore = frontScore;
				bestFrontEnemy = enemy;
			}
		}

		if (hasOverlayBounds && screenWidth > 0.0f && screenHeight > 0.0f && forwardDot >= p.lockOnAngleDot - 0.2f) {
			Vector3 targetPosition = enemy->GetAimPosition();
			const float collisionRadius = enemy->GetCollisionRadius();
			if (!enemy->IsBoss()) targetPosition.y += collisionRadius * 0.3f;
			Vector3 screenPosition = CG2::Engine::MyMath::WorldToScreen(
				targetPosition,
				activeCamera->GetViewProjectionMatrix(),
				screenWidth,
				screenHeight);

			if (screenPosition.z >= 0.0f && screenPosition.z <= 1.0f &&
				screenPosition.x >= 0.0f && screenPosition.x <= screenWidth &&
				screenPosition.y >= 0.0f && screenPosition.y <= screenHeight) {
				const float normalizedX = (screenPosition.x - screenWidth * 0.5f) / (screenWidth * 0.5f);
				const float normalizedY = (screenPosition.y - screenHeight * 0.5f) / (screenHeight * 0.5f);
				const float centerScore = normalizedX * normalizedX + normalizedY * normalizedY;
				const float screenScore = centerScore * 10000.0f + distSq * 0.002f - forwardDot * 150.0f;
				if (screenScore < bestScreenScore) {
					bestScreenScore = screenScore;
					bestScreenEnemy = enemy;
				}
			}
		}
	}

	// ファイターはカメラの向きではなく機首方向を優先する。
	// 前方候補がなければロックせず、背後の最寄り敵へ切り替えない。
	if (isFighter) {
		return bestFrontEnemy;
	}
	if (bestScreenEnemy) {
		return bestScreenEnemy;
	}
	if (bestFrontEnemy) {
		return bestFrontEnemy;
	}
	return nearestAliveEnemy;
}

bool LockOnManager::IsLockedEnemyAlive() const {
	const auto enemies = context_.readEnemies ? context_.readEnemies() : CG2::Engine::ObjectView<const Enemy>{};

	const Enemy* lockedEnemy = context_.targetSelection->GetLockedEnemy();
	if (!lockedEnemy) {
		return false;
	}

	const int turretIndex = context_.targetSelection->GetLockedBossTurretIndex();
	if (turretIndex >= 0) {
		return lockedEnemy->IsLockOnPartAvailable(static_cast<size_t>(turretIndex));
	}

	for (const auto &enemy : (enemies)) {
		if (enemy == lockedEnemy) {
			return !enemy->IsDead();
		}
	}

	return false;
}

void LockOnManager::SelectBossTurretForLock(CG2::Engine::Camera *activeCamera) {
	context_.targetSelection->SetLockedBossTurretIndex(-1);
	const Enemy* lockedEnemy = context_.targetSelection->GetLockedEnemy();
	if (!lockedEnemy || lockedEnemy->GetLockOnPartCount() == 0 || !activeCamera) return;

	float minX = 0.0f;
	float minY = 0.0f;
	float maxX = 0.0f;
	float maxY = 0.0f;
	if (!GetOverlayBounds(minX, minY, maxX, maxY)) return;
	const float width = maxX - minX;
	const float height = maxY - minY;
	if (width <= 0.0f || height <= 0.0f) return;

	float bestScore = (std::numeric_limits<float>::max)();
	for (size_t index = 0; index < lockedEnemy->GetLockOnPartCount(); ++index) {
		if (!lockedEnemy->IsLockOnPartAvailable(index)) continue;
		const Vector3 partPosition = lockedEnemy->GetLockOnPartPosition(index);
		if (context_.player->GetCurrentMode() == PlayerMode::Gerwalk &&
			(!CanFrameGerwalkTarget(*context_.player, partPosition, width / height) ||
			 !AreBothVisibleInCamera(*activeCamera, context_.player->GetOBB().center,
				 partPosition, width, height))) continue;
		const Vector3 screenPosition = CG2::Engine::MyMath::WorldToScreen(partPosition,
			activeCamera->GetViewProjectionMatrix(), width, height);
		if (screenPosition.z < 0.0f || screenPosition.z > 1.0f ||
			screenPosition.x < 0.0f || screenPosition.x > width ||
			screenPosition.y < 0.0f || screenPosition.y > height) continue;
		const float dx = screenPosition.x - width * 0.5f;
		const float dy = screenPosition.y - height * 0.5f;
		const float score = dx * dx + dy * dy;
		if (score < bestScore) {
			bestScore = score;
			context_.targetSelection->SetLockedBossTurretIndex(static_cast<int>(index));
		}
	}
}

bool LockOnManager::HasLockedBossTurret() const {
	return context_.targetSelection->HasLockedBossTurret() && IsLockedEnemyAlive();
}

Vector3 LockOnManager::GetLockedTargetPosition() const {
	const Enemy* lockedEnemy = context_.targetSelection->GetLockedEnemy();
	if (!lockedEnemy) {
		return Vector3{};
	}
	if (HasLockedBossTurret()) {
		return lockedEnemy->GetLockOnPartPosition(static_cast<size_t>(context_.targetSelection->GetLockedBossTurretIndex()));
	}
	return lockedEnemy->GetBodyLockOnPosition();
}

float LockOnManager::GetLockedTargetRadius() const {
	const Enemy* lockedEnemy = context_.targetSelection->GetLockedEnemy();
	if (!lockedEnemy) {
		return 1.0f;
	}
	if (HasLockedBossTurret()) {
		return lockedEnemy->GetLockOnPartRadius(static_cast<size_t>(context_.targetSelection->GetLockedBossTurretIndex()));
	}
	return lockedEnemy->GetCollisionRadius();
}

int LockOnManager::GetLockedBossTurretIndex() const {
	return HasLockedBossTurret() ? context_.targetSelection->GetLockedBossTurretIndex() : -1;
}

bool LockOnManager::IsPlayerJammed(CG2::Engine::Camera* activeCamera) const {
	return context_.player && context_.player->IsJammed();
}

const Enemy*LockOnManager::FindAimAssistTarget(CG2::Engine::Camera *activeCamera) {
	const auto enemies = context_.readEnemies ? context_.readEnemies() : CG2::Engine::ObjectView<const Enemy>{};

	if (!context_.player || !activeCamera || context_.player->IsDead()) {
		return nullptr;
	}

	float minX = 0.0f;
	float minY = 0.0f;
	float maxX = 0.0f;
	float maxY = 0.0f;
	if (!GetOverlayBounds(minX, minY, maxX, maxY)) {
		return nullptr;
	}

	const float screenWidth = maxX - minX;
	const float screenHeight = maxY - minY;
	if (screenWidth <= 0.0f || screenHeight <= 0.0f) {
		return nullptr;
	}

	PlayerModeParams p = context_.player->GetModeParams(context_.player->GetCurrentMode());
	const bool isFighter = context_.player->GetCurrentMode() == PlayerMode::Fighter;
	const Vector3 playerPosition = context_.player->GetPosition();
	const Vector3 playerForward = CG2::Engine::MyMath::Normalize(context_.player->GetForwardVector());
	float maxDistanceSq = p.maxLockOnDistance * p.maxLockOnDistance;
	if (IsPlayerJammed(activeCamera)) {
		maxDistanceSq *= 0.04f; // 距離を20%に制限 (0.2 * 0.2 = 0.04)
	}
	const float centerX = screenWidth * 0.5f;
	const float centerY = screenHeight * 0.5f;
	const bool isGerwalk = context_.player->GetCurrentMode() == PlayerMode::Gerwalk;
	const Enemy*bestTarget = nullptr;
	float bestScore = (std::numeric_limits<float>::max)();

	for (const auto &enemy : (enemies)) {
		if (!enemy || enemy->IsDead()) continue;
		if (IsFighterReacquireBlocked(enemy)) continue;

		const Vector3 toEnemy = SubtractVector3(enemy->GetPosition(), playerPosition);
		const float distSq = LengthSqVector3(toEnemy);
		if (distSq > maxDistanceSq) {
			continue;
		}
		if (context_.player->GetCurrentMode() == PlayerMode::Fighter) {
			const float minimumDistance = context_.player->GetCollisionRadius()
				+ enemy->GetCollisionRadius() + kFighterLockSafetyMargin;
			if (distSq <= minimumDistance * minimumDistance) continue;
		}

		const Vector3 direction = CG2::Engine::MyMath::Normalize(toEnemy);
		const float forwardDot = CG2::Engine::MyMath::Dot(playerForward, direction);
		const float minimumForwardDot = isFighter
			? (std::max)(p.lockOnAngleDot, 0.0f)
			: (std::min)(p.lockOnAngleDot, -0.3f);
		if (forwardDot < minimumForwardDot) {
			continue;
		}

		Vector3 targetPosition = enemy->GetAimPosition();
		const float collisionRadius = enemy->GetCollisionRadius();
		if (!enemy->IsBoss()) targetPosition.y += collisionRadius * 0.3f;
		if (isGerwalk &&
			(!CanFrameGerwalkTarget(*context_.player, targetPosition, screenWidth / screenHeight) ||
			 !AreBothVisibleInCamera(*activeCamera, context_.player->GetOBB().center,
				 targetPosition, screenWidth, screenHeight))) continue;

		Vector3 screenPosition = CG2::Engine::MyMath::WorldToScreen(
			targetPosition,
			activeCamera->GetViewProjectionMatrix(),
			screenWidth,
			screenHeight);

		if (screenPosition.z < 0.0f || screenPosition.z > 1.0f ||
			screenPosition.x < 0.0f || screenPosition.x > screenWidth ||
			screenPosition.y < 0.0f || screenPosition.y > screenHeight) {
			continue;
		}

		const float dx = screenPosition.x - centerX;
		const float dy = screenPosition.y - centerY;
		const float screenDistanceSq = dx * dx + dy * dy;
		const float assistRadius = kAimAssistScreenRadius + collisionRadius * 12.0f;
		if (screenDistanceSq > assistRadius * assistRadius) {
			continue;
		}

		const float score = screenDistanceSq + distSq * 0.01f - forwardDot * 40.0f;
		if (score < bestScore) {
			bestScore = score;
			bestTarget = enemy;
		}
	}

	return bestTarget;
}

bool LockOnManager::FindNextMultiLockTarget(CG2::Engine::Camera *activeCamera, MultiLockTarget &outTarget) const {
	return MultiLockController{}.FindNextTarget(context_, activeCamera, outTarget);
}

void LockOnManager::BeginMultiLock() {
	MultiLockController{}.Begin(context_);
}

void LockOnManager::PruneMultiLockTargets() {
	MultiLockController{}.PruneTargets(context_);
}

void LockOnManager::UpdateMultiLock(CG2::Engine::Camera *activeCamera) {
	MultiLockController{}.Update(context_, activeCamera);
}

void LockOnManager::FireMultiLockMissiles() {
	MultiLockController{}.FireMissiles(context_, IsLockedEnemyAlive(), GetLockedTargetPosition());
}

void LockOnManager::CancelMultiLock() {
	MultiLockController{}.Cancel(context_);
}

#include "PlayerWeaponController.h"

#include "AmmoManager.h"
#include "GameplayAudioController.h"
#include "GameplayBalanceSettingsManager.h"
#include "LockOnManager.h"
#include "MissilePresetManager.h"
#include "MultiLockChargeState.h"
#include "SongFlightTrailRenderer.h"
#include "SongState.h"
#include "SpecialAttackState.h"
#include "TargetSelectionState.h"
#include "TutorialPhaseController.h"
#include "TutorialProgressTracker.h"
#include "Game/Player/Player.h"
#include "Game/enemy/Boss.h"
#include "Game/enemy/Enemy.h"
#include "engine/Audio/AudioManager.h"
#include "engine/Camera/Camera.h"
#include "engine/Camera/FlyCamera.h"
#include "engine/Input/Input.h"
#include "engine/Particle/ParticleManager.h"
#include "engine/math/MyMath.h"
#include "engine/base/WinApp.h"

#include <algorithm>
#include <cmath>

namespace {
constexpr char kSongBurstParticleGroup[] = "songSparkle";
constexpr int kSpecialHomingSalvoCount = 16;
constexpr float kSpecialHomingSalvoSpacing = 0.28f;
constexpr int kSpecialSalvoMaxTurnWaitFrames = 90;
constexpr float kSpecialAttackFacingDot = 0.9659f; // 約15度

bool GetSpecialLockScreenBounds(float& minX, float& minY, float& maxX, float& maxY) {
	if (CG2::Engine::FlyCamera::GetGameViewBounds(minX, minY, maxX, maxY) && maxX > minX && maxY > minY) {
		return true;
	}
	minX = 0.0f;
	minY = 0.0f;
	maxX = static_cast<float>(CG2::Engine::WinApp::GetClientWidth());
	maxY = static_cast<float>(CG2::Engine::WinApp::GetClientHeight());
	return maxX > minX && maxY > minY;
}

Vector3 AddVector3(const Vector3& lhs, const Vector3& rhs) {
	return { lhs.x + rhs.x, lhs.y + rhs.y, lhs.z + rhs.z };
}

Vector3 SubtractVector3(const Vector3& lhs, const Vector3& rhs) {
	return { lhs.x - rhs.x, lhs.y - rhs.y, lhs.z - rhs.z };
}

float LengthSqVector3(const Vector3& v) {
	return v.x * v.x + v.y * v.y + v.z * v.z;
}

Vector3 NormalizeOrVector3(const Vector3& v, const Vector3& fallback) {
	const float len = std::sqrt(LengthSqVector3(v));
	if (len <= 0.0001f) {
		return fallback;
	}
	return { v.x / len, v.y / len, v.z / len };
}

bool IsFacingSpecialTarget(const PlayerSpecialSongContext& context) {
	if (!context.player || !context.targetSelection) return true;
	const Enemy* target = context.targetSelection->GetLockedEnemy();
	if (!target || target->IsDead()) return true;
	Vector3 targetPosition = target->GetBodyLockOnPosition();
	const int partIndex = context.targetSelection->GetLockedBossTurretIndex();
	if (partIndex >= 0 && target->IsLockOnPartAvailable(static_cast<size_t>(partIndex))) {
		targetPosition = target->GetLockOnPartPosition(static_cast<size_t>(partIndex));
	}
	const Vector3 toTarget = SubtractVector3(targetPosition, context.player->GetPosition());
	if (LengthSqVector3(toTarget) <= 0.0001f) return true;
	const Vector3 direction = NormalizeOrVector3(toTarget, { 0.0f, 0.0f, 1.0f });
	const float yaw = std::atan2(direction.x, direction.z);
	const float pitch = std::clamp(-std::asin(std::clamp(direction.y, -1.0f, 1.0f)), -1.2f, 1.2f);
	const Vector3 achievableDirection{
		std::sin(yaw) * std::cos(pitch), -std::sin(pitch), std::cos(yaw) * std::cos(pitch) };
	return CG2::Engine::MyMath::Dot(context.player->GetAttackDirection(), achievableDirection) >= kSpecialAttackFacingDot;
}
} // namespace

void PlayerWeaponController::Reset() {
	normalFireCooldownTimer_ = 0;
	specialSalvoWaitFrames_ = 0;
	specialMultiLockTargets_.clear();
}

void PlayerWeaponController::RemoveSpecialLockTarget(const Enemy* enemy) {
	if (!enemy) return;
	specialMultiLockTargets_.erase(std::remove_if(specialMultiLockTargets_.begin(),
		specialMultiLockTargets_.end(), [enemy](const MultiLockTarget& target) {
			return target.enemy == enemy;
		}), specialMultiLockTargets_.end());
}

void PlayerWeaponController::RefreshSpecialMultiLockTargets(const PlayerSpecialSongContext& context) {
	if (!context.activeCamera || !context.enemies) return;
	float minX = 0.0f, minY = 0.0f, maxX = 0.0f, maxY = 0.0f;
	if (!GetSpecialLockScreenBounds(minX, minY, maxX, maxY)) return;
	const float width = maxX - minX;
	const float height = maxY - minY;
	if (width <= 0.0f || height <= 0.0f) return;

	for (const auto& enemy : context.enemies) {
		if (!enemy || enemy->IsDead()) continue;
		Vector3 aimPoint = enemy->GetAimPosition();
		if (!enemy->IsBoss()) aimPoint.y += enemy->GetCollisionRadius() * 0.3f;
		const Vector3 screen = CG2::Engine::MyMath::WorldToScreen(
			aimPoint, context.activeCamera->GetViewProjectionMatrix(), width, height);
		if (!std::isfinite(screen.x) || !std::isfinite(screen.y) || !std::isfinite(screen.z) ||
			screen.z < 0.0f || screen.z > 1.0f ||
			screen.x < 0.0f || screen.x > width || screen.y < 0.0f || screen.y > height) continue;
		const bool alreadyLocked = std::any_of(specialMultiLockTargets_.begin(),
			specialMultiLockTargets_.end(), [enemy](const MultiLockTarget& target) {
				return target.enemy == enemy;
			});
		if (!alreadyLocked) specialMultiLockTargets_.push_back({ enemy, -1, aimPoint, false });
	}
}

void PlayerWeaponController::AcquireNearestEnemyLockIfNeeded(const PlayerSpecialSongContext& context) const {
	if (!context.targetSelection || !context.player || !context.enemies) {
		return;
	}
	if (context.targetSelection->HasAliveLockedEnemy()) {
		return;
	}

	context.targetSelection->ClearLockedTarget();
	float minDistanceSq = 100000000.0f;
	const Enemy* nearestEnemy = nullptr;
	const Vector3 playerPos = context.player->GetPosition();
	for (const auto& enemy : context.enemies) {
		if (!enemy || enemy->IsDead()) {
			continue;
		}
		const Vector3 difference = SubtractVector3(enemy->GetPosition(), playerPos);
		const float distanceSq = LengthSqVector3(difference);
		if (distanceSq < minDistanceSq) {
			minDistanceSq = distanceSq;
			nearestEnemy = enemy;
		}
	}
	context.targetSelection->SetLockedTarget(nearestEnemy, -1);
}

void PlayerWeaponController::FireHomingSalvoAtLockedTarget(const PlayerSpecialSongContext& context) const {
	if (!context.missilePresetManager || !context.targetSelection) {
		return;
	}
	std::vector<MultiLockTarget> targets;
	for (const MultiLockTarget& locked : specialMultiLockTargets_) {
		if (!locked.enemy || !context.enemies) continue;
		for (const auto& enemy : context.enemies) {
			if (enemy == locked.enemy && !enemy->IsDead()) {
				targets.push_back(locked);
				break;
			}
		}
	}
	if (targets.empty()) {
		// 画面内に候補がいなければ従来の単体ロックを使う。
		const Enemy* target = context.targetSelection->GetLockedEnemy();
		if (!target || target->IsDead()) return;
		const int partIndex = context.targetSelection->GetLockedBossTurretIndex();
		Vector3 point{};
		if (partIndex >= 0 && target->IsLockOnPartAvailable(static_cast<size_t>(partIndex))) {
			point = target->GetLockOnPartPosition(static_cast<size_t>(partIndex));
			targets.push_back({ target, partIndex, point, true });
		} else {
			targets.push_back({ target, -1, target->GetAimPosition(), false });
		}
	}
	const int missileCount = (std::max)(kSpecialHomingSalvoCount, static_cast<int>(targets.size()));
	for (int index = 0; index < missileCount; ++index) {
		const MultiLockTarget& target = targets[static_cast<size_t>(index) % targets.size()];
		const float horizontalOffset = (static_cast<float>(index % kSpecialHomingSalvoCount) -
			(static_cast<float>(kSpecialHomingSalvoCount) - 1.0f) * 0.5f) * kSpecialHomingSalvoSpacing;
		context.missilePresetManager->FirePlayerMissile(MissileType::MissileWithTrail,
			target.enemy, horizontalOffset, false, target.hasTargetPoint ? &target.targetPoint : nullptr, true);
	}
}

void PlayerWeaponController::UpdateSpecialAndSong(const PlayerSpecialSongContext& context) {
	if (!context.balanceSettings || !context.specialAttackState || !context.songState) {
		return;
	}

	const GameplayBalanceSettings& balance = *context.balanceSettings;
	SpecialAttackState& specialAttackState = *context.specialAttackState;
	SongState& songState = *context.songState;
	if (context.isGameOverActive) {
		specialAttackState.Cancel();
		if (context.player) context.player->SetSpecialAttackActive(false);
		specialMultiLockTargets_.clear();
		return;
	}
	// ポーズ・編集停止中はカットイン、発射、ゲージ回復も進めない。
	if (!context.shouldUpdateGame) return;

	if (context.shouldUpdateGame && context.canUsePlayerInput && !specialAttackState.IsActive()) {
		if (context.ammoManager) {
			const float reloadRate = context.player
				? context.player->GetModeParams(context.player->GetCurrentMode()).missileReloadRateMultiplier
				: 1.0f;
			context.ammoManager->UpdateAutoReload(reloadRate);
		}
	}

	if (!context.isGameOverActive && context.shouldUpdateGame && context.canUsePlayerInput &&
		specialAttackState.CanStart(balance.specialAttackCost) &&
		CG2::Engine::Input::GetInstance()->TriggerAction(CG2::Engine::PlayerAction::SpecialAttack) &&
		specialAttackState.TryStart(balance.specialAttackCost, balance.specialAttackCutInFrames)) {
		if (context.player) {
			context.player->ChangeMode(PlayerMode::Gerwalk, true);
			context.player->SetSpecialAttackActive(true);
		}
		specialSalvoWaitFrames_ = 0;
		specialMultiLockTargets_.clear();
		AcquireNearestEnemyLockIfNeeded(context);
	}

	if (!context.isGameOverActive && context.shouldUpdateGame && context.canUsePlayerInput &&
		songState.CanActivate() && CG2::Engine::Input::GetInstance()->TriggerAction(CG2::Engine::PlayerAction::Song) &&
		songState.TryActivate()) {
		if (context.songFlightTrailRenderer) {
			context.songFlightTrailRenderer->Reset();
		}
		if (context.player) {
			context.player->SetSongActive(true);
		}
		// 発動直前にリロード中だった弾倉も即座に満タンへ戻す。以降は
		// TryConsumeAmmo() が消費を通さないので、歌の終了まで弾数は減らない。
		if (context.ammoManager) {
			context.ammoManager->ReloadAll();
		}
		if (context.player && context.particleManager) {
			const Vector3 forward = NormalizeOrVector3(context.player->GetForwardVector(), { 0.0f, 0.0f, 1.0f });
			const Vector3 burstOrigin = AddVector3(context.player->GetPosition(), { 0.0f, 0.20f, 0.0f });
			context.particleManager->EmitDirectionalBurst(
				kSongBurstParticleGroup, burstOrigin, { -forward.x, 0.34f - forward.y, -forward.z }, 40,
				{ 1.0f, 0.76f, 0.08f, 1.0f }, 0.86f,
				0.20f, 0.10f, 0.090f, 0.038f, 0.35f, 0.72f, 0.35f);
		}
		if (context.audioController) {
			context.audioController->SetSongActive(true);
		}
	}

	if (songState.IsActive() && context.shouldUpdateGame) {
		if (songState.Advance(balance.songDurationFrames)) {
			if (context.songFlightTrailRenderer) {
				context.songFlightTrailRenderer->Reset();
			}
			if (context.player) {
				context.player->SetSongActive(false);
			}
			if (context.audioController) {
				context.audioController->SetSongActive(false);
			}
		}
	}

	if (specialAttackState.IsActive()) {
		AcquireNearestEnemyLockIfNeeded(context);
		if (context.player) {
			context.player->SetSpecialAttackPresentation(specialAttackState.GetCutInProgress(),
				specialAttackState.GetFiringFrame(), balance.specialAttackDurationFrames);
		}

		const int firingFrame = specialAttackState.GetFiringFrame();
		const int firingDuration = (std::max)(1, balance.specialAttackDurationFrames);
		// 前半2/3は通常弾の連射、残りは溜めに使う。最終フレームでのみ誘導弾を一斉発射する。
		const int normalFireEndFrame = firingDuration * 2 / 3;
		const int homingSalvoFrame = firingDuration - 1;
		if (firingFrame >= normalFireEndFrame && firingFrame <= homingSalvoFrame) {
			RefreshSpecialMultiLockTargets(context);
		}
		if (firingFrame >= 0 && firingFrame < normalFireEndFrame &&
			specialAttackState.IsFireFrame(balance.specialAttackFireIntervalFrames) && context.missilePresetManager) {
			const Enemy* normalTarget = context.targetSelection
				? context.targetSelection->GetLockedEnemy()
				: nullptr;
			if (normalTarget && normalTarget->IsDead()) {
				normalTarget = nullptr;
			}
			if (!normalTarget || IsFacingSpecialTarget(context)) {
				context.missilePresetManager->FirePlayerMissile(MissileType::Normal, normalTarget, 0.0f, false);
			}
		} else if (firingFrame == homingSalvoFrame) {
			// 対象が切り替わった直後は、機体が向くまで最終斉射を待つ。
			// 敵が高速で周回しても必殺技が終わらなくならないよう待機時間に上限を設ける。
			if (!IsFacingSpecialTarget(context) && specialSalvoWaitFrames_ < kSpecialSalvoMaxTurnWaitFrames) {
				++specialSalvoWaitFrames_;
				return;
			}
			FireHomingSalvoAtLockedTarget(context);
			specialMultiLockTargets_.clear();
		}
		if (specialAttackState.Advance(balance.specialAttackDurationFrames)) {
			if (context.player) {
				context.player->SetSpecialAttackActive(false);
			}
		}
	} else {
		specialMultiLockTargets_.clear();
		specialAttackState.Recover(balance.spGaugeRecoveryPerSecond / 60.0f);
	}
}

void PlayerWeaponController::UpdateWeaponInput(const PlayerWeaponInputContext& context) {
	// 回避開始は移動更新で一度だけ記録される。武器入力が停止中でも消費して持ち越さない。
	const bool launchDodgeMissiles = context.player && context.player->ConsumeDodgeMissileLaunch();
	if (!context.specialAttackState || !context.multiLockChargeState || !context.lockOnManager) {
		return;
	}

	if (context.allowWeaponInput && context.player && !context.isGameOverActive && !context.specialAttackState->IsActive()) {
		if (launchDodgeMissiles && context.missilePresetManager) {
			const Enemy* target = context.lockedEnemy && context.lockOnManager->IsLockedEnemyAlive()
				? context.lockedEnemy : nullptr;
			Vector3 targetPoint{};
			const Vector3* targetPointPtr = nullptr;
			if (target && context.lockOnManager->HasLockedBossTurret()) {
				targetPoint = context.lockOnManager->GetLockedTargetPosition();
				targetPointPtr = &targetPoint;
			}
			for (float offset : { -0.35f, 0.35f }) {
				context.missilePresetManager->FirePlayerMissile(
					MissileType::MissileWithTrail, target, offset, false, targetPointPtr);
			}
		}
		CG2::Engine::Input* input = CG2::Engine::Input::GetInstance();

		// 通常射撃（長押しで連射可能）
		const bool isNormalFirePushed = input->PushMouseButton(0) || input->PushAction(CG2::Engine::PlayerAction::NormalFire);
		if (isNormalFirePushed) {
			if (normalFireCooldownTimer_ <= 0 && context.missilePresetManager) {
				const Enemy* aimTarget = nullptr;
				Vector3 lockedTargetPosition{};
				const Vector3* lockedTargetPoint = nullptr;
				const bool fireAlongFighterForward =
					context.player->GetCurrentMode() == PlayerMode::Fighter;
				// ファイターの通常弾は、ロックオンの誘導補正を使わず機体正面へ直進する。
				// ガウォーク・バトロイドは従来どおりロック対象へ照準補正する。
				if (!fireAlongFighterForward && context.lockedEnemy && context.lockOnManager->IsLockedEnemyAlive()) {
					aimTarget = context.lockedEnemy;
					if (context.lockedEnemy->IsBoss()) {
						lockedTargetPosition = context.lockOnManager->GetLockedTargetPosition();
						lockedTargetPoint = &lockedTargetPosition;
					}
				} else if (!fireAlongFighterForward && context.aimAssistEnemy) {
					aimTarget = context.aimAssistEnemy;
				}
				const bool isGerwalk = context.player->GetCurrentMode() == PlayerMode::Gerwalk;
				const float firstOffset = isGerwalk ? -0.35f : 0.0f;
				if (context.missilePresetManager->FirePlayerMissile(
					MissileType::Normal, aimTarget, firstOffset, true, lockedTargetPoint)) {
					// ガウォークは左右から2発発射し、それぞれ弾薬を1発分消費する。
					// 残弾が1発なら2発目だけ発射されない。
					if (isGerwalk) {
						context.missilePresetManager->FirePlayerMissile(
							MissileType::Normal, aimTarget, 0.35f, true, lockedTargetPoint);
					}
					if (context.tutorialController && context.tutorialProgress &&
						context.tutorialController->IsEnabled() &&
						context.tutorialController->GetPhase() == TutorialPhase::NormalFire) {
						context.tutorialProgress->RecordNormalShot();
					}
					const float fireRate = context.player->GetModeParams(context.player->GetCurrentMode()).normalFireRateMultiplier;
					normalFireCooldownTimer_ = (std::max)(1, static_cast<int>(std::round(8.0f / fireRate)));
				}
			}
		} else {
			normalFireCooldownTimer_ = 0;
		}

		if (normalFireCooldownTimer_ > 0) {
			--normalFireCooldownTimer_;
		}

		// 右クリックはホーミングミサイル射撃 (全モード共通)
		if (input->TriggerMouseButton(1) || input->TriggerAction(CG2::Engine::PlayerAction::HomingFire)) {
			context.lockOnManager->BeginMultiLock();
		}
		if (context.multiLockChargeState->IsCharging() && (input->PushMouseButton(1) || input->PushAction(CG2::Engine::PlayerAction::HomingFire))) {
			context.lockOnManager->UpdateMultiLock(context.activeCamera);
		}
		if (context.multiLockChargeState->IsCharging() && !input->PushMouseButton(1) && !input->PushAction(CG2::Engine::PlayerAction::HomingFire)) {
			context.lockOnManager->FireMultiLockMissiles();
		}
	} else if (context.multiLockChargeState->IsCharging()) {
		context.lockOnManager->CancelMultiLock();
	}
}

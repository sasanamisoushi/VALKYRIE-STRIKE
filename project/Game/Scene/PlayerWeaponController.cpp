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
#include "engine/Input/Input.h"
#include "engine/Particle/ParticleManager.h"
#include "engine/math/MyMath.h"

#include <cmath>

namespace {
constexpr char kSongBurstParticleGroup[] = "songSparkle";
constexpr int kSpecialHomingSalvoCount = 8;
constexpr float kSpecialHomingSalvoSpacing = 0.28f;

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
} // namespace

void PlayerWeaponController::Reset() {
	normalFireCooldownTimer_ = 0;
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

	const Enemy* target = context.targetSelection->GetLockedEnemy();
	if (!target || target->IsDead()) {
		return;
	}

	// ボスの部位をロックしている場合は、その部位を追尾・命中先として渡す。
	// 通常敵およびボス本体は Enemy 自身を渡せば GetAimPosition() を追い続ける。
	Vector3 targetPoint{};
	const Vector3* targetPointPtr = nullptr;
	const int lockedPartIndex = context.targetSelection->GetLockedBossTurretIndex();
	if (lockedPartIndex >= 0 && target->IsLockOnPartAvailable(static_cast<size_t>(lockedPartIndex))) {
		targetPoint = target->GetLockOnPartPosition(static_cast<size_t>(lockedPartIndex));
		targetPointPtr = &targetPoint;
	}

	const float center = (static_cast<float>(kSpecialHomingSalvoCount) - 1.0f) * 0.5f;
	for (int index = 0; index < kSpecialHomingSalvoCount; ++index) {
		const float horizontalOffset = (static_cast<float>(index) - center) * kSpecialHomingSalvoSpacing;
		context.missilePresetManager->FirePlayerMissile(
			MissileType::MissileWithTrail, target, horizontalOffset, false, targetPointPtr);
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
		Input::GetInstance()->TriggerAction(PlayerAction::SpecialAttack) &&
		specialAttackState.TryStart(balance.specialAttackCost, balance.specialAttackCutInFrames)) {
		if (context.player) {
			context.player->ChangeMode(PlayerMode::Gerwalk, true);
			context.player->SetSpecialAttackActive(true);
		}
		AcquireNearestEnemyLockIfNeeded(context);
	}

	if (!context.isGameOverActive && context.shouldUpdateGame && context.canUsePlayerInput &&
		songState.CanActivate() && Input::GetInstance()->TriggerAction(PlayerAction::Song) &&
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
		if (firingFrame >= 0 && firingFrame < normalFireEndFrame &&
			specialAttackState.IsFireFrame(balance.specialAttackFireIntervalFrames) && context.missilePresetManager) {
			const Enemy* normalTarget = context.targetSelection
				? context.targetSelection->GetLockedEnemy()
				: nullptr;
			if (normalTarget && normalTarget->IsDead()) {
				normalTarget = nullptr;
			}
			context.missilePresetManager->FirePlayerMissile(MissileType::Normal, normalTarget, 0.0f, false);
		} else if (firingFrame == homingSalvoFrame) {
			FireHomingSalvoAtLockedTarget(context);
		}
		if (specialAttackState.Advance(balance.specialAttackDurationFrames)) {
			if (context.player) {
				context.player->SetSpecialAttackActive(false);
			}
		}
	} else {
		specialAttackState.Recover(balance.spGaugeRecoveryPerSecond / 60.0f);
	}
}

void PlayerWeaponController::UpdateWeaponInput(const PlayerWeaponInputContext& context) {
	if (!context.specialAttackState || !context.multiLockChargeState || !context.lockOnManager) {
		return;
	}

	if (context.allowWeaponInput && context.player && !context.isGameOverActive && !context.specialAttackState->IsActive()) {
		Input* input = Input::GetInstance();

		// 通常射撃（長押しで連射可能）
		const bool isNormalFirePushed = input->PushMouseButton(0) || input->PushAction(PlayerAction::NormalFire);
		if (isNormalFirePushed) {
			if (normalFireCooldownTimer_ <= 0 && context.missilePresetManager) {
				const Enemy* aimTarget = nullptr;
				Vector3 lockedTargetPosition{};
				const Vector3* lockedTargetPoint = nullptr;
				if (context.lockedEnemy && context.lockOnManager->IsLockedEnemyAlive()) {
					aimTarget = context.lockedEnemy;
					if (context.lockedEnemy->IsBoss()) {
						lockedTargetPosition = context.lockOnManager->GetLockedTargetPosition();
						lockedTargetPoint = &lockedTargetPosition;
					}
				} else if (context.aimAssistEnemy) {
					aimTarget = context.aimAssistEnemy;
				}
				if (context.missilePresetManager->FirePlayerMissile(MissileType::Normal, aimTarget, 0.0f, true, lockedTargetPoint)) {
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
		if (input->TriggerMouseButton(1) || input->TriggerAction(PlayerAction::HomingFire)) {
			context.lockOnManager->BeginMultiLock();
		}
		if (context.multiLockChargeState->IsCharging() && (input->PushMouseButton(1) || input->PushAction(PlayerAction::HomingFire))) {
			context.lockOnManager->UpdateMultiLock(context.activeCamera);
		}
		if (context.multiLockChargeState->IsCharging() && !input->PushMouseButton(1) && !input->PushAction(PlayerAction::HomingFire)) {
			context.lockOnManager->FireMultiLockMissiles();
		}
	} else if (context.multiLockChargeState->IsCharging()) {
		context.lockOnManager->CancelMultiLock();
	}
}

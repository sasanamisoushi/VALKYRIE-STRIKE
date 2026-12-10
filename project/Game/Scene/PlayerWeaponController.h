#pragma once
#include "engine/Utility/ObjectView.h"
#include "MultiLockTarget.h"

#include <list>
#include <memory>
#include <vector>

class AmmoManager;
namespace CG2::Engine { class Camera; }
class Enemy;
class LockOnManager;
class MissilePresetManager;
class MultiLockChargeState;
namespace CG2::Engine { class ParticleManager; }
class Player;
class SongFlightTrailRenderer;
class SongState;
class SpecialAttackState;
class TargetSelectionState;
class TutorialPhaseController;
class TutorialProgressTracker;
class GameplayAudioController;
struct GameplayBalanceSettings;

// 必殺技・歌の発動・更新・終了および自動リロードに必要な文脈。
struct PlayerSpecialSongContext {
	bool shouldUpdateGame = false;
	bool canUsePlayerInput = false;
	bool isGameOverActive = false;
	const GameplayBalanceSettings* balanceSettings = nullptr;
	Player* player = nullptr;
	CG2::Engine::Camera* activeCamera = nullptr;
	CG2::Engine::ObjectView<const Enemy> enemies = nullptr;
	TargetSelectionState* targetSelection = nullptr;
	AmmoManager* ammoManager = nullptr;
	MissilePresetManager* missilePresetManager = nullptr;
	CG2::Engine::ParticleManager* particleManager = nullptr;
	SongFlightTrailRenderer* songFlightTrailRenderer = nullptr;
	SpecialAttackState* specialAttackState = nullptr;
	SongState* songState = nullptr;
	GameplayAudioController* audioController = nullptr;
};

// 通常射撃・連射クールダウン・ホーミング／マルチロック操作に必要な文脈。
struct PlayerWeaponInputContext {
	bool allowWeaponInput = false;
	bool isGameOverActive = false;
	Player* player = nullptr;
	CG2::Engine::Camera* activeCamera = nullptr;
	const Enemy* lockedEnemy = nullptr;
	const Enemy* aimAssistEnemy = nullptr;
	LockOnManager* lockOnManager = nullptr;
	MissilePresetManager* missilePresetManager = nullptr;
	const SpecialAttackState* specialAttackState = nullptr;
	const MultiLockChargeState* multiLockChargeState = nullptr;
	const TutorialPhaseController* tutorialController = nullptr;
	TutorialProgressTracker* tutorialProgress = nullptr;
};

// プレイヤーの武器入力（通常射撃・連射・ホーミング／マルチロック）と
// 必殺技・歌の開始／更新／終了を一括管理する。
class PlayerWeaponController {
public:
	void Reset();
	void UpdateSpecialAndSong(const PlayerSpecialSongContext& context);
	void UpdateWeaponInput(const PlayerWeaponInputContext& context);
	const std::vector<MultiLockTarget>& GetSpecialMultiLockTargets() const { return specialMultiLockTargets_; }
	void RemoveSpecialLockTarget(const Enemy* enemy);
	void ClearSpecialLockTargets() { specialMultiLockTargets_.clear(); }

private:
	void AcquireNearestEnemyLockIfNeeded(const PlayerSpecialSongContext& context) const;
	void FireHomingSalvoAtLockedTarget(const PlayerSpecialSongContext& context) const;
	void RefreshSpecialMultiLockTargets(const PlayerSpecialSongContext& context);

	int normalFireCooldownTimer_ = 0;
	int specialSalvoWaitFrames_ = 0;
	std::vector<MultiLockTarget> specialMultiLockTargets_;
};

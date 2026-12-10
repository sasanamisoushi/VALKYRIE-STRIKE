#pragma once
#include "engine/Utility/ObjectView.h"

#include <functional>
#include <list>
#include <memory>
#include <string>
#include <vector>
#include "engine/Camera/Camera.h"
#include "Game/enemy/Enemy.h"
#include "Game/Player/Player.h"
#include "Game/bullet/Missile.h"
#include "Game/Scene/MultiLockTarget.h"
#include "externals/json.hpp"

class TargetSelectionState;
class MultiLockChargeState;
class MissilePresetManager;
class TutorialPhaseController;
class TutorialProgressTracker;

struct LockOnSceneContext {
	Player* player = nullptr;
	std::function<CG2::Engine::ObjectView<const Enemy>()> readEnemies;
	std::function<void(const Enemy*)> notifyEnemyLocked;
	TargetSelectionState* targetSelection = nullptr;
	MultiLockChargeState* multiLockChargeState = nullptr;
	MissilePresetManager* missilePresetManager = nullptr;
	const TutorialPhaseController* tutorialController = nullptr;
	TutorialProgressTracker* tutorialProgress = nullptr;
	std::function<bool()> isTitleBackgroundMode;
	std::function<void()> resetCinematicLockOnCamera;
};

class LockOnManager {
public:
	explicit LockOnManager(LockOnSceneContext context);
	void UpdateLockOn(CG2::Engine::Camera *activeCamera, bool shouldUpdateGame);
	void SwitchLockOnTarget(CG2::Engine::Camera *activeCamera);
	const Enemy*FindLockOnTarget(CG2::Engine::Camera *activeCamera);
	bool IsLockedEnemyAlive() const;
	const Enemy*FindAimAssistTarget(CG2::Engine::Camera *activeCamera);
	bool IsPlayerJammed(CG2::Engine::Camera *activeCamera) const;
	bool FindNextMultiLockTarget(CG2::Engine::Camera *activeCamera, MultiLockTarget &outTarget) const;
	bool IsFighterLockDanger() const { return isFighterLockDanger_; }
	void BeginMultiLock();
	void PruneMultiLockTargets();
	void UpdateMultiLock(CG2::Engine::Camera *activeCamera);
	void FireMultiLockMissiles();
	void CancelMultiLock();
	bool HasLockedBossTurret() const;
	Vector3 GetLockedTargetPosition() const;
	float GetLockedTargetRadius() const;
	int GetLockedBossTurretIndex() const;

private:
	bool ShouldKeepCurrentLock(CG2::Engine::Camera *activeCamera, bool &outTooClose);
	void SwitchSpecialAttackTarget();
	void SelectBossTurretForLock(CG2::Engine::Camera *activeCamera);
	bool IsFighterReacquireBlocked(const Enemy *enemy) const;
	void ReleaseCurrentLock(bool preventImmediateReacquire);

	LockOnSceneContext context_;
	// 自動ロックオンは標準で有効。Qキーで明示的に切り替える。
	bool autoLockOnEnabled_ = true;
	const Enemy*fighterRecentlyReleasedEnemy_ = nullptr;
	int fighterReacquireCooldownFrames_ = 0;
	bool isFighterLockDanger_ = false;
};

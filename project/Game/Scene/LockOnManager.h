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
	std::function<ObjectView<const Enemy>()> readEnemies;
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
	void UpdateLockOn(Camera *activeCamera, bool shouldUpdateGame);
	void SwitchLockOnTarget(Camera *activeCamera);
	const Enemy*FindLockOnTarget(Camera *activeCamera);
	bool IsLockedEnemyAlive() const;
	const Enemy*FindAimAssistTarget(Camera *activeCamera);
	bool IsPlayerJammed(Camera *activeCamera) const;
	bool FindNextMultiLockTarget(Camera *activeCamera, MultiLockTarget &outTarget) const;
	bool IsFighterLockDanger() const { return isFighterLockDanger_; }
	void BeginMultiLock();
	void PruneMultiLockTargets();
	void UpdateMultiLock(Camera *activeCamera);
	void FireMultiLockMissiles();
	void CancelMultiLock();
	bool HasLockedBossTurret() const;
	Vector3 GetLockedTargetPosition() const;
	float GetLockedTargetRadius() const;
	int GetLockedBossTurretIndex() const;

private:
	bool ShouldKeepCurrentLock(Camera *activeCamera, bool &outTooClose);
	void SwitchSpecialAttackTarget();
	void SelectBossTurretForLock(Camera *activeCamera);
	bool IsFighterReacquireBlocked(const Enemy *enemy) const;
	void ReleaseCurrentLock(bool preventImmediateReacquire);

	LockOnSceneContext context_;
	// 自動ロックオンは標準で有効。Qキーで明示的に切り替える。
	bool autoLockOnEnabled_ = true;
	const Enemy*fighterRecentlyReleasedEnemy_ = nullptr;
	int fighterReacquireCooldownFrames_ = 0;
	bool isFighterLockDanger_ = false;
};

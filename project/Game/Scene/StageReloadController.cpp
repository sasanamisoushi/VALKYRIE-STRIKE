#include "StageReloadController.h"

#include "BossEncounterState.h"
#include "EnemySpawnManager.h"
#include "Game/Player/Player.h"
#include "Game/enemy/Enemy.h"
#include "Game/enemy/EnemyEventManager.h"
#include "Game/obstacle/Obstacle.h"
#include "LockOnManager.h"
#include "TitleBackgroundEnemyState.h"

#include <algorithm>
#include <exception>
#include <Windows.h>

bool StageReloadController::Reload(
	bool isAutoFlightMode,
	Player* player,
	std::list<std::unique_ptr<Enemy>>& enemies,
	std::list<std::unique_ptr<Obstacle>>& obstacles,
	std::vector<EnemySpawnData>& enemySpawns,
	BossEncounterState& bossEncounterState,
	EnemySpawnManager& enemySpawnManager,
	EnemyEventManager& enemyEventManager,
	TitleBackgroundEnemyState& titleBackgroundEnemyState,
	LockOnManager* lockOnManager,
	const std::function<void()>& clearAllEnemyReferences) {
	std::list<std::unique_ptr<Enemy>> stagedEnemies;
	std::list<std::unique_ptr<Obstacle>> stagedObstacles;
	std::vector<EnemySpawnData> stagedEnemySpawns;
	std::optional<StagePlayerSpawn> stagedPlayerSpawn;
	try {
		if (!StageLoader::LoadSceneJson(kSceneJsonPath, stagedEnemies, stagedObstacles,
			nullptr, &stagedEnemySpawns, &stagedPlayerSpawn)) {
			return false;
		}
	} catch (const std::exception& e) {
		OutputDebugStringA((std::string("[StageReloadController] Failed to load scene: ") + e.what() + "\n").c_str());
		return false;
	}

	if (isAutoFlightMode) {
		// タイトル背景には VF1 だけを初期配置する。
		stagedEnemySpawns.erase(
			std::remove_if(stagedEnemySpawns.begin(), stagedEnemySpawns.end(), [](const EnemySpawnData& spawn) {
				return spawn.enemyType != "VF1";
			}),
			stagedEnemySpawns.end());
		for (EnemySpawnData& spawn : stagedEnemySpawns) {
			spawn.isInitialSpawn = true;
			spawn.hasSpawned = false;
			spawn.reinforcementTriggerNames.clear();
			spawn.remainingReinforcementTriggers.clear();
		}
	}

	bossEncounterState.Reset();
	if (clearAllEnemyReferences) {
		clearAllEnemyReferences();
	}
	if (lockOnManager) {
		lockOnManager->CancelMultiLock();
	}
	enemies.swap(stagedEnemies);
	obstacles.swap(stagedObstacles);
	enemySpawns.swap(stagedEnemySpawns);
	if (player && stagedPlayerSpawn) {
		player->SetPosition(stagedPlayerSpawn->position);
		player->SetRotation(stagedPlayerSpawn->rotation);
	}
	if (isAutoFlightMode) {
		titleBackgroundEnemyState.Reset();
	}
	enemySpawnManager.Reset(enemySpawns);

	enemyEventManager.LoadEvents(kEnemyEventsJsonPath);
	// Blender/StageLoaderで設定された初期スポーン設定(isInitialSpawn)をそのまま尊重する

	// 障害物のメッシュコライダー等を事前に構築・更新（敵の着地スナップ前に必須）
	for (auto& obstacle : obstacles) {
		if (obstacle) {
			obstacle->Update();
		}
	}

	for (size_t i = 0; i < enemySpawns.size(); ++i) {
		if (enemySpawns[i].isInitialSpawn) {
			enemySpawnManager.SpawnFromPoint(i, enemySpawns, enemies, obstacles);
		}
	}

	SyncWriteTime(kSceneJsonPath);
	return true;
}

bool StageReloadController::CheckHotReload(bool enabled) {
	if (!enabled || ++checkFrameCounter_ % 30 != 0) {
		return false;
	}
	std::error_code ec;
	const auto currentTime = std::filesystem::last_write_time(kSceneJsonPath, ec);
	if (ec) {
		return false;
	}
	return currentTime > lastWriteTime_;
}

void StageReloadController::SyncWriteTime(const std::string& filePath) {
	std::error_code ec;
	const auto writeTime = std::filesystem::last_write_time(filePath, ec);
	if (!ec) {
		lastWriteTime_ = writeTime;
	}
}

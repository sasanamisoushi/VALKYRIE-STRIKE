#include "SimulationActionLibrary.h"

#include "EnemyFactory.h"
#include "EnemySpawnManager.h"
#include "Game/Player/Player.h"
#include "Game/bullet/MissileManager.h"
#include "Game/enemy/Enemy.h"
#include "Game/enemy/EnemyBulletManager.h"
#include "Game/obstacle/Obstacle.h"
#include "GameOverSequence.h"
#include "GamePlaySceneHelpers.h"
#include "LockOnManager.h"
#include "TargetSelectionState.h"
#include "engine/Camera/Camera.h"
#include "engine/Camera/FlyCamera.h"
#include "engine/Particle/ExplosionManager.h"
#include "engine/Utility/StageLoader.h"

#include <Windows.h>
#include <algorithm>
#include <exception>
#include <fstream>

void SimulationActionLibrary::RefreshActionNames(
	const std::string& filePath, std::vector<std::string>& actionNames, int& selectedIndex) {
	actionNames.clear();

	std::ifstream ifs(filePath);
	if (!ifs.is_open()) {
		selectedIndex = 0;
		return;
	}

	json root;
	try {
		ifs >> root;
	} catch (const std::exception& e) {
		OutputDebugStringA((std::string("[SimulationActionLibrary] Failed to read actions JSON: ") + e.what() + "\n").c_str());
		selectedIndex = 0;
		return;
	}

	if (!root.contains("actions") || !root["actions"].is_array()) {
		selectedIndex = 0;
		return;
	}

	for (const auto& actionData : root["actions"]) {
		if (!actionData.is_object() || !actionData.contains("name") || !actionData["name"].is_string()) {
			continue;
		}
		actionNames.push_back(actionData["name"].get<std::string>());
	}

	if (selectedIndex >= static_cast<int>(actionNames.size())) {
		selectedIndex = actionNames.empty() ? 0 : static_cast<int>(actionNames.size()) - 1;
	}
}

bool SimulationActionLibrary::SaveNamedAction(
	const std::string& filePath, const std::string& actionName, const SimulationActionContext& context) {
	auto setStatus = [&context](const std::string& msg) {
		if (context.setStatus) {
			context.setStatus(msg);
		}
	};

	const std::string trimmedName = TrimActionName(actionName);
	if (trimmedName.empty()) {
		setStatus("保存名を入力してください。");
		return false;
	}

	json root;
	{
		std::ifstream ifs(filePath);
		if (ifs.is_open()) {
			try {
				ifs >> root;
			} catch (const std::exception& e) {
				OutputDebugStringA((std::string("[SimulationActionLibrary] Resetting unreadable actions JSON: ") + e.what() + "\n").c_str());
				root = json::object();
			}
		}
	}

	if (!root.is_object()) {
		root = json::object();
	}
	if (!root.contains("actions") || !root["actions"].is_array()) {
		root["actions"] = json::array();
	}

	json action;
	action["name"] = trimmedName;

	if (context.player) {
		json playerData;
		playerData["position"] = ToVector3Json(context.player->GetPosition());
		playerData["rotation"] = ToVector3Json(EulerFromQuaternionXYZ(context.player->GetQuaternion()));
		playerData["mode"] = static_cast<int>(context.player->GetCurrentMode());

		json modeParams = json::array();
		for (int modeIndex = 0; modeIndex < 3; ++modeIndex) {
			modeParams.push_back(PlayerModeParamsToJson(context.player->GetModeParams(static_cast<PlayerMode>(modeIndex))));
		}
		playerData["modeParams"] = modeParams;
		action["player"] = playerData;
	}

	const auto& mp = context.missileParams;
	json missileData;
	missileData["normalSpeed"] = mp.normalSpeed;
	missileData["normalScale"] = mp.normalScale;
	missileData["normalCollisionRadius"] = mp.normalCollisionRadius;
	missileData["normalLifeTime"] = mp.normalLifeTime;
	missileData["speed"] = mp.speed;
	missileData["ampX"] = mp.ampX;
	missileData["ampZ"] = mp.ampZ;
	missileData["ampY"] = mp.ampY;
	missileData["freqY"] = mp.freqY;
	missileData["baseY"] = mp.baseY;
	missileData["homingStrength"] = mp.homingStrength;
	missileData["homingScale"] = mp.homingScale;
	missileData["homingCollisionRadius"] = mp.homingCollisionRadius;
	missileData["trailWidth"] = mp.trailWidth;
	missileData["lifeTime"] = mp.lifeTime;
	missileData["muzzleOffset"] = mp.muzzleOffset;
	action["missile"] = missileData;

	json enemiesData = json::array();
	if (!context.enemies.empty()) {
		int generatedEnemyIndex = 1;
		for (const auto& enemy : context.enemies) {
			if (!enemy || enemy->IsDead()) {
				continue;
			}

			json enemyData;
			const size_t spawnPointIndex = enemy->GetSpawnPointIndex();
			if (spawnPointIndex < context.enemySpawns.size()) {
				const EnemySpawnData& spawnData = context.enemySpawns[spawnPointIndex];
				enemyData["name"] = spawnData.name;
				enemyData["reinforcementTrigger"] = spawnData.reinforcementTriggerName;
				enemyData["reinforcementDelay"] = spawnData.reinforcementDelayFrames;
			} else {
				enemyData["name"] = "SimEnemy" + std::to_string(generatedEnemyIndex++);
			}

			enemyData["position"] = ToVector3Json(enemy->GetPosition());
			enemyData["rotation"] = ToVector3Json(enemy->GetRotation());
			enemyData["scale"] = ToVector3Json(enemy->GetScale());
			enemyData["initial"] = true;
			enemiesData.push_back(enemyData);
		}
	}
	action["enemies"] = enemiesData;

	json obstaclesData = json::array();
	if (!context.obstacles.empty()) {
		for (const auto& obstacle : context.obstacles) {
			if (!obstacle) {
				continue;
			}

			json obstacleData;
			obstacleData["position"] = ToVector3Json(obstacle->GetPosition());
			obstacleData["rotation"] = ToVector3Json(obstacle->GetRotation());
			obstacleData["scale"] = ToVector3Json(obstacle->GetScale());
			obstacleData["collisionOffset"] = ToVector3Json(obstacle->GetCollisionOffset());
			obstacleData["collisionScale"] = ToVector3Json(obstacle->GetCollisionScale());
			obstacleData["isCollisionEnabled"] = obstacle->IsCollisionEnabled();
			obstacleData["useMeshCollider"] = obstacle->IsUseMeshCollider();
			obstacleData["stageBounds"] = obstacle->IsStageBounds();
			obstaclesData.push_back(obstacleData);
		}
	}
	action["obstacles"] = obstaclesData;

	if (context.explosionManager) {
		const auto& config = context.explosionManager->GetConfig();
		json explosionData;
		explosionData["count"] = config.count;
		explosionData["color"] = json::array({ config.color[0], config.color[1], config.color[2], config.color[3] });
		explosionData["speed"] = config.speed;
		explosionData["speedVariance"] = config.speedVariance;
		explosionData["scale"] = config.scale;
		explosionData["scaleVariance"] = config.scaleVariance;
		explosionData["lifeTimeMin"] = config.lifeTimeMin;
		explosionData["lifeTimeMax"] = config.lifeTimeMax;
		explosionData["posVariance"] = config.posVariance;
		explosionData["destructionParticleType"] = config.destructionParticleType;
		explosionData["smokeColor"] = json::array({ config.smokeColor[0], config.smokeColor[1], config.smokeColor[2], config.smokeColor[3] });
		explosionData["flameToSmokeScale"] = config.flameToSmokeScale;
		explosionData["flameToSmokeTransition"] = config.flameToSmokeTransition;
		action["explosion"] = explosionData;
	}

	json& actions = root["actions"];
	bool updated = false;
	for (auto& existingAction : actions) {
		if (existingAction.is_object() && existingAction.value("name", "") == trimmedName) {
			existingAction = action;
			updated = true;
			break;
		}
	}
	if (!updated) {
		actions.push_back(action);
	}

	std::ofstream ofs(filePath, std::ios::trunc);
	if (!ofs.is_open()) {
		setStatus("名前付き行動を保存できませんでした。");
		return false;
	}

	ofs << root.dump(4);
	ofs.close();

	if (context.refreshActionNames) context.refreshActionNames(trimmedName);

	setStatus("行動「" + trimmedName + "」を保存しました。");
	return true;
}

bool SimulationActionLibrary::ApplyAction(
	const std::string& filePath, const std::string& actionName, const SimulationActionContext& context) {
	auto setStatus = [&context](const std::string& msg) {
		if (context.setStatus) {
			context.setStatus(msg);
		}
	};

	const std::string trimmedName = TrimActionName(actionName);
	if (trimmedName.empty()) {
		setStatus("読み込む行動名がありません。");
		return false;
	}

	std::ifstream ifs(filePath);
	if (!ifs.is_open()) {
		setStatus("名前付き行動ファイルが見つかりません。");
		return false;
	}

	json root;
	try {
		ifs >> root;
	} catch (const std::exception& e) {
		OutputDebugStringA((std::string("[SimulationActionLibrary] Failed to apply action JSON: ") + e.what() + "\n").c_str());
		setStatus("名前付き行動ファイルを読み込めませんでした。");
		return false;
	}

	if (!root.contains("actions") || !root["actions"].is_array()) {
		setStatus("保存された行動がありません。");
		return false;
	}

	const json* action = nullptr;
	for (const auto& actionData : root["actions"]) {
		if (actionData.is_object() && actionData.value("name", "") == trimmedName) {
			action = &actionData;
			break;
		}
	}

	if (!action) {
		setStatus("選択した行動が見つかりません。");
		return false;
	}

	if (!context.applyAction || !context.applyAction(*action)) {
		setStatus("設定をゲームに反映できませんでした。");
		return false;
	}

	setStatus("設定「" + trimmedName + "」をゲームに読み込みました。");
	return true;
}

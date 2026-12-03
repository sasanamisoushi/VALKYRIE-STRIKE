#pragma once

#include "engine/Utility/StageLoader.h"
#include "externals/json.hpp"
#include <functional>
#include <list>
#include <memory>
#include <string>
#include <vector>

class Camera;
class Enemy;
class EnemyBulletManager;
class EnemySpawnManager;
class ExplosionManager;
class FlyCamera;
class GameOverSequence;
class LockOnManager;
class MissileManager;
class Obstacle;
class ParticleManager;
class Player;
class TargetSelectionState;
struct EnemySpawnData;

struct SimulationActionMissileParams {
	float normalSpeed = 1.5f;
	float normalScale = 0.3f;
	float normalCollisionRadius = 0.3f;
	int normalLifeTime = 120;
	float speed = 0.75f;
	float ampX = 15.0f;
	float ampZ = 15.0f;
	float ampY = 3.0f;
	float freqY = 4.0f;
	float baseY = 5.0f;
	float homingStrength = 0.085f;
	float homingScale = 0.5f;
	float homingCollisionRadius = 0.5f;
	float trailWidth = 0.5f;
	int lifeTime = 240;
	float muzzleOffset = 0.8f;
};

struct SimulationActionContext {
	const Player* player = nullptr;
	std::vector<const Enemy*> enemies;
	std::vector<const Obstacle*> obstacles;
	std::vector<EnemySpawnData> enemySpawns;
	const ExplosionManager* explosionManager = nullptr;
	SimulationActionMissileParams missileParams{};
	std::function<void(const std::string&)> setStatus;
	std::function<void(const std::string&)> refreshActionNames;
	std::function<bool(const nlohmann::json&)> applyAction;
};

// 名前付きシミュレーション行動プリセットの保存・一覧更新・適用を担う。
class SimulationActionLibrary {
public:
	static void RefreshActionNames(const std::string& filePath,
		std::vector<std::string>& actionNames, int& selectedIndex);
	static bool SaveNamedAction(const std::string& filePath, const std::string& actionName,
		const SimulationActionContext& context);
	static bool ApplyAction(const std::string& filePath, const std::string& actionName,
		const SimulationActionContext& context);
};

#pragma once

#include "engine/math/MyMath.h"
#include "engine/Utility/StageLoader.h"
#include <utility>

#include <cstddef>
#include <functional>
#include <list>
#include <memory>
#include <string>
#include <vector>

class Enemy;
class Obstacle;
class Player;
class StageReloadController;
struct EnemySpawnData;

struct SimulationSceneJsonContext {
	const Player* player = nullptr;
	std::vector<const Enemy*> enemies;
	std::vector<const Obstacle*> obstacles;
	std::vector<EnemySpawnData> enemySpawns;
	std::function<void(const std::string&)> syncWriteTime;
	std::function<void(const std::vector<EnemySpawnData>&,
		const std::vector<std::pair<const Enemy*, size_t>>&)> applySavedLayout;
	std::function<void(const std::string&)> setStatus;
	std::function<void()> reloadSceneJson;
};

// scene.json への現在配置の保存、敵スポーンの追加、初期スポーン順の入れ替えを担う。
class SimulationSceneJsonEditor {
public:
	static bool SaveCurrentLayout(const std::string& filePath, const SimulationSceneJsonContext& context);
	static bool AddEnemySpawn(
		const std::string& filePath,
		const std::string& name,
		const std::string& enemyType,
		const Vector3& position,
		const Vector3& rotation,
		const SimulationSceneJsonContext& context);
	static bool MoveEnemySpawn(
		const std::string& filePath,
		size_t sourceIndex,
		size_t targetIndex,
		const SimulationSceneJsonContext& context);
};

#pragma once

#include "Game/enemy/Boss.h"

#include "Game/Scene/StageLoader.h"
#include <functional>
#include <list>
#include <memory>
#include <vector>

class Enemy;
class EnemyEventManager;
class SimulationManager;
struct EnemySpawnData;

// ボス編集・敵イベントパネル描画に必要なデータ。
struct BossEditorPanelContext {
	std::vector<EnemySpawnData> enemySpawns;
	EnemyEventManager* enemyEventManager = nullptr;
	SimulationManager* simulationManager = nullptr;
	std::function<Boss*()> findActiveBoss;
	std::function<void(size_t, size_t, int)> addReinforcement;
	int selectedBossEditorPart = -1;
	std::function<void(int)> setSelectedBossEditorPart;
	std::function<void(const Vector3&)> setBossPosition;
	std::function<void(const Boss::Tuning&)> setBossTuning;
};

// ImGui「敵イベント・ボス編集」パネルを描画する。
class BossEditorPanel {
public:
	void Draw(const BossEditorPanelContext& context);

private:
	int selectedTrigger_ = 0;
	int selectedTarget_ = 0;
	int eventDelay_ = 60;
};

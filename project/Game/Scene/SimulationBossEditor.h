#pragma once

#include "Game/enemy/Boss.h"

#include <functional>
#include <list>
#include <memory>
#include <string>

class BossEncounterState;
class Enemy;
class GameOverSequence;
class Obstacle;

struct SimulationBossEditorContext {
	std::list<std::unique_ptr<Enemy>>* enemies = nullptr;
	const std::list<std::unique_ptr<Obstacle>>* obstacles = nullptr;
	BossEncounterState* bossEncounterState = nullptr;
	GameOverSequence* gameOverSequence = nullptr;
	bool* isEditorPreviewPlaying = nullptr;
	float* bossBattlePosition = nullptr; // float[3]
	Boss::Tuning* bossTuning = nullptr;
	std::string* statusMessage = nullptr;
	bool* showDebugColliders = nullptr;
	bool* showSideShieldCollisionComparison = nullptr;
	// 停止中のテストアリーナで、プレイヤー弾だけを更新して判定を検証する。
	bool* enableShieldCollisionProjectileTest = nullptr;
	bool* showTestStage = nullptr;
	bool* showTestPlayer = nullptr;
	bool* showTestBoss = nullptr;
	bool* showTestProjectiles = nullptr;
	bool* showTestParticles = nullptr;
	bool* showTestHud = nullptr;
	std::function<void()> clearAllEnemyReferences;
	// ENABLE_IMGUI のテストパネルからのみ呼ばれる、実行時専用アリーナ操作。
	std::function<void()> startDebugTestArena;
	std::function<void(int)> focusDebugCameraOnShield;
	std::function<void(int)> selectSimulationCategory;
};

// ボス戦テスト開始、砲台・スラスター・シールド調整UI、および設定JSONの保存・読込を担う。
class SimulationBossEditor {
public:
	static bool SaveSettings(const std::string& filePath, const SimulationBossEditorContext& context);
	static bool LoadSettings(const std::string& filePath, bool verbose, const SimulationBossEditorContext& context);
	static void DrawControls(const SimulationBossEditorContext& context);
};

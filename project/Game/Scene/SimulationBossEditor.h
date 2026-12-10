#pragma once

#include "Game/enemy/Boss.h"

#include <functional>
#include <array>
#include <list>
#include <memory>
#include <string>

class BossEncounterState;
class Enemy;
class GameOverSequence;
class Obstacle;

struct BossEditorSettings {
	std::array<float, 3> position = { 0.0f, 8.0f, 30.0f };
	Boss::Tuning tuning{};
};

struct BossTestDisplaySettings {
	bool showDebugColliders = false;
	bool showSideShieldCollisionComparison = false;
	bool enableShieldCollisionProjectileTest = false;
	bool showTestStage = true;
	bool showTestPlayer = true;
	bool showTestBoss = true;
	bool showTestProjectiles = true;
	bool showTestParticles = true;
	bool showTestHud = true;
	bool operator==(const BossTestDisplaySettings&) const = default;
};

struct SimulationBossEditorContext {
	BossEditorSettings settings;
	BossTestDisplaySettings display;
	std::string statusMessage;
	std::function<Boss*()> findActiveBoss;
	std::function<BossEditorSettings()> readSettings;
	std::function<void(const BossEditorSettings&)> applySettings;
	std::function<BossTestDisplaySettings()> readDisplay;
	std::function<void(const BossTestDisplaySettings&)> applyDisplay;
	std::function<void(const std::string&)> setStatus;
	std::function<void()> startBossBattle;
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

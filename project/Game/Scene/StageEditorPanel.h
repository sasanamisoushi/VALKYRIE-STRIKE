#pragma once

#include "Game/Scene/StageLoader.h"
#include <array>
#include <functional>
#include <list>
#include <memory>
#include <string>
#include <vector>

namespace CG2::Engine { class Camera; }
class Enemy;
class Obstacle;
class SimulationManager;
struct EnemySpawnData;

struct StagePlacementDraft {
	std::array<char, 64> blenderEnemyName{};
	int blenderEnemyTypeIndex = 0;
	std::array<float, 3> blenderEnemyPosition{};
	std::array<float, 3> blenderEnemyRotationDegrees{};
	bool enemyMousePlacementEnabled = false;
	float enemyMousePlacementHeight = 3.0f;
};

struct ObstacleEditorInfo {
	Vector3 position{};
	Vector3 collisionOffset{};
	Vector3 collisionScale{ 1.0f, 1.0f, 1.0f };
	bool collisionEnabled = true;
	bool useMeshCollider = false;
};

struct StagePlacementPanelContext {
	StagePlacementDraft draft;
	std::string simulationSaveMessage;
	std::vector<EnemySpawnData> enemySpawns;
	std::vector<ObstacleEditorInfo> obstacles;
	SimulationManager* simulationManager = nullptr;
	std::function<void(const StagePlacementDraft&)> applyDraft;
	std::function<void(size_t, const Vector3&, const Vector3&)> updateSpawnTransform;
	std::function<void(size_t, bool, bool, const Vector3&, const Vector3&)> updateObstacleCollision;
	std::function<void(bool)> setDebugCameraActive;
};

// ステージ配置（敵・障害物）・Blender起動・レベル検査表示・配布ZIP生成のUIを担う。
class StageEditorPanel {
public:
	void DrawEnemyAndObstaclePanel(const StagePlacementPanelContext& context) const;
	void DrawBlenderAndPreviewPanel(bool& isEditorPreviewPlaying,
		const std::function<void()>& resetEditorPreview);
	void DrawPackageGeneratorPanel();
	void DrawStageValidationOverlays(CG2::Engine::Camera* activeCamera) const;

private:
	std::string blenderLaunchMessage_;
	bool showStageValidationWindow_ = true;
	bool showStageValidationLabels_ = true;
};

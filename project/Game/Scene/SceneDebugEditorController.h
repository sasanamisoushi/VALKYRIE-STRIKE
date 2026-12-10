#pragma once
#include "engine/Utility/ObjectView.h"

#include "engine/math/MyMath.h"

#include <list>
#include <memory>

namespace CG2::Engine { class Camera; }
class Enemy;
namespace CG2::Engine { class FlyCamera; }
class GamePlayUIManager;
class Obstacle;
class Player;
class SimulationManager;

// デバッグカメラの初期配置、ゲームビュー上のマウスによる敵配置、
// アニメーション編集時のボーン選択・ボックス選択を担当する開発用コントローラ。
class SceneDebugEditorController {
public:
	void ResetSelectionState();
	void ResetCameraToPlayer(CG2::Engine::FlyCamera* debugCamera, const CG2::Engine::Camera* fallbackCamera, const Player* player) const;
	void ResetCameraToStageOverview(
		CG2::Engine::FlyCamera* debugCamera,
		const CG2::Engine::Camera* fallbackCamera,
		const Player* player,
		CG2::Engine::ObjectView<const Obstacle> obstacles) const;
	void TryPlaceEnemyAtGameViewMouse(
		CG2::Engine::FlyCamera* debugCamera,
		GamePlayUIManager* uiManager,
		SimulationManager* simulationManager) const;
	void UpdateAnimationEditorBoneSelection(
		CG2::Engine::FlyCamera* debugCamera,
		Player* player,
		SimulationManager* simulationManager);
	void UpdateBossEditorPartSelection(
		CG2::Engine::Camera* editorCamera,
		bool isEditorPreviewPlaying,
		GamePlayUIManager* uiManager,
		CG2::Engine::ObjectView<Enemy> enemies) const;

private:
	bool isBoxSelecting_ = false;
	Vector2 boxSelectStartPos_ = { 0.0f, 0.0f };
	Vector2 boxSelectEndPos_ = { 0.0f, 0.0f };
	bool clickedOnBone_ = false;
	bool isDraggingBone_ = false;
	Vector2 mouseDownPos_ = { 0.0f, 0.0f };
};

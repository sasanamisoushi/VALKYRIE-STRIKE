#pragma once
#include "engine/Utility/ObjectView.h"

#include "3D/Animation.h"
#include "3D/Object3d.h"
#include "3D/Primitive.h"
#include "engine/Camera/Camera.h"
#include "engine/Camera/FlyCamera.h"
#include "engine/math/MyMath.h"

#include <functional>
#include <list>
#include <memory>

class BossClearSequenceController;
class CinematicCameraCoordinator;
class DamageFeedbackState;
class Enemy;
class EnemyDefeatEffectController;
class EnvironmentRenderer;
namespace CG2::Engine { class ExplosionManager; }
class GameCameraManager;
class GameOverSequence;
class GamePlayUIManager;
class GameplayAudioController;
class LockOnManager;
class MissileManager;
class Obstacle;
namespace CG2::Engine { class ParticleManager; }
class Player;
class PlayerFlightEffectController;
class SceneDebugEditorController;
class SimulationManager;
class TargetSelectionState;
class TitleLaunchState;
class TutorialPhaseController;
class WarpExitPresentationState;

struct GameplayGameOverUpdateContext {
	bool isTitleBackgroundMode = false;
	bool isAttractDemoMode = false;
	bool isAttractClearCinematic = false;
	bool isBossClearSequenceActive = false;
	int defeatedEnemyCount = 0;
	int gameplayElapsedFrames = 0;
	std::function<void()> advanceGameplayClock;
	Player* player = nullptr;
	CG2::Engine::ExplosionManager* explosionManager = nullptr;
	CG2::Engine::ParticleManager* particleManager = nullptr;
	GameplayAudioController* audioController = nullptr;
	GameOverSequence* gameOverSequence = nullptr;
	const TutorialPhaseController* tutorialController = nullptr;
	PlayerFlightEffectController* playerFlightEffectController = nullptr;
	DamageFeedbackState* damageFeedbackState = nullptr;
	std::function<void()> cancelPauseForCinematic;
};

struct GameplayDebugAnimationContext {
	bool playAnimation = true;
	bool updateAnimationPreview = false;
	bool enableSkinning = true;
	bool showBones = false;
	bool showModel = false;
	float modelScale = 1.0f;
	std::function<void(bool)> updateAnimationPose;
	CG2::Engine::Primitive* myBox = nullptr;
	CG2::Engine::Object3d* myModelObject = nullptr;
	CG2::Engine::Object3d* skeletonLinesObject = nullptr;
	const CG2::Engine::Skeleton* skeleton = nullptr;
	const Player* player = nullptr;
	const SimulationManager* simulationManager = nullptr;
};

struct GameplayCameraUpdateContext {
	bool isDebugCameraActive = false;
	bool canUseKeyboardInput = false;
	bool isAutoFlightMode = false;
	int titleBackgroundFrame = 0;
	CG2::Engine::Camera* camera = nullptr;
	CG2::Engine::FlyCamera* debugFlyCamera = nullptr;
	Player* player = nullptr;
	CG2::Engine::ObjectView<Obstacle> obstacles;
	CinematicCameraCoordinator* cinematicCameraCoordinator = nullptr;
	const GameOverSequence* gameOverSequence = nullptr;
	BossClearSequenceController* bossClearSequence = nullptr;
	const TitleLaunchState* titleLaunchState = nullptr;
	const TargetSelectionState* targetSelection = nullptr;
	const LockOnManager* lockOnManager = nullptr;
	WarpExitPresentationState* warpExitPresentation = nullptr;
	GameCameraManager* cameraManager = nullptr;
	SceneDebugEditorController* debugEditorController = nullptr;
	GamePlayUIManager* uiManager = nullptr;
	SimulationManager* simulationManager = nullptr;
};

struct GameplayMissileUpdateContext {
	bool updateSelectedMissiles = false;
	bool shouldUpdateGame = false;
	bool isBossClearSequenceActive = false;
	bool updateSelectedParticles = false;
	bool isDestructionEffectPreviewActive = false;
	CG2::Engine::Camera* activeCamera = nullptr;
	CG2::Engine::ObjectView<Enemy> enemies;
	CG2::Engine::ObjectView<const Obstacle> obstacles = nullptr;
	MissileManager* missileManager = nullptr;
	CG2::Engine::ExplosionManager* explosionManager = nullptr;
	CG2::Engine::ParticleManager* particleManager = nullptr;
	EnemyDefeatEffectController* enemyDefeatEffectController = nullptr;
};

class BossEncounterState;
class CombatAlertState;
class EnemyBulletManager;
class EnemyEventManager;
class EnemySpawnManager;
class EnemyUpdateCoordinator;
class MissilePresetManager;
class SongState;
class TitleBackgroundEnemyController;
class TitleBackgroundEnemyFlightController;
class TitleBackgroundEnemyState;
class TitleBackgroundEnemyWeaponController;
struct EnemySpawnData;

// GamePlayScene::Update() 内の各更新フェーズ（ゲームオーバー・ボーンプレビュー・敵/ウェーブ・カメラ・弾/撃破演出）を統括する。
class GameplayUpdateCoordinator {
public:
	// ゲームオーバー開始・スロー演出・遷移を処理する。GAMEOVER遷移を要求したら true を返す。
	bool UpdateGameOverPhase(const GameplayGameOverUpdateContext& context, bool& shouldUpdateGame) const;

	// デバッグ用アニメーションキューブとボーン線分モデルを更新する。
	void UpdateDebugAnimationAndBones(const GameplayDebugAnimationContext& context) const;

	// デバッグカメラ／演出カメラ／通常追従カメラを更新し、障害物の WVP を同期する。
	void UpdateSceneCamera(const GameplayCameraUpdateContext& context) const;

	// ミサイル更新・ヒット/シールド/撃破演出・爆発エフェクト更新を実行する。
	void UpdateMissilesAndHitEffects(const GameplayMissileUpdateContext& context) const;
};

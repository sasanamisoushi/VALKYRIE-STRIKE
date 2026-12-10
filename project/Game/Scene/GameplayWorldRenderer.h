#pragma once
#include "engine/Utility/ObjectView.h"

#include <list>
#include <memory>
#include <vector>

class BoundaryShieldRenderer;
namespace CG2::Engine { class Camera; }
class DebugColliderRenderer;
class Enemy;
class EnemyBulletManager;
class EnemyDefeatEffectController;
class EnvironmentRenderer;
namespace CG2::Engine { class ExplosionManager; }
class MissileManager;
namespace CG2::Engine { class Object3d; }
class Obstacle;
class Player;
class SongFlightTrailRenderer;
class TutorialGoalMarker;
class WarpExitPresentationState;
struct BoundaryShieldSettings;

struct GameplayWorldDrawContext {
	CG2::Engine::Camera* renderCamera = nullptr;
	bool isEditorPreviewPlaying = false;
	bool hideEnemyBulletsForIntro = false;
	bool showPlane = false;
	bool showModel = false;
	bool showBones = false;
	bool showDebugColliders = false;
	bool isTutorialEnabled = false;
	int tutorialPhaseFrames = 0;
	bool isSongActive = false;
	int songFrame = 0;
	EnvironmentRenderer* environmentRenderer = nullptr;
	Player* player = nullptr;
	MissileManager* missileManager = nullptr;
	EnemyBulletManager* enemyBulletManager = nullptr;
	CG2::Engine::ObjectView<Enemy> enemies = nullptr;
	const EnemyDefeatEffectController* enemyDefeatEffectController = nullptr;
	CG2::Engine::ObjectView<Obstacle> obstacles = nullptr;
	const std::vector<CG2::Engine::Object3d*>* objects = nullptr;
	CG2::Engine::Object3d* myModelObject = nullptr;
	TutorialGoalMarker* tutorialGoalMarker = nullptr;
	BoundaryShieldRenderer* boundaryShieldRenderer = nullptr;
	const BoundaryShieldSettings* boundaryShieldSettings = nullptr;
	CG2::Engine::Object3d* skeletonLinesObject = nullptr;
	DebugColliderRenderer* debugColliderRenderer = nullptr;
	WarpExitPresentationState* warpExitPresentation = nullptr;
	SongFlightTrailRenderer* songFlightTrailRenderer = nullptr;
	CG2::Engine::ExplosionManager* explosionManager = nullptr;
	bool showTestStage = true;
	bool showTestPlayer = true;
	bool showTestBoss = true;
	bool showTestProjectiles = true;
	bool showTestParticles = true;
};

// 3D ワールドの不透明パス・半透明パス・デバッグ線分・加算エフェクトパスの描画順を管理する。
class GameplayWorldRenderer {
public:
	static void Draw(const GameplayWorldDrawContext& context);
};

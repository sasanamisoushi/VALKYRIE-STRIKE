#pragma once

#include "3D/Animation.h"
#include "3D/Object3d.h"
#include "3D/Primitive.h"
#include "3D/Trail.h"
#include "engine/Camera/Camera.h"
#include "engine/Camera/FlyCamera.h"

#include <list>
#include <memory>

class EnemyBulletManager;
namespace CG2::Engine { class ExplosionManager; }
class GameCameraManager;
class MissileManager;
class Obstacle;
namespace CG2::Engine { class ParticleManager; }
class Player;

struct GamePlaySceneDebugPrimitives {
	std::unique_ptr<CG2::Engine::Primitive> sphere;
	std::unique_ptr<CG2::Engine::Primitive> box;
	std::unique_ptr<CG2::Engine::Object3d> animatedCube;
	CG2::Engine::Animation animationData{};
	CG2::Engine::Skeleton skeleton{};
	std::unique_ptr<CG2::Engine::Object3d> skeletonLinesObject;
	std::unique_ptr<CG2::Engine::Trail> missileTrail;
	std::unique_ptr<CG2::Engine::Object3d> trailObject;
};

struct GamePlaySceneCombatManagers {
	std::unique_ptr<Player> player;
	std::unique_ptr<MissileManager> missileManager;
	std::unique_ptr<CG2::Engine::ExplosionManager> explosionManager;
	std::unique_ptr<EnemyBulletManager> enemyBulletManager;
	std::unique_ptr<GameCameraManager> cameraManager;
};

// GamePlayScene の初期化時に必要なモデル・パーティクル・デバッグオブジェクト・基本マネージャ生成を担う。
class GamePlaySceneResourceInitializer {
public:
	static GamePlaySceneDebugPrimitives CreateBaseModelsAndPrimitives();
	static void InitializeParticleGroups(CG2::Engine::ParticleManager* particleManager,
		const char* songParticleGroup, const char* speedRushParticleGroup);
	static std::unique_ptr<CG2::Engine::FlyCamera> CreateDebugCamera();
	static GamePlaySceneCombatManagers CreateCombatManagers(
		const char* playerModelName, CG2::Engine::ParticleManager* particleManager);
	static void PrimeStageStart(Player* player, CG2::Engine::Camera* camera, std::list<std::unique_ptr<Obstacle>>& obstacles);
};

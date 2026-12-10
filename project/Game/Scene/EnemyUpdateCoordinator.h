#pragma once
#include "engine/Utility/ObjectView.h"

#include "BossMinionSpawner.h"
#include "BossSpawnController.h"
#include "EnemyDefeatProcessor.h"
#include "EnemySeparationResolver.h"
#include "GroundEnemyEffectProcessor.h"
#include "PlayerEnemyContactResolver.h"
#include "Game/enemy/Boss.h"

#include <cstdint>
#include <functional>
#include <list>
#include <memory>
#include <vector>

class BossClearSequenceController;
class BossEncounterState;
class CombatAlertState;
class Enemy;
class EnemyBulletManager;
class EnemyEventManager;
class EnemySpawnManager;
namespace CG2::Engine { class ExplosionManager; }
class GroundEnemy;
class Obstacle;
namespace CG2::Engine { class ParticleManager; }
class Player;
class SongState;
class TitleBackgroundEnemyState;
struct EnemySpawnData;

// 敵更新（敵弾・分離・接触・近接・AI更新・エフェクト・増援要求）に必要な文脈。
struct EnemyBehaviorUpdateContext {
	bool isAutoFlightMode = false;
	int bossMaxActiveMinions = 0;
	Player* player = nullptr;
	CG2::Engine::ObjectView<Enemy> enemies;
	CG2::Engine::ObjectView<const Obstacle> obstacles = nullptr;
	EnemyBulletManager* enemyBulletManager = nullptr;
	CG2::Engine::ExplosionManager* explosionManager = nullptr;
	CG2::Engine::ParticleManager* particleManager = nullptr;
	CombatAlertState* combatAlertState = nullptr;
	std::function<void(GroundEnemy&)> onGroundEnemyNormalShotDefeat;
	std::function<void(GroundEnemy&)> onGroundEnemyHomingMissileDefeat;
	std::function<CG2::Engine::ObjectView<Enemy>(Boss&)> spawnBossMinions;
};

// 敵更新・撃破処理・ボス進行の3責務を明確に分けて統括する。
class EnemyUpdateCoordinator {
public:
	// 敵弾・分離・接触・近接・AI更新を実行する。
	void UpdateEnemies(const EnemyBehaviorUpdateContext& context, Vector3& playerPos);



private:
	EnemySeparationResolver enemySeparationResolver_;
	PlayerEnemyContactResolver playerEnemyContactResolver_;
	GroundEnemyEffectProcessor groundEnemyEffectProcessor_;
	uint64_t observedEnemyAttackSerial_ = 0;
};

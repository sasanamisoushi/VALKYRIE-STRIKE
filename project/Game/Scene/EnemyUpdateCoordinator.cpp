#include "EnemyUpdateCoordinator.h"

#include "BossClearSequenceController.h"
#include "BossEncounterState.h"
#include "CombatAlertState.h"
#include "EnemySpawnManager.h"
#include "SongState.h"
#include "TitleBackgroundEnemyState.h"
#include "Game/Player/Player.h"
#include "Game/enemy/Enemy.h"
#include "Game/enemy/EnemyBulletManager.h"
#include "Game/enemy/EnemyEventManager.h"
#include "Game/enemy/GroundEnemy.h"
#include "Game/obstacle/Obstacle.h"
#include "engine/Particle/ExplosionManager.h"
#include "engine/Particle/ParticleManager.h"
#include "engine/math/MyMath.h"

#include <Windows.h>

void EnemyUpdateCoordinator::UpdateEnemies(const EnemyBehaviorUpdateContext& context, Vector3& playerPos) {
	if (!context.enemies || !context.obstacles) {
		return;
	}

	auto enemies = context.enemies;
	const auto& obstacles = context.obstacles;

	std::vector<Vector3> enemyBulletHits;
	if (context.enemyBulletManager) {
		// タイトル背景でも敵弾は必ず更新する。プレイヤーを nullptr にして、
		// 動きは見せつつ、放置デモも決められたタイミングまでダメージを受けないようにする。
		context.enemyBulletManager->Update(
			context.isAutoFlightMode ? nullptr : context.player,
			enemyBulletHits,
			obstacles);
		const uint64_t attackSerial = context.enemyBulletManager->GetAttackSerial();
		if (!context.isAutoFlightMode && context.combatAlertState && attackSerial > observedEnemyAttackSerial_) {
			// 発射された敵弾を検出した時だけ、回避を促すアラートを点灯する。
			context.combatAlertState->TriggerEnemyAttack(context.enemyBulletManager->GetLastAttackPosition());
		}
		// ステージ再読み込みで弾マネージャが初期化され、通番が0へ戻った場合も同期する。
		observedEnemyAttackSerial_ = attackSerial;
	}

	if (context.explosionManager && !enemyBulletHits.empty()) {
		context.explosionManager->CreateHitEffects(enemyBulletHits);
	}

	// ボス本体を固定したまま、通常敵同士の重なりだけを解消する。
	enemySeparationResolver_.Resolve(enemies);

	for (size_t index = 0; index < enemies.size(); ++index) {
		Enemy* enemy = enemies[index];
		// 接触ダメージは発生させず、めり込みだけを即座に解消する。
		if (!context.isAutoFlightMode && context.player && !context.player->IsDead() &&
			enemy->CanReceiveDamage()) {
			if (playerEnemyContactResolver_.Resolve(*context.player, *enemy)) {
				playerPos = context.player->GetPosition();
			}
		}

		// 近接攻撃の当たり判定
		if (context.player && context.player->IsMeleeAttacking()) {
			OBB meleeHitbox = context.player->GetMeleeHitbox();
			Sphere enemySphere;
			enemySphere.center = enemy->GetPosition();
			enemySphere.radius = enemy->GetCollisionRadius();
			if (CG2::Engine::MyMath::IsCollision(enemySphere, meleeHitbox)) {
				enemy->TakeDamage(context.player->GetMeleeDamage());
			}
		}

		// 近接攻撃の当たり判定（近接攻撃を持つ敵のみ有効）
		if (!context.isAutoFlightMode && enemy->IsMeleeActive() &&
			context.player && !context.player->IsDead()) {
			// 飛び蹴りの有効フレーム中は、弾と同じ危険アラートを維持する。
			if (context.combatAlertState) {
				context.combatAlertState->TriggerEnemyAttack(enemy->GetPosition());
			}
			OBB meleeOBB = enemy->GetMeleeBoxOBB();
			OBB playerOBB = context.player->GetOBB();
			if (CG2::Engine::MyMath::IsCollision(meleeOBB, playerOBB)) {
				context.player->TakeDamage(1);
			}
		}

		enemy->Update(playerPos, context.enemyBulletManager, obstacles);
		// 磁場が実際に展開されている範囲でのみ被曝する。効果時間はプレイヤーに保持する。
		const float jammingRadius = enemy->GetJammingRadius();
		if (!context.isAutoFlightMode && context.player && !context.player->IsDead() && jammingRadius > 0.0f) {
			const Vector3 offset = CG2::Engine::MyMath::Subtract(context.player->GetPosition(), enemy->GetPosition());
			if (CG2::Engine::MyMath::Dot(offset, offset) <= jammingRadius * jammingRadius) context.player->ApplyJamming();
		}
		if (GroundEnemy* groundEnemy = dynamic_cast<GroundEnemy*>(enemy)) {
			groundEnemyEffectProcessor_.Process(*groundEnemy, context.explosionManager, context.particleManager,
				context.onGroundEnemyNormalShotDefeat, context.onGroundEnemyHomingMissileDefeat);
		}
		if (Boss* boss = dynamic_cast<Boss*>(enemy)) {
			if (context.spawnBossMinions) enemies = context.spawnBossMinions(*boss);
		}
	}
}

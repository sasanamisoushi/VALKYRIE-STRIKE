#pragma once

#include <functional>

namespace CG2::Engine { class ExplosionManager; }
class GroundEnemy;
namespace CG2::Engine { class ParticleManager; }

// 地上敵が発行した演出イベントを、爆発とパーティクルの実行処理へ変換する。
class GroundEnemyEffectProcessor {
public:
	void Process(GroundEnemy& enemy, CG2::Engine::ExplosionManager* explosionManager, CG2::Engine::ParticleManager* particleManager,
		const std::function<void(GroundEnemy&)>& onNormalShotDefeat,
		const std::function<void(GroundEnemy&)>& onHomingMissileDefeat) const;
};

#include "GroundEnemyEffectProcessor.h"

#include "Game/enemy/GroundEnemy.h"
#include "engine/Particle/ExplosionManager.h"
#include "engine/Particle/ParticleManager.h"

namespace {
struct DirectionalBurstPreset {
	const char* groupName;
	int count;
	Vector4 color;
	float spread;
	float speed;
	float speedVariance;
	float startScale;
	float endScale;
	float minLifeTime;
	float maxLifeTime;
	float upwardBias;
};

constexpr DirectionalBurstPreset kArmorSparkBurst = {
	"test", 72, { 1.0f, 0.78f, 0.24f, 1.0f }, 0.50f,
	0.92f, 0.30f, 0.068f, 0.030f, 0.24f, 0.52f, 0.19f
};
constexpr DirectionalBurstPreset kTrackSkidSmokeBurst = {
	"smoke", 24, { 0.62f, 0.42f, 0.20f, 0.72f }, 0.82f,
	0.19f, 0.09f, 0.13f, 0.06f, 0.36f, 0.72f, 0.55f
};
constexpr DirectionalBurstPreset kTrackSkidSparkBurst = {
	"test", 14, { 1.0f, 0.34f, 0.05f, 0.92f }, 0.55f,
	0.33f, 0.12f, 0.032f, 0.014f, 0.16f, 0.32f, 0.30f
};
constexpr DirectionalBurstPreset kTurretMisfireBurst = {
	"test", 30, { 0.32f, 0.86f, 1.0f, 1.0f }, 0.18f,
	1.05f, 0.16f, 0.045f, 0.018f, 0.12f, 0.23f, 0.08f
};
constexpr DirectionalBurstPreset kStandardDefeatSmokeBurst = {
	"smoke", 64, { 0.28f, 0.20f, 0.14f, 0.90f }, 1.30f,
	0.55f, 0.22f, 0.22f, 0.10f, 0.55f, 1.10f, 0.80f
};
constexpr Vector3 kUpwardDirection = { 0.0f, 1.0f, 0.0f };

void EmitBurstPreset(
	CG2::Engine::ParticleManager* particleManager,
	const DirectionalBurstPreset& preset,
	const Vector3& position,
	const Vector3& direction) {
	if (!particleManager) {
		return;
	}
	particleManager->EmitDirectionalBurst(
		preset.groupName, position, direction, preset.count,
		preset.color, preset.spread, preset.speed, preset.speedVariance,
		preset.startScale, preset.endScale, preset.minLifeTime, preset.maxLifeTime, preset.upwardBias);
}
} // namespace

void GroundEnemyEffectProcessor::Process(GroundEnemy& enemy, CG2::Engine::ExplosionManager* explosionManager,
	CG2::Engine::ParticleManager* particleManager, const std::function<void(GroundEnemy&)>& onNormalShotDefeat,
	const std::function<void(GroundEnemy&)>& onHomingMissileDefeat) const {
	for (const GroundEnemy::EffectEvent& effect : enemy.ConsumeEffectEvents()) {
		switch (effect.type) {
		case GroundEnemy::EffectEvent::Type::ArmorSpark:
			if (explosionManager) {
				explosionManager->CreateHitEffects({ effect.position });
			}
			EmitBurstPreset(particleManager, kArmorSparkBurst, effect.position, effect.direction);
			break;
		case GroundEnemy::EffectEvent::Type::TrackSkid:
			EmitBurstPreset(particleManager, kTrackSkidSmokeBurst, effect.position, effect.direction);
			EmitBurstPreset(particleManager, kTrackSkidSparkBurst, effect.position, effect.direction);
			break;
		case GroundEnemy::EffectEvent::Type::ChainDetonation:
			if (explosionManager) {
				explosionManager->CreateHitEffects({ effect.position });
			}
			break;
		case GroundEnemy::EffectEvent::Type::TurretMisfire:
			EmitBurstPreset(particleManager, kTurretMisfireBurst, effect.position, effect.direction);
			break;
		case GroundEnemy::EffectEvent::Type::FinalExplosion:
			switch (effect.destructionEffect) {
			case GroundEnemy::DestructionEffect::NormalShot:
				// 通常弾はリングを出さない。Scene 側で火花と実体破片を飛散させる。
				if (onNormalShotDefeat) {
					onNormalShotDefeat(enemy);
				}
				break;
			case GroundEnemy::DestructionEffect::HomingMissile:
				// 誘導弾は爆炎を出さず、リングと敵モデルを中心へ収束させる。
				if (explosionManager) {
					explosionManager->CreateImplosionEffects({ effect.position });
				}
				if (onHomingMissileDefeat) {
					onHomingMissileDefeat(enemy);
				}
				break;
			case GroundEnemy::DestructionEffect::Standard:
				if (explosionManager) {
					explosionManager->CreateDestructionEffects(
						{ effect.position }, CG2::Engine::ExplosionManager::EffectTarget::GroundEnemy);
				}
				EmitBurstPreset(particleManager, kStandardDefeatSmokeBurst, effect.position, kUpwardDirection);
				break;
			}
			break;
		}
	}
}

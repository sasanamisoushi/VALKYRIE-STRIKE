#pragma once
#include "engine/Utility/ObjectView.h"
#include "Game/bullet/Missile.h"
#include "engine/Particle/ParticleManager.h"
#include "engine/Camera/Camera.h"
#include <list>
#include <memory>
#include <unordered_map>
#include <vector>

class Enemy;
class Obstacle; // 追加
class MissileManager {
public:
    // 敵を撃破した弾種をシーン側へ渡し、武器ごとの撃破演出を選べるようにする。
    struct DefeatedEnemy {
        Enemy* enemy = nullptr;
        MissileType projectileType = MissileType::Normal;
    };
	struct ShieldImpact {
		Vector3 position{};
		Vector3 normal{};
	};

    // 初期化（リストを空にするなど）
    void Initialize(CG2::Engine::ParticleManager* particleManager);

    // 全ミサイルの更新と、死んだミサイルの削除
    void Update(CG2::Engine::Camera *camera, CG2::Engine::ObjectView<Enemy> enemies,
        CG2::Engine::ObjectView<const Obstacle> obstacles,
        std::vector<Vector3> &hitPositions, std::vector<Vector3>& homingHitPositions,
		std::vector<ShieldImpact>& shieldImpacts,
        std::vector<DefeatedEnemy> &destroyedEnemies);

    void UpdateModels(CG2::Engine::Camera *camera = nullptr);

    // 全ミサイルの描画
    void Draw(CG2::Engine::Camera* camera = nullptr);
    void DrawEffects(CG2::Engine::Camera* camera);

    // ミサイルを発射する（GamePlaySceneから呼ばれる）
    void Shoot(const Vector3 &position, const Vector3 &velocity, MissileType type, const MissileTuning &tuning,
        const Enemy* target = nullptr, const Vector3* targetPoint = nullptr);

    // デバッグ表示用のゲッター
    std::vector<const Missile*> GetMissiles() const;

    // 敵が破棄される前に、追尾中のミサイルから対象参照を外す。
    void ClearTarget(const Enemy* target);
    void ClearAllTargets();

private:
    // ミサイルの実体を管理するリスト
    std::list<std::unique_ptr<Missile>> missiles_;
    CG2::Engine::ParticleManager* particleManager_ = nullptr;
    // 敵HPは整数のため、形態ごとの小数威力倍率を敵単位で繰り越す。
    // 例: 0.7x の通常弾は 10 発で合計 7 ダメージになる。
    std::unordered_map<Enemy*, float> damageCarry_;
};


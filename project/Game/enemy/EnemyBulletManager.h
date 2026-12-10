#pragma once
#include "engine/Utility/ObjectView.h"
#include "3D/Object3d.h"
#include "3D/Trail.h"
#include "engine/math/MyMath.h"
#include <vector>
#include <memory>
#include <list>
#include <array>
#include <cstdint>

class Player; // 前方宣言
class Obstacle; // 前方宣言
namespace CG2::Engine { class Camera; }

class EnemyBulletManager {
public:
    struct DamageSettings {
        int normal = 1;
        int homing = 1;
        int groundBeam = 1;
        int heavyCannon = 2;
        int bossGroundBeam = 2;
        int bossBeam = 3;
    };
    void SetDamageSettings(const DamageSettings& settings) { damageSettings_ = settings; }
    void Initialize();
    // プレイヤーへのポインタを受け取って当たり判定を行う
    void Update(Player *player, std::vector<Vector3> &hitPositions, CG2::Engine::ObjectView<const Obstacle> obstacles);
    void UpdateModels();
    // 弾幕時は描画数を制限し、命中判定とは独立して描画負荷だけを抑える。
    void Draw(CG2::Engine::Camera *camera = nullptr);

    // 弾を発射する
    void Shoot(const Vector3 &position, const Vector3 &velocity);
    void ShootHeavyCannon(const Vector3 &position, const Vector3 &velocity);
    void ShootBeam(const Vector3 &position, const Vector3 &velocity);
    void ShootGroundBeam(const Vector3 &position, const Vector3 &velocity);
    void ShootBossGroundBeam(const Vector3 &position, const Vector3 &velocity);
    void ShootMissile(const Vector3 &position, const Vector3 &velocity);

    // デバッグ表示用に公開する値だけの弾情報（内部の描画オブジェクトを露出させない）
    struct DebugBulletInfo {
        Vector3 position{};
        float collisionRadius = 0.2f;
    };

    // デバッグ表示用に生存中の弾の位置・半径だけを返す
    std::vector<DebugBulletInfo> GetActiveBulletDebugInfo() const;
    // 発射ごとに増える通番。HUD側が新しい敵攻撃だけを検出するために使う。
    uint64_t GetAttackSerial() const { return attackSerial_; }
    // 直近の攻撃の発射地点。画面端アラートの方角計算に使う。
    const Vector3& GetLastAttackPosition() const { return lastAttackPosition_; }

private:
    // 弾1発の内部データ構造
    struct Bullet {
        std::unique_ptr<CG2::Engine::Object3d> object;
        std::unique_ptr<CG2::Engine::Trail> thrusterTrail;
        std::unique_ptr<CG2::Engine::Object3d> thrusterObject;
        std::unique_ptr<CG2::Engine::Object3d> thrusterFlareObject;
        Vector3 position;
        Vector3 velocity;
        bool isDead = true; // デフォルトは非アクティブ
        int lifeTimer = 120; // 120フレーム（2秒）で自然消滅
        float collisionRadius = 0.2f;
        int damage = 1;
        bool isHoming = false;
        bool missedByDodge = false;
        float speed = 0.25f;
        int elapsedFrames = 0;
        float phaseOffset = 0.0f;
        float waveSign = 1.0f;
        float spiralSpeed = 0.12f;
        float beamVisualTime = 0.0f;
        size_t poolIndex = 0;
        bool isGroundBeam = false;
    };
    void ShootConfigured(const Vector3 &position, const Vector3 &velocity, const Vector3 &scale,
                         float collisionRadius, int damage, int lifeTimer, const char *modelName,
                         bool isGroundBeam = false);
    void EnsureGroundBeamVisual(Bullet &bullet);
    static const size_t kMaxBullets = 200; // 弾の最大プール数
    static const size_t kMaxVisibleBullets = 96;
    std::vector<Bullet> bullets_;
    uint64_t attackSerial_ = 0;
    Vector3 lastAttackPosition_{};
    DamageSettings damageSettings_{};
};

#pragma once
#include "engine/Utility/ObjectView.h"
#include "Enemy.h"
#include "Game/combat/JammingState.h"
#include <array>
#include <memory>

class JammerEnemy : public Enemy {
public:
    JammerEnemy() = default;
    ~JammerEnemy() override = default;

    void Initialize(const Vector3 &position) override;
    void Update(const Vector3 &playerPos, EnemyBulletManager *bulletManager, CG2::Engine::ObjectView<const Obstacle> obstacles) override;
    void Draw() override;
    void DrawTransparent() override;
    void UpdateModel() override;

    // ジャミングフィールドの半径を取得
    float GetJammingRadius() const override { return IsDead() ? 0.0f : weaponState_.GetRadius(fieldRadius_); }
    float GetJammingVisualRadius() const;
    // 本編・既存個体・新規出現個体で共通の調整値。
    static void SetFieldRadius(float radius) { fieldRadius_ = std::clamp(radius, 5.0f, 300.0f); }
    static float GetFieldRadius() { return fieldRadius_; }
    static void SetChargeRadius(float radius) { chargeRadius_ = std::clamp(radius, 0.1f, 300.0f); }
    static float GetChargeRadius() { return (std::min)(chargeRadius_, fieldRadius_); }
    JammingWeaponState::Phase GetJammingPhase() const { return weaponState_.GetPhase(); }
    void SetStationaryTestMode(bool enabled) { stationaryTestMode_ = enabled; }
    bool IsStationaryTestMode() const { return stationaryTestMode_; }
    void BeginJammingTest() { if (stationaryTestMode_) weaponState_.BeginCharge(); UpdateModel(); }
    void PreviewFullFieldForTest() { if (stationaryTestMode_) weaponState_.PreviewFullField(); UpdateModel(); }
    void PreviewChargeForTest() { if (stationaryTestMode_) weaponState_.PreviewCharge(); UpdateModel(); }

private:
    JammingWeaponState weaponState_;
    inline static float fieldRadius_ = JammingWeaponState::kRadius;
    inline static float chargeRadius_ = 8.0f;
    bool stationaryTestMode_ = false;
    float fieldAnimationTime_ = 0.0f;
    // 個体ごとのマテリアルを持ち、予兆・発動の色や時間が他の敵へ混ざらないようにする。
    std::unique_ptr<CG2::Engine::Model> fieldModel_;
    std::array<std::unique_ptr<CG2::Engine::Model>, 3> waveModels_;
    std::unique_ptr<CG2::Engine::Model> ringModel_;
    std::unique_ptr<CG2::Engine::Object3d> jammingSphere_;
    std::array<std::unique_ptr<CG2::Engine::Object3d>, 3> waveShells_;
    std::array<std::unique_ptr<CG2::Engine::Object3d>, 3> fieldRings_;
};

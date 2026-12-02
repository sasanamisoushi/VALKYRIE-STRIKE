#pragma once
#include "Enemy.h"
#include "Game/combat/JammingState.h"
#include <array>
#include <memory>

class JammerEnemy : public Enemy {
public:
    JammerEnemy() = default;
    ~JammerEnemy() override = default;

    void Initialize(const Vector3 &position) override;
    void Update(const Vector3 &playerPos, EnemyBulletManager *bulletManager, const std::list<std::unique_ptr<Obstacle>> &obstacles) override;
    void Draw() override;
    void DrawTransparent() override;
    void UpdateModel() override;

    // ジャミングフィールドの半径を取得
    float GetJammingRadius() const override { return IsDead() ? 0.0f : weaponState_.GetRadius(); }

private:
    JammingWeaponState weaponState_;
    std::unique_ptr<Object3d> jammingSphere_;
    std::array<std::unique_ptr<Object3d>, 3> fieldRings_;
};

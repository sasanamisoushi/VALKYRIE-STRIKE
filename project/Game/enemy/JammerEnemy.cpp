#include "JammerEnemy.h"
#include "3D/Object3dCommon.h"
#include "3D/ModelManager.h"
#include "Game/enemy/EnemyBulletManager.h"
#include "Game/obstacle/Obstacle.h"
#include <cmath>

namespace {
constexpr const char* kFieldModel = "JammerWeaponField";
constexpr const char* kActiveRingModel = "JammerWeaponActiveRing";
constexpr const char* kChargeRingModel = "JammerWeaponChargeRing";

void PrepareFieldModels() {
    ModelManager* models = ModelManager::GetInstance();
    if (!models->FindModel(kFieldModel)) {
        models->CreateSphereModel(kFieldModel, 24);
        Model* field = models->FindModel(kFieldModel);
        field->SetTextureFilePath("resources/white1x1.png");
        field->SetEnableLighting(false);
        field->SetColor({ 0.08f, 0.65f, 0.85f, 0.055f });
        field->SetFresnelEmission(3.0f, 0.65f);
        field->SetAlphaReference(0.0f);
    }
    const char* names[] = { kActiveRingModel, kChargeRingModel };
    const Vector4 colors[] = { {0.12f, 0.90f, 1.0f, 0.55f}, {1.0f, 0.45f, 0.08f, 0.75f} };
    for (int i = 0; i < 2; ++i) {
        if (models->FindModel(names[i])) continue;
        models->CreateRingModel(names[i], 96, 1.0f, 0.990f);
        Model* ring = models->FindModel(names[i]);
        ring->SetTextureFilePath("resources/white1x1.png");
        ring->SetEnableLighting(false);
        ring->SetColor(colors[i]);
        ring->SetAlphaReference(0.0f);
    }
}
}

void JammerEnemy::Initialize(const Vector3 &position) {
    Enemy::Initialize(position);
    weaponState_.Reset();
    PrepareFieldModels();

    // 見た目を少し変える（黄色にするなど）
    if (Object3d* obj = GetObject3d(); obj && obj->GetModel()) {
        obj->GetModel()->SetColor({ 0.8f, 0.8f, 0.1f, 1.0f });
    }

    // ジャミングフィールドの球体エフェクトを初期化
    jammingSphere_ = std::make_unique<Object3d>();
    jammingSphere_->Initialize(Object3dCommon::GetInstance());
    jammingSphere_->SetModel(kFieldModel);
    for (auto& ring : fieldRings_) {
        ring = std::make_unique<Object3d>();
        ring->Initialize(Object3dCommon::GetInstance());
        ring->SetModel(kActiveRingModel);
    }
    UpdateModel();
}

void JammerEnemy::Update(const Vector3 &playerPos, EnemyBulletManager *bulletManager, const std::list<std::unique_ptr<Obstacle>> &obstacles) {
    // 移動AIは共有するが、通常弾ではなく磁場を武器として使う。
    Enemy::Update(playerPos, nullptr, obstacles);
    if (IsDead()) return;
    ResetAttackTimer(0);
    const Vector3 offset = MyMath::Subtract(playerPos, GetPosition());
    const float triggerRadius = JammingWeaponState::kRadius * 1.5f;
    weaponState_.Advance(MyMath::Dot(offset, offset) <= triggerRadius * triggerRadius);
    UpdateModel();
}

void JammerEnemy::Draw() {
    Enemy::Draw();

}

void JammerEnemy::DrawTransparent() {
    if (IsDead() || weaponState_.GetPhase() == JammingWeaponState::Phase::Cooldown) return;
    Object3dCommon* common = Object3dCommon::GetInstance();
    if (weaponState_.GetPhase() == JammingWeaponState::Phase::Active && jammingSphere_) {
        common->SetAlphaBlendDrawSettings();
        jammingSphere_->Update();
        jammingSphere_->Draw();
    }
    common->SetEffectDrawSettings();
    for (const auto& ring : fieldRings_) {
        if (!ring) continue;
        ring->Update();
        ring->Draw();
    }
    common->SetCommonDrawSettings();
}

void JammerEnemy::UpdateModel() {
    Enemy::UpdateModel();
    const bool charging = weaponState_.GetPhase() == JammingWeaponState::Phase::Charging;
    const float progress = weaponState_.GetChargeProgress();
    const float radius = charging ? 4.0f + progress * 8.0f + std::sin(progress * 25.0f) * 0.5f
        : (std::max)(0.01f, weaponState_.GetRadius());
    if (jammingSphere_) {
        jammingSphere_->SetScale({ radius, radius, radius });
        jammingSphere_->SetTranslate(GetPosition());
        jammingSphere_->Update();
    }
    for (size_t i = 0; i < fieldRings_.size(); ++i) {
        if (!fieldRings_[i]) continue;
        fieldRings_[i]->SetModel(charging ? kChargeRingModel : kActiveRingModel);
        fieldRings_[i]->SetScale({ radius, radius, radius });
        fieldRings_[i]->SetTranslate(GetPosition());
        constexpr float kHalfPi = 1.57079632679f;
        fieldRings_[i]->SetRotate(i == 0 ? Vector3{0, 0, 0}
            : (i == 1 ? Vector3{kHalfPi, 0, 0} : Vector3{0, kHalfPi, 0}));
        fieldRings_[i]->Update();
    }
}

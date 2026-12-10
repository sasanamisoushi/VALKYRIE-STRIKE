#include "engine/Utility/ObjectView.h"
#include "JammerEnemy.h"
#include "3D/Object3dCommon.h"
#include "3D/ModelManager.h"
#include "Game/enemy/EnemyBulletManager.h"
#include "Game/obstacle/Obstacle.h"
#include <cmath>

namespace {
constexpr float kTwoPi = 6.28318530718f;

void PrepareDigitalMaterial(CG2::Engine::Model& model) {
    model.SetTextureFilePath("resources/white1x1.png");
    model.SetEnableLighting(false);
    model.SetAlphaReference(0.0f);
}
}

void JammerEnemy::Initialize(const Vector3 &position) {
    Enemy::Initialize(position);
    weaponState_.Reset();
    fieldAnimationTime_ = 0.0f;
    CG2::Engine::ModelCommon* modelCommon = CG2::Engine::ModelManager::GetInstance()->GetModelCommon();
    fieldModel_ = std::make_unique<CG2::Engine::Model>();
    fieldModel_->InitializeSphere(modelCommon, 32);
    for (auto& model : waveModels_) {
        model = std::make_unique<CG2::Engine::Model>();
        model->InitializeSphere(modelCommon, 32);
        PrepareDigitalMaterial(*model);
    }
    ringModel_ = std::make_unique<CG2::Engine::Model>();
    ringModel_->InitializeRing(modelCommon, 128, 1.0f, 0.992f);
    PrepareDigitalMaterial(*fieldModel_);
    PrepareDigitalMaterial(*ringModel_);

    // 見た目を少し変える（黄色にするなど）
    if (CG2::Engine::Object3d* obj = GetObject3d(); obj && obj->GetModel()) {
        obj->GetModel()->SetColor({ 0.8f, 0.8f, 0.1f, 1.0f });
    }

    // 外周のデジタル格子と、中心から広がる3層の電磁波。
    jammingSphere_ = std::make_unique<CG2::Engine::Object3d>();
    jammingSphere_->Initialize(CG2::Engine::Object3dCommon::GetInstance());
    jammingSphere_->SetModelPointer(fieldModel_.get());
    for (size_t i = 0; i < waveShells_.size(); ++i) {
        auto& wave = waveShells_[i];
        wave = std::make_unique<CG2::Engine::Object3d>();
        wave->Initialize(CG2::Engine::Object3dCommon::GetInstance());
        wave->SetModelPointer(waveModels_[i].get());
    }
    for (auto& ring : fieldRings_) {
        ring = std::make_unique<CG2::Engine::Object3d>();
        ring->Initialize(CG2::Engine::Object3dCommon::GetInstance());
        ring->SetModelPointer(ringModel_.get());
    }
    UpdateModel();
}

void JammerEnemy::Update(const Vector3 &playerPos, EnemyBulletManager *bulletManager, CG2::Engine::ObjectView<const Obstacle> obstacles) {
    // 移動AIは共有するが、通常弾ではなく磁場を武器として使う。
    if (!stationaryTestMode_) Enemy::Update(playerPos, nullptr, obstacles);
    if (IsDead()) return;
    // ゲーム更新時だけ進める。ImGuiで停止したプレビューは完全に静止する。
    fieldAnimationTime_ = std::fmod(fieldAnimationTime_ + 1.0f / 60.0f, 60.0f);
    ResetAttackTimer(0);
    const Vector3 offset = CG2::Engine::MyMath::Subtract(playerPos, GetPosition());
    const float triggerRadius = fieldRadius_ * 1.5f;
    weaponState_.Advance(CG2::Engine::MyMath::Dot(offset, offset) <= triggerRadius * triggerRadius);
    UpdateModel();
}

void JammerEnemy::Draw() {
    Enemy::Draw();

}

float JammerEnemy::GetJammingVisualRadius() const {
    if (IsDead()) return 0.0f;
    return weaponState_.GetPhase() == JammingWeaponState::Phase::Charging
        ? weaponState_.GetChargeRadius(chargeRadius_, fieldRadius_) : GetJammingRadius();
}

void JammerEnemy::DrawTransparent() {
    if (IsDead() || weaponState_.GetPhase() == JammingWeaponState::Phase::Cooldown) return;
    UpdateModel(); // 停止中のImGui調整も、同じフレームの見た目へ反映する。
    CG2::Engine::Object3dCommon* common = CG2::Engine::Object3dCommon::GetInstance();
    common->SetAdditiveFieldDrawSettings();
    // 面を塗らず、格子・信号片・波面だけを加算発光させる。
    if (jammingSphere_) jammingSphere_->Draw();
    if (weaponState_.GetPhase() == JammingWeaponState::Phase::Active) {
        for (const auto& wave : waveShells_) {
            if (wave) wave->Draw();
        }
    }
    for (const auto& ring : fieldRings_) {
        if (!ring) continue;
        ring->Draw();
    }
    common->SetCommonDrawSettings();
}

void JammerEnemy::UpdateModel() {
    Enemy::UpdateModel();
    const bool charging = weaponState_.GetPhase() == JammingWeaponState::Phase::Charging;
    const float radius = charging ? weaponState_.GetChargeRadius(chargeRadius_, fieldRadius_)
        : (std::max)(0.01f, weaponState_.GetRadius(fieldRadius_));
    if (fieldModel_) {
        fieldModel_->SetColor(charging ? Vector4{1.0f, 0.40f, 0.06f, 0.26f} : Vector4{0.10f, 0.70f, 1.0f, 0.24f});
        fieldModel_->SetProceduralEnergy(fieldAnimationTime_, 0.65f, 32.0f, 0, 2);
    }
    if (ringModel_) {
        ringModel_->SetColor(charging ? Vector4{1.0f, 0.47f, 0.08f, 0.65f} : Vector4{0.15f, 0.85f, 1.0f, 0.55f});
        ringModel_->SetProceduralEnergy(fieldAnimationTime_, 1.0f, 48.0f, 0, 3);
    }
    if (jammingSphere_) {
        jammingSphere_->SetScale({ radius, radius, radius });
        jammingSphere_->SetTranslate(GetPosition());
        jammingSphere_->Update();
    }
    for (size_t i = 0; i < waveShells_.size(); ++i) {
        if (!waveShells_[i]) continue;
        const float phase = std::fmod(fieldAnimationTime_ * 0.75f + static_cast<float>(i) / 3.0f, 1.0f);
        // 0と1の両端で小さく滑らかに消す。波が中心へ瞬間移動する継ぎ目を隠す。
        const float envelope = std::clamp(phase * 8.0f, 0.0f, 1.0f)
            * std::clamp((1.0f - phase) * 5.0f, 0.0f, 1.0f);
        const float waveRadius = (std::max)(0.0001f, radius * phase);
        waveModels_[i]->SetColor({0.14f, 0.88f, 1.0f, 0.32f * envelope});
        waveModels_[i]->SetProceduralEnergy(fieldAnimationTime_, 1.05f, 24.0f, 0, 2);
        waveShells_[i]->SetScale({waveRadius, waveRadius, waveRadius});
        waveShells_[i]->SetTranslate(GetPosition());
        waveShells_[i]->SetRotate({0.0f, static_cast<float>(i) * kTwoPi / 3.0f, 0.0f});
        waveShells_[i]->Update();
    }
    for (size_t i = 0; i < fieldRings_.size(); ++i) {
        if (!fieldRings_[i]) continue;
        fieldRings_[i]->SetScale({ radius, radius, radius });
        fieldRings_[i]->SetTranslate(GetPosition());
        constexpr float kHalfPi = 1.57079632679f;
        const float spin = fieldAnimationTime_ * (charging ? 0.35f : 0.18f);
        fieldRings_[i]->SetRotate(i == 0 ? Vector3{0, 0, spin}
            : (i == 1 ? Vector3{kHalfPi, spin, 0} : Vector3{spin, kHalfPi, 0}));
        fieldRings_[i]->Update();
    }
}

#pragma once
#include <algorithm>

// 固定60FPSの戦闘時間だけで進行する。描画・一時停止中のモデル更新では進めない。
class JammingWeaponState {
public:
    enum class Phase { Cooldown, Charging, Active };
    static constexpr float kRadius = 80.0f;
    static constexpr int kChargeFrames = 48;
    static constexpr int kActiveFrames = 120;
    static constexpr int kExpansionFrames = 36;
    static constexpr int kCooldownFrames = 300;
    static constexpr int kInitialDelayFrames = 90;

    void Reset() { phase_ = Phase::Cooldown; remaining_ = kInitialDelayFrames; }
    void BeginCharge() { phase_ = Phase::Charging; remaining_ = kChargeFrames; }
    void PreviewCharge() { phase_ = Phase::Charging; remaining_ = 0; }
    void PreviewFullField() { phase_ = Phase::Active; remaining_ = kActiveFrames - kExpansionFrames + 1; }
    void Advance(bool targetInRange) {
        if (remaining_ > 0) --remaining_;
        if (remaining_ > 0) return;
        if (phase_ == Phase::Cooldown) {
            if (targetInRange) { phase_ = Phase::Charging; remaining_ = kChargeFrames; }
        } else if (phase_ == Phase::Charging) {
            phase_ = Phase::Active;
            remaining_ = kActiveFrames;
        } else {
            phase_ = Phase::Cooldown;
            remaining_ = kCooldownFrames;
        }
    }
    Phase GetPhase() const { return phase_; }
    float GetRadius(float maximumRadius = kRadius) const {
        return phase_ == Phase::Active ? std::clamp(maximumRadius, 5.0f, 300.0f) * std::clamp(
            static_cast<float>(kActiveFrames - remaining_ + 1) / kExpansionFrames, 0.0f, 1.0f) : 0.0f;
    }
    float GetChargeProgress() const {
        return phase_ == Phase::Charging ? 1.0f - static_cast<float>(remaining_) / kChargeFrames : 0.0f;
    }
    float GetChargeRadius(float maximumRadius, float maximumFieldRadius) const {
        if (phase_ != Phase::Charging) return 0.0f;
        const float radius = std::clamp(maximumRadius, 0.1f, std::clamp(maximumFieldRadius, 5.0f, 300.0f));
        return radius * (1.0f / 3.0f + GetChargeProgress() * (2.0f / 3.0f));
    }
private:
    Phase phase_ = Phase::Cooldown;
    int remaining_ = kInitialDelayFrames;
};

class JammingStatus {
public:
    static constexpr int kDurationFrames = 180;
    void Reset() { remaining_ = 0; }
    void Advance() { if (remaining_ > 0) --remaining_; }
    void Apply() { remaining_ = kDurationFrames; } // 滞在中は更新。範囲外でも残り時間は維持する。
    bool IsActive() const { return remaining_ > 0; }
    int GetRemainingFrames() const { return remaining_; }
private:
    int remaining_ = 0;
};

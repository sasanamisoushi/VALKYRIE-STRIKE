#include "Player.h"

#include <algorithm>
#include <cmath>

namespace {
float LengthSq(const Vector3& value) {
    return value.x * value.x + value.y * value.y + value.z * value.z;
}

Vector3 NormalizeOrZero(const Vector3& value) {
    const float lengthSq = LengthSq(value);
    if (lengthSq <= 0.0001f) {
        return { 0.0f, 0.0f, 0.0f };
    }
    const float inverseLength = 1.0f / std::sqrt(lengthSq);
    return { value.x * inverseLength, value.y * inverseLength, value.z * inverseLength };
}

float CameraPitchFromForward(const Vector3& forward) {
    const Vector3 normalizedForward = NormalizeOrZero(forward);
    if (LengthSq(normalizedForward) <= 0.0001f) {
        return 0.0f;
    }
    return std::clamp(-std::asin(std::clamp(normalizedForward.y, -1.0f, 1.0f)), -1.2f, 1.2f);
}
}

void Player::Destroy() {
    isDead_ = true;
    isGuarding_ = false;
    SetPresentationThrustersVisible(false);
    // ゲームオーバーのシネマティック中は、爆発に包まれる機体を描画し続ける。
    // シーン遷移または再初期化でモデルは通常どおり破棄される。
}

void Player::TakeDamage(int damage) {
    if (damage <= 0) return;
    if (isDead_ || isSpecialAttackActive_ || IsDodging() || IsGuarding()) return;
    hp_ -= damage;
    if (hp_ <= 0) {
        hp_ = 0;
        Destroy();
    }
}

void Player::SetMaxHP(int maxHP) {
    const int clampedMaxHP = std::clamp(maxHP, 1, 1000);
    if (!isDead_) {
        hp_ = std::clamp(hp_ + clampedMaxHP - maxHP_, 1, clampedMaxHP);
    }
    maxHP_ = clampedMaxHP;
}

void Player::SetSpecialAttackActive(bool active) {
    if (active && !isSpecialAttackActive_) {
		specialAttackCutInProgress_ = 0.0f;
		specialAttackFiringFrame_ = -1;
		specialAttackCameraPending_ = true;
		// 変形ブーストや回避の残りをカットインへ持ち越さない。
		transformCameraFramesRemaining_ = 0;
		transformBrakeCameraFramesRemaining_ = 0;
		transformBoostFramesRemaining_ = 0;
		transformChargeFramesRemaining_ = 0;
		transformBrakeFramesRemaining_ = 0;
		dodgeTimer_ = 0;
		guardScale_ = 0.0f;
		velocity_ = {0.0f, 0.0f, 0.0f};
		// カメラはロック対象へ先に回り込むことがある。変形前の機首ピッチを
		// ガウォークの分離ピッチから復元し、実際の進行方向から旋回を始める。
		const Vector3 bodyForward = NormalizeOrZero(GetForwardVector());
		specialAttackCameraYaw_ = std::atan2(bodyForward.x, bodyForward.z);
		specialAttackCameraPitch_ = CameraPitchFromForward(bodyForward);
    }
    isSpecialAttackActive_ = active;
	if (!active) specialAttackCameraPending_ = false;
}

void Player::SetSongActive(bool active) {
    isSongActive_ = active;
}

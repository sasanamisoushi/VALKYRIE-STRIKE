#include "ParticleEmitter.h"
#include <algorithm>
#include <cmath>

namespace CG2::Engine {
void ParticleEmitter::SetCount(uint32_t count) {
    count_ = (std::min)(count, 1000u);
}

void ParticleEmitter::SetFrequency(float seconds) {
    frequency_ = std::isfinite(seconds) ? (std::max)(seconds, 1.0f / 60.0f) : 0.1f;
}

void ParticleEmitter::SetColor(const Vector4& color) {
    auto channel = [](float value) {
        return std::isfinite(value) ? std::clamp(value, 0.0f, 1.0f) : 1.0f;
    };
    color_ = { channel(color.x), channel(color.y), channel(color.z), channel(color.w) };
}

// コンストラクタの実装
ParticleEmitter::ParticleEmitter(const std::string &name, const Vector3 &position, ParticleManager *particleManager)
    : name_(name), position_(position), pManager_(particleManager) // メンバ変数に書き込み
{
}

void ParticleEmitter::Update() {
    //時刻を進める
    const float kDeltaTime = 1.0f / 60.0f; // 60FPS固定と仮定
	frameCount_ += kDeltaTime;

    // 発生頻度より大きいなら発生
    // 余計に過ぎた時間も加味して頻度計算する（whileループにすることで遅れを取り戻す）
    while (frameCount_ >= frequency_) {

        // 作った関数を呼ぶだけ
        Emit();

        frameCount_ -= frequency_;
    }
}

void ParticleEmitter::Emit() {
    // マネージャが設定されているか確認
    if (pManager_) {
        pManager_->Emit(name_, position_, count_, color_);
    }

}
}

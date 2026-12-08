#pragma once

// 60 FPS。4秒の連続加速で過熱し、3秒の冷却で再使用可能になる。
// 整数で管理し、満タン・0の境界を丸め誤差なく判定する。
class BoostState {
public:
    static constexpr int kMaximumHeat = 720;
    static constexpr int kHeatPerBoostFrame = 3;
    static constexpr int kCoolingPerFrame = 4;

    void Reset() { heat_ = 0; overheated_ = false; boosting_ = false; }

    void Update(bool boostRequested) {
        boosting_ = false;
        if (overheated_ || !boostRequested) {
            heat_ = heat_ > kCoolingPerFrame ? heat_ - kCoolingPerFrame : 0;
            if (heat_ == 0) overheated_ = false;
            // 完全冷却したフレームの次から再加速できる。
            return;
        }
        heat_ += kHeatPerBoostFrame;
        if (heat_ >= kMaximumHeat) {
            heat_ = kMaximumHeat;
            overheated_ = true;
            return;
        }
        boosting_ = true;
    }

    float GetHeatRatio() const { return static_cast<float>(heat_) / kMaximumHeat; }
    // 回避コストはゲージの残量から支払う。過熱中や残量不足では発動しない。
    bool TryConsume(int heatCost) {
        if (overheated_ || heatCost <= 0 || heat_ > kMaximumHeat - heatCost) return false;
        heat_ += heatCost;
        if (heat_ >= kMaximumHeat) { overheated_ = true; boosting_ = false; }
        return true;
    }
    bool IsOverheated() const { return overheated_; }
    bool IsBoosting() const { return boosting_; }

private:
    int heat_ = 0;
    bool overheated_ = false;
    bool boosting_ = false;
};

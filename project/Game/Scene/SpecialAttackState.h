#pragma once

#include <algorithm>

// 必殺技のゲージ消費、継続フレーム、回復を管理する。
// 標的選択・ミサイル発射・プレイヤーの形態変更はGamePlaySceneが担当する。
class SpecialAttackState {
public:
	static constexpr float kMaximumGauge = 100.0f;

	void Reset();
	bool CanStart(float cost) const;
	bool TryStart(float cost, int cutInFrames = 45);
	bool IsFireFrame(int intervalFrames) const;
	bool Advance(int durationFrames);
	void Recover(float amount);

	float GetGauge() const { return gauge_; }
	bool IsActive() const { return active_; }
	bool IsCutIn() const { return active_ && frame_ < cutInFrames_; }
	int GetFiringFrame() const { return frame_ - cutInFrames_; }
	float GetCutInProgress() const { return std::clamp(static_cast<float>(frame_) / (std::max)(1, cutInFrames_), 0.0f, 1.0f); }
	void Cancel() { active_ = false; frame_ = 0; }

private:
	float gauge_ = kMaximumGauge;
	bool active_ = false;
	int frame_ = 0;
	int cutInFrames_ = 45;
};

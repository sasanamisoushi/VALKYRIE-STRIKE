#pragma once
#include "engine/math/MyMath.h"

// ボス墜落時の初期姿勢と速度を管理する。
class BossClearCrashState {
public:
	void Reset();
	void Start(const Vector3& initialRotation, const Vector3& velocity);
	const Vector3& GetVelocity() const { return velocity_; }
	const Vector3& GetInitialRotation() const { return initialRotation_; }
	// 墜落演出の運動はこのクラスで完結させ、内部ベクトルの可変参照は公開しない。
	void SetHorizontalVelocity(float x, float z);
	void SetMinimumDownwardSpeed(float speed);
	void AdvanceFall(float gravity, float airDrag, float deltaTime);
private:
	Vector3 initialRotation_{};
	Vector3 velocity_{};
};

#include "BossClearCrashState.h"
void BossClearCrashState::Reset() { initialRotation_ = {}; velocity_ = {}; }
void BossClearCrashState::Start(const Vector3& initialRotation, const Vector3& velocity) { initialRotation_ = initialRotation; velocity_ = velocity; }

void BossClearCrashState::SetHorizontalVelocity(float x, float z) {
	velocity_.x = x;
	velocity_.z = z;
}

void BossClearCrashState::SetMinimumDownwardSpeed(float speed) {
	if (velocity_.y > speed) {
		velocity_.y = speed;
	}
}

void BossClearCrashState::AdvanceFall(float gravity, float airDrag, float deltaTime) {
	velocity_.y -= gravity * deltaTime;
	velocity_.x *= airDrag;
	velocity_.z *= airDrag;
}

#include "Player.h"
#include "Game/base/GameSettings.h"

#include <algorithm>
#include <cmath>

namespace {
	constexpr float kBattroidGravity = 0.006f;
	constexpr float kBattroidMaxFallSpeed = 0.16f;
	// 真上・真下（±90度）での軸破綻と反転を防ぐため、ファイターのピッチ角を ±78度 に制限する。
	constexpr float kMaxFighterPitch = 78.0f * (3.14159265f / 180.0f);

	float LengthSq(const Vector3& value) {
		return value.x * value.x + value.y * value.y + value.z * value.z;
	}

	float Length(const Vector3& value) {
		return std::sqrt(LengthSq(value));
	}

	Vector3 Add(const Vector3& a, const Vector3& b) {
		return { a.x + b.x, a.y + b.y, a.z + b.z };
	}

	Vector3 Scale(const Vector3& value, float scalar) {
		return { value.x * scalar, value.y * scalar, value.z * scalar };
	}

	Vector3 NormalizeOrZero(const Vector3& value) {
		const float length = Length(value);
		if (length <= 0.0001f) {
			return { 0.0f, 0.0f, 0.0f };
		}
		return Scale(value, 1.0f / length);
	}

	Vector3 ClampLength(const Vector3& value, float maxLength) {
		const float length = Length(value);
		if (length <= maxLength || length <= 0.0001f) {
			return value;
		}
		return Scale(value, maxLength / length);
	}

	Quaternion MakeYawPitchQuaternion(float yaw, float pitch) {
		const float clampedPitch = std::clamp(pitch, -kMaxFighterPitch, kMaxFighterPitch);
		Quaternion qPitch = CG2::Engine::MyMath::MakeAxisAngle({ 1.0f, 0.0f, 0.0f }, clampedPitch);
		Quaternion qYaw = CG2::Engine::MyMath::MakeAxisAngle({ 0.0f, 1.0f, 0.0f }, yaw);
		return CG2::Engine::MyMath::Normalize(CG2::Engine::MyMath::Multiply(qYaw, qPitch));
	}

	Quaternion MakeNoRollLookQuaternion(const Vector3& forward, float fallbackYaw = 0.0f) {
		Vector3 normalizedForward = NormalizeOrZero(forward);
		if (LengthSq(normalizedForward) <= 0.0001f) {
			normalizedForward = { std::sin(fallbackYaw), 0.0f, std::cos(fallbackYaw) };
		}

		const float clampedY = std::clamp(normalizedForward.y, -1.0f, 1.0f);
		const float pitch = std::clamp(-std::asin(clampedY), -kMaxFighterPitch, kMaxFighterPitch);
		const float horizontalLenSq = normalizedForward.x * normalizedForward.x + normalizedForward.z * normalizedForward.z;
		const float yaw = horizontalLenSq > 0.0001f
			? std::atan2(normalizedForward.x, normalizedForward.z)
			: fallbackYaw;
		return MakeYawPitchQuaternion(yaw, pitch);
	}

	Quaternion MakeYawQuaternionFromForward(const Vector3& forward) {
		Vector3 flatForward = NormalizeOrZero({ forward.x, 0.0f, forward.z });
		if (LengthSq(flatForward) <= 0.0001f) {
			flatForward = { 0.0f, 0.0f, 1.0f };
		}

		const float yaw = std::atan2(flatForward.x, flatForward.z);
		return CG2::Engine::MyMath::Normalize(CG2::Engine::MyMath::MakeAxisAngle({ 0.0f, 1.0f, 0.0f }, yaw));
	}

	float CameraPitchFromForward(const Vector3& forward) {
		Vector3 normalizedForward = NormalizeOrZero(forward);
		if (LengthSq(normalizedForward) <= 0.0001f) {
			return 0.0f;
		}
		return std::clamp(-std::asin(std::clamp(normalizedForward.y, -1.0f, 1.0f)), -1.2f, 1.2f);
	}
}

void Player::Move(bool rotationLocked) {
	auto input = CG2::Engine::Input::GetInstance();

	if (input->TriggerAction(CG2::Engine::PlayerAction::TransformFighter)) ChangeMode(PlayerMode::Fighter);
	if (input->TriggerAction(CG2::Engine::PlayerAction::TransformGerwalk) ||
		input->TriggerControllerButton(XINPUT_GAMEPAD_DPAD_LEFT)) ChangeMode(PlayerMode::Gerwalk);
	if (input->TriggerAction(CG2::Engine::PlayerAction::TransformBattroid)) ChangeMode(PlayerMode::Battroid);
	if (input->TriggerControllerButton(XINPUT_GAMEPAD_Y)) {
		PlayerMode nextMode = static_cast<PlayerMode>((static_cast<int>(currentMode_) + 1) % 3);
		ChangeMode(nextMode);
	}

	PlayerModeParams& p = modeParams_[static_cast<int>(currentMode_)];
	const bool boostRequested = currentMode_ == PlayerMode::Fighter && transformChargeFramesRemaining_ == 0 &&
		(input->PushAction(CG2::Engine::PlayerAction::MoveForward) || transformBoostFramesRemaining_ > 0);
	boostState_.Update(boostRequested);
	if (boostState_.IsOverheated()) {
		// 変形ブーストで過熱制限を回避できないよう、残りの自動加速も終了する。
		transformChargeFramesRemaining_ = 0;
		transformBoostFramesRemaining_ = 0;
	}
	const bool isTransformAutoFlight = transformChargeFramesRemaining_ > 0 || transformBoostFramesRemaining_ > 0;
	rotationLocked = rotationLocked || isTransformAutoFlight;
	const float transformTurnMultiplier = transformTurnBoostFramesRemaining_ > 0
		? transformPhysicsParams_.fgTurnBoostMult : 1.0f;
	const float pitchSpeed = p.pitchSpeed * transformTurnMultiplier;
	const float yawSpeed = p.yawSpeed * transformTurnMultiplier;
	const float rollSpeed = p.rollSpeed * transformTurnMultiplier;

	const bool moveForward = input->PushAction(CG2::Engine::PlayerAction::MoveForward);
	const bool moveUp = input->PushAction(CG2::Engine::PlayerAction::MoveUp);
	const bool moveDown = input->PushAction(CG2::Engine::PlayerAction::MoveDown);
	const bool guardInput = input->PushAction(CG2::Engine::PlayerAction::Guard);
	// ガードは防御形態であるバトロイド専用。設定ファイル側で値が変わっても
	// ガウォーク中にガード状態へ入らないよう、形態も明示的に確認する。
	isGuarding_ = guardInput && currentMode_ == PlayerMode::Battroid && p.canGuard && !IsSpecialAttackActive();
	isBattroidWalking_ = currentMode_ == PlayerMode::Battroid && moveForward;
	if (!isBattroidWalking_) {
		battroidWalkTime_ = 0.0f;
	}

	const CG2::Engine::StickState leftStick = input->GetControllerLeftStick();
	const CG2::Engine::StickState rightStick = input->GetControllerRightStick();

	float pitch = 0.0f;
	float yaw = 0.0f;
	float roll = 0.0f;
	float cameraPitchDelta = 0.0f;
	const bool usesDetachedCameraPitch = currentMode_ != PlayerMode::Fighter;

	// 回避はファイター形態専用。TriggerKeyなので1入力につき1回だけ回転する。
	if (currentMode_ == PlayerMode::Fighter && !isTransformAutoFlight && dodgeCooldownTimer_ <= 0 && dodgeTimer_ <= 0) {
		constexpr int kDodgeBoostCost = BoostState::kMaximumHeat / 2;
		if (input->TriggerAction(CG2::Engine::PlayerAction::DodgeLeft) && boostState_.TryConsume(kDodgeBoostCost)) {
			dodgeTimer_ = Player::kDodgeDurationFrames;
			dodgeDirection_ = -1.0f;
			dodgeMissileLaunchPending_ = true;
		} else if (input->TriggerAction(CG2::Engine::PlayerAction::DodgeRight) && boostState_.TryConsume(kDodgeBoostCost)) {
			dodgeTimer_ = Player::kDodgeDurationFrames;
			dodgeDirection_ = 1.0f;
			dodgeMissileLaunchPending_ = true;
		}
	}

	// 右スティック：カメラ操作・視点移動（全形態共通で視点・旋回操作）
	if (!rotationLocked) {
		if (std::abs(rightStick.x) > 0.0001f) {
			yaw += rightStick.x * yawSpeed * 1.5f;
		}
		if (std::abs(rightStick.y) > 0.0001f) {
			if (usesDetachedCameraPitch) {
				cameraPitchDelta -= rightStick.y * pitchSpeed * 1.5f;
			} else {
				pitch -= rightStick.y * pitchSpeed * 0.75f;
			}
		}
	}

	// 姿勢制御（共通）
	if (!rotationLocked && input->PushAction(CG2::Engine::PlayerAction::PitchUp)) {
		if (usesDetachedCameraPitch) {
			cameraPitchDelta -= pitchSpeed;
		} else {
			pitch -= pitchSpeed;
		}
	}
	if (!rotationLocked && input->PushAction(CG2::Engine::PlayerAction::PitchDown)) {
		if (usesDetachedCameraPitch) {
			cameraPitchDelta += pitchSpeed;
		} else {
			pitch += pitchSpeed;
		}
	}
	if (!rotationLocked && input->PushAction(CG2::Engine::PlayerAction::TurnRight)) yaw += yawSpeed;
	if (!rotationLocked && input->PushAction(CG2::Engine::PlayerAction::TurnLeft)) yaw -= yawSpeed;
	// ファイターの A / D は押下時の回避専用。長押しを継続旋回へ流用すると、
	// 回避終了後も機首と前進推力が曲がり続けるため、旋回は視点入力に任せる。
	if (!usesDetachedCameraPitch) {
		if (!rotationLocked && input->PushAction(CG2::Engine::PlayerAction::RollRight)) roll -= rollSpeed;
		if (!rotationLocked && input->PushAction(CG2::Engine::PlayerAction::RollLeft)) roll += rollSpeed;
	}

	// 左スティック（ファイター時）：ピッチ（Y軸）およびロール（X軸）
	if (!rotationLocked && currentMode_ == PlayerMode::Fighter) {
		if (std::abs(leftStick.y) > 0.0001f) {
			pitch -= leftStick.y * pitchSpeed;
		}
		if (std::abs(leftStick.x) > 0.0001f) {
			roll -= leftStick.x * rollSpeed;
		}
	}

	// 仮想スティックはカーソルの中心からの距離で旋回を継続する。
	// 直接照準はマウスの移動量だけ旋回し、マウスを止めれば直進する。
	if (!rotationLocked && currentMode_ == PlayerMode::Fighter &&
		fighterMouseMode_ == FighterMouseMode::VirtualStick) {
		float axisX = 0.0f;
		float axisY = 0.0f;
		if (input->GetCenteredAimCursorAxes(axisX, axisY)) {
			const float magnitude = std::sqrt(axisX * axisX + axisY * axisY);
			if (magnitude > fighterVirtualStickDeadzone_) {
				const float strength = ((std::min)(magnitude, 1.0f) - fighterVirtualStickDeadzone_) /
					(1.0f - fighterVirtualStickDeadzone_);
				const float scale = strength * fighterVirtualStickTurnMultiplier_ / magnitude;
				yaw += axisX * scale * yawSpeed;
				pitch += axisY * scale * pitchSpeed;
			}
		}
	} else {
		const long mouseDX = input->GetMouseDeltaX();
		const long mouseDY = input->GetMouseDeltaY();
		const float mouseSensitivity = GameSettings::GetInstance().GetMouseSensitivity();
		// Directモードでは1pxのノイズでバンク目標が左右に跳ねないようにする。
		if (!rotationLocked && mouseDX != 0 &&
			(currentMode_ != PlayerMode::Fighter || fighterMouseMode_ != FighterMouseMode::Direct ||
				std::abs(mouseDX) > 1)) {
			yaw += mouseDX * mouseSensitivity;
		}
		if (!rotationLocked && mouseDY != 0) {
			if (usesDetachedCameraPitch) {
				cameraPitchDelta += mouseDY * mouseSensitivity;
			} else {
				pitch += mouseDY * mouseSensitivity;
			}
		}
	}
	if (usesDetachedCameraPitch && std::abs(cameraPitchDelta) > 0.0001f) {
		cameraPitch_ = std::clamp(cameraPitch_ + cameraPitchDelta, -1.2f, 1.2f);
	}

	Vector3 localMove = { 0.0f, 0.0f, 0.0f };

	if (currentMode_ == PlayerMode::Fighter) {
		// ファイター形態：常に前進。W / RT で加速
		localMove.z += 0.5f; // 基本前進推力
		if (moveForward) localMove.z += 1.0f; // 加速 (W / RT)

	} else if (currentMode_ == PlayerMode::Gerwalk) {
		// ガウォーク形態：ホバリング移動
		// 左スティックで前後左右へのストレイフ移動
		if (std::abs(leftStick.x) > 0.0001f) localMove.x += leftStick.x;
		if (std::abs(leftStick.y) > 0.0001f) localMove.z += leftStick.y;
		if (moveForward) localMove.z += 1.0f; // W / RT: 前進
		if (input->PushAction(CG2::Engine::PlayerAction::DodgeLeft)) localMove.x -= 1.0f;
		if (input->PushAction(CG2::Engine::PlayerAction::DodgeRight)) localMove.x += 1.0f;
		if (moveUp) localMove.y += 1.0f;       // A: 上昇
		if (moveDown) localMove.y -= 1.0f;     // L3: 下降

	} else if (currentMode_ == PlayerMode::Battroid) {
		// バトロイド形態：移動
		if (std::abs(leftStick.x) > 0.0001f) localMove.x += leftStick.x;
		if (std::abs(leftStick.y) > 0.0001f) localMove.z += leftStick.y;
		if (moveForward) localMove.z += 1.0f; // W / RT
		if (input->PushAction(CG2::Engine::PlayerAction::DodgeLeft)) localMove.x -= 1.0f;
		if (input->PushAction(CG2::Engine::PlayerAction::DodgeRight)) localMove.x += 1.0f;
		if (moveUp) localMove.y += 1.0f;       // A: 上昇
		if (moveDown) localMove.y -= 1.0f;     // L3: 下降
	}

	if (usesDetachedCameraPitch) {
		Quaternion qYaw = CG2::Engine::MyMath::MakeAxisAngle({ 0.0f, 1.0f, 0.0f }, yaw);
		quaternion_ = CG2::Engine::MyMath::Multiply(quaternion_, qYaw);
		quaternion_ = MakeYawQuaternionFromForward(CG2::Engine::MyMath::RotateVector({ 0.0f, 0.0f, 1.0f }, quaternion_));
	} else {
		// 横入力でまず機体を傾け、傾いた翼の揚力で機首を引くバンクターン。
		// マウスの細かい照準には少量の直接ヨーを残す。
		constexpr float kMaxBank = 1.05f; // 約60度
		float steering = rotationLocked ? 0.0f : std::clamp(
			yaw / (std::max)(yawSpeed, 0.001f) - roll / (std::max)(rollSpeed, 0.001f), -1.0f, 1.0f);
		if (std::abs(steering) < 0.05f) steering = 0.0f;
		if (rotationLocked) {
			smoothedFighterTurnInput_ = 0.0f;
			fighterBankAngle_ = 0.0f;
		} else {
			// マウスの差分は断続的なので、入力と機体姿勢を別々に平滑化する。
			// 戻りを遅くして、1フレームだけ入力が途切れても翼が揺れないようにする。
			const float inputBlend = steering != 0.0f ? 0.24f : 0.10f;
			smoothedFighterTurnInput_ += (steering - smoothedFighterTurnInput_) * inputBlend;
			if (steering == 0.0f && std::abs(smoothedFighterTurnInput_) < 0.001f) {
				smoothedFighterTurnInput_ = 0.0f;
			}
			const float targetBank = -smoothedFighterTurnInput_ * kMaxBank;
			const float bankBlend = targetBank * fighterBankAngle_ < 0.0f ||
				std::abs(targetBank) > std::abs(fighterBankAngle_) ? 0.14f : 0.09f;
			fighterBankAngle_ += (targetBank - fighterBankAngle_) * bankBlend;
			if (targetBank == 0.0f && std::abs(fighterBankAngle_) < 0.001f) fighterBankAngle_ = 0.0f;
		}

		const Vector3 currentForward = NormalizeOrZero(GetForwardVector());
		const float currentHorizontalLenSq = currentForward.x * currentForward.x + currentForward.z * currentForward.z;
		float currentYaw = 0.0f;
		if (currentHorizontalLenSq > 0.0001f) {
			currentYaw = std::atan2(currentForward.x, currentForward.z);
		} else if (LengthSq({ lastCameraDirection_.x, 0.0f, lastCameraDirection_.z }) > 0.0001f) {
			currentYaw = std::atan2(lastCameraDirection_.x, lastCameraDirection_.z);
		}
		const float currentPitch = std::clamp(
			-std::asin(std::clamp(currentForward.y, -1.0f, 1.0f)),
			-kMaxFighterPitch, kMaxFighterPitch);

		// ピッチ角を ±78度 に厳密クランプし、大きな入力でも真上・真下を飛び越えて反転しないようにする。
		const float nextPitch = std::clamp(currentPitch + pitch, -kMaxFighterPitch, kMaxFighterPitch);
		// バンク角に応じた水平旋回量。高ピッチ角でも極越えや角速度発散が起きないよう直接ヨーへ加算する。
		const float bankTurnYaw = -std::sin(fighterBankAngle_) * (yawSpeed * 1.6f * std::abs(std::sin(fighterBankAngle_)));
		const float nextYaw = currentYaw + bankTurnYaw + yaw * 0.25f;

		const Quaternion direction = MakeYawPitchQuaternion(nextYaw, nextPitch);
		const Quaternion bank = CG2::Engine::MyMath::MakeAxisAngle({ 0.0f, 0.0f, 1.0f }, fighterBankAngle_);
		quaternion_ = CG2::Engine::MyMath::Normalize(CG2::Engine::MyMath::Multiply(direction, bank));
	}

	// ======== 自動水平復元処理 ========
	bool isInputRotation = (std::abs(pitch) > 0.0001f || std::abs(yaw) > 0.0001f ||
		std::abs(roll) > 0.0001f || std::abs(fighterBankAngle_) > 0.0001f);
	if (currentMode_ == PlayerMode::Fighter && !isInputRotation && !rotationLocked) {
		Vector3 fwd = GetForwardVector();
		fwd.y = 0.0f; // Y成分を0にして水平にする
		if (LengthSq(fwd) > 0.0001f) {
			fwd = NormalizeOrZero(fwd);
			Vector3 defaultFwd = { 0.0f, 0.0f, 1.0f };
			float dot = CG2::Engine::MyMath::Dot(defaultFwd, fwd);
			dot = std::clamp(dot, -1.0f, 1.0f);

			Quaternion targetQ;
			if (dot > 0.999f) {
				targetQ = { 0.0f, 0.0f, 0.0f, 1.0f };
			} else if (dot < -0.999f) {
				targetQ = CG2::Engine::MyMath::MakeAxisAngle({ 0.0f, 1.0f, 0.0f }, 3.14159265f);
			} else {
				Vector3 axis = CG2::Engine::MyMath::Cross(defaultFwd, fwd);
				if (LengthSq(axis) > 0.000001f) {
					axis = NormalizeOrZero(axis);
					targetQ = CG2::Engine::MyMath::MakeAxisAngle(axis, std::acos(dot));
				} else {
					targetQ = quaternion_; // 念のため
				}
			}
			// 現在の姿勢から水平な姿勢へ補間（1フレームで2%近づく）
			quaternion_ = CG2::Engine::MyMath::Slerp(quaternion_, targetQ, 0.02f);
			quaternion_ = CG2::Engine::MyMath::Normalize(quaternion_);
		}
	}
	// ==================================

	if (transformChargeFramesRemaining_ > 0 || transformBoostFramesRemaining_ > 0) {
		// 速度は下の変形タイムラインで決定する。通常推力を二重に加算しない。
	} else if (LengthSq(localMove) > 0.0001f) {
		localMove = NormalizeOrZero(localMove);
		Vector3 worldMove = CG2::Engine::MyMath::RotateVector(localMove, quaternion_);

		float currentMaxSpeed = p.maxMoveSpeed;
		float currentAccel = p.moveAcceleration;

		if (currentMode_ == PlayerMode::Fighter) {
			bool mForward = IsBoosting();

			if (mForward) {
				currentMaxSpeed *= 3.0f;
				currentAccel *= 5.0f;
			} else {
				currentMaxSpeed *= 0.8f;
			}
		}

		float finalAccel = isSongActive_ ? currentAccel * 1.5f : currentAccel;
		float finalMaxSpeed = isSongActive_ ? currentMaxSpeed * 1.5f : currentMaxSpeed;

		velocity_ = Add(velocity_, Scale(worldMove, finalAccel));

		if (LengthSq(velocity_) > finalMaxSpeed * finalMaxSpeed) {
			velocity_ = Scale(velocity_, 0.95f);
			if (LengthSq(velocity_) < finalMaxSpeed * finalMaxSpeed) {
				velocity_ = ClampLength(velocity_, finalMaxSpeed);
			}
		} else {
			velocity_ = ClampLength(velocity_, finalMaxSpeed);
		}
	} else {
		velocity_ = Scale(velocity_, p.moveDamping);
		if (LengthSq(velocity_) <= 0.00001f) {
			velocity_ = { 0.0f, 0.0f, 0.0f };
		}
	}
	if (currentMode_ == PlayerMode::Battroid && !moveUp) {
		velocity_.y = (std::max)(velocity_.y - kBattroidGravity, -kBattroidMaxFallSpeed);
	}
	if (transformBrakeFramesRemaining_ > 0) {
		const float durationFrames = (std::max)(1.0f, transformPhysicsParams_.fgBrakeDuration * 60.0f);
		const float frameDamping = std::pow(transformPhysicsParams_.fgBrakeDamping, 1.0f / durationFrames);
		velocity_ = Scale(velocity_, frameDamping);
	}

	// 通常移動の速度上限処理の後に適用し、バーストが即座に打ち消されるのを防ぐ。
	if (transformChargeFramesRemaining_ > 0) {
		const Quaternion launchRotation = MakeNoRollLookQuaternion(transformLaunchDirection_);
		quaternion_ = CG2::Engine::MyMath::Normalize(CG2::Engine::MyMath::Slerp(quaternion_, launchRotation, 1.0f - std::exp(-18.0f / 60.0f)));
		const Vector3 chargeVelocity = Scale(transformLaunchDirection_, transformLaunchCruiseSpeed_ * 0.6f);
		velocity_ = Add(Scale(velocity_, 1.0f - 8.0f / 60.0f), Scale(chargeVelocity, 8.0f / 60.0f));
	} else if (transformBoostFramesRemaining_ > 0) {
		const float burstFrames = (std::max)(1.0f, std::ceil(transformPhysicsParams_.gfBoostDuration * 60.0f));
		const float t = std::clamp(1.0f - static_cast<float>(transformBoostFramesRemaining_ - 1) / burstFrames, 0.0f, 1.0f);
		const float speedMultiplier = transformPhysicsParams_.gfInitialSpeedMul + (1.0f - transformPhysicsParams_.gfInitialSpeedMul) * t * t;
		velocity_ = Scale(transformLaunchDirection_, transformLaunchCruiseSpeed_ * speedMultiplier);
		quaternion_ = MakeNoRollLookQuaternion(transformLaunchDirection_);
	}

	position_ = Add(position_, velocity_);
	if (dodgeTimer_ > 0) {
		const Vector3 dodgeRight = CG2::Engine::MyMath::RotateVector({ 1.0f, 0.0f, 0.0f }, quaternion_);
		// 16フレームへ短縮しても、従来とほぼ同じ距離を一気に抜けられるようにする。
		position_ = Add(position_, Scale(dodgeRight, dodgeDirection_ * 0.56f));
	}

	// 近接攻撃（Vキー）
	if (p.canMelee && !isMeleeAttacking_ && input->TriggerAction(CG2::Engine::PlayerAction::Melee)) {
		isMeleeAttacking_ = true;
		meleeTimer_ = 30; // 30フレーム持続
		PlayActionAnimation("Melee"); // アニメーションがあれば再生
	}

	if (isMeleeAttacking_) {
		meleeTimer_--;
		if (meleeTimer_ <= 0) {
			isMeleeAttacking_ = false;
		} else {
			// 前方へダッシュする力を少し加える
			Vector3 forward = GetForwardVector();
			velocity_ = Add(velocity_, Scale(forward, 0.03f));
		}
	}

	if (isMeleeAttacking_) {
		// 近接攻撃中は他の移動入力を無視するか、弱める
		pitch = 0.0f;
		yaw = 0.0f;
		roll = 0.0f;
	} else if (dodgeTimer_ > 0) {
		dodgeTimer_--;
		if (dodgeTimer_ <= 0) {
			dodgeCooldownTimer_ = Player::kDodgeCooldownFrames;
		}
	} else if (dodgeCooldownTimer_ > 0) {
		--dodgeCooldownTimer_;
	}
	if (transformBrakeFramesRemaining_ > 0) --transformBrakeFramesRemaining_;
	if (transformTurnBoostFramesRemaining_ > 0) --transformTurnBoostFramesRemaining_;
	if (homingCutFramesRemaining_ > 0) --homingCutFramesRemaining_;
	if (transformChargeFramesRemaining_ > 0) {
		if (--transformChargeFramesRemaining_ == 0) {
			transformBoostFramesRemaining_ = (std::max)(1, static_cast<int>(std::ceil(transformPhysicsParams_.gfBoostDuration * 60.0f)));
			homingCutFramesRemaining_ = static_cast<int>(std::ceil(transformPhysicsParams_.gfHomingCutTime * 60.0f));
		}
	} else if (transformBoostFramesRemaining_ > 0) {
		--transformBoostFramesRemaining_;
	}
	if (transformCameraFramesRemaining_ > 0) --transformCameraFramesRemaining_;
	if (transformBrakeCameraFramesRemaining_ > 0) --transformBrakeCameraFramesRemaining_;
	if (transformCooldownFramesRemaining_ > 0) --transformCooldownFramesRemaining_;
}

void Player::UpdateLockOnRotation(const Vector3& targetPos) {
	Vector3 toTarget = {
		targetPos.x - position_.x,
		targetPos.y - position_.y,
		targetPos.z - position_.z,
	};
	if (LengthSq(toTarget) < 0.0001f) return;

	const Vector3 targetForward = NormalizeOrZero(toTarget);
	if (currentMode_ == PlayerMode::Fighter) {
		const Vector3 currentForward = GetForwardVector();
		const float fallbackYaw = LengthSq({ currentForward.x, 0.0f, currentForward.z }) > 0.0001f
			? std::atan2(currentForward.x, currentForward.z)
			: 0.0f;
		// カメラと同じ方向へ即時固定し、機体の正面側へカメラが回り込むのを防ぐ。
		quaternion_ = MakeNoRollLookQuaternion(targetForward, fallbackYaw);
	} else {
		// 分離ピッチを使う形態では、機体は水平旋回、上下方向はカメラピッチに保持する。
		quaternion_ = MakeYawQuaternionFromForward(targetForward);
		cameraPitch_ = CameraPitchFromForward(targetForward);
	}

	if (object_) {
		object_->SetQuaternionRotate(quaternion_);
		object_->Update();
	}
}

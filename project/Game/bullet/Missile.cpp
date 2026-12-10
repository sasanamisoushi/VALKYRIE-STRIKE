#include "Missile.h"
#include "MissileDirectionLimit.h"
#include "3D/Object3dCommon.h"
#include "Game/enemy/Enemy.h"
#include "3D/ModelManager.h"
#include "engine/Particle/ParticleManager.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace {
	constexpr bool kEnableMissileTrails = true;
	constexpr int kHomingForwardLaunchFrames = 10; // 30から10に短縮して、すぐ誘導開始する
	constexpr float kTargetPassedDistance = 32.0f;
	constexpr float kTargetBehindDotThreshold = -0.15f;
	constexpr int kMissedTargetRemainingFrames = 30;
	constexpr const char* kBeamCoreModel = "PlayerMachineGunBeamCore";
	constexpr const char* kBeamSheathModel = "PlayerMachineGunBeamSheath";
	constexpr const char* kBeamGlowModel = "PlayerMachineGunBeamGlow";
	constexpr const char* kHomingMissileModel = "MIsilu.obj";

	void PrepareBeamModel(const char* name, const Vector4& color) {
		CG2::Engine::ModelManager* models = CG2::Engine::ModelManager::GetInstance();
		if (models->FindModel(name)) return;
		// 専用の滑らかなメッシュを伸長する。共有Sphereの材質を変更しない。
		models->CreateSphereModel(name, 12);
		if (CG2::Engine::Model* model = models->FindModel(name)) {
			model->SetTextureFilePath("resources/white1x1.png");
			model->SetEnableLighting(false);
			model->SetColor(color);
			model->SetAlphaReference(0.0f);
		}
	}

	float LengthSq(const Vector3 &value) {
		return value.x * value.x + value.y * value.y + value.z * value.z;
	}

	float Length(const Vector3 &value) {
		return std::sqrt(LengthSq(value));
	}

	Vector3 Add(const Vector3 &a, const Vector3 &b) {
		return { a.x + b.x, a.y + b.y, a.z + b.z };
	}

	Vector3 Subtract(const Vector3 &a, const Vector3 &b) {
		return { a.x - b.x, a.y - b.y, a.z - b.z };
	}

	Vector3 Scale(const Vector3 &value, float scalar) {
		return { value.x * scalar, value.y * scalar, value.z * scalar };
	}

	Vector3 NormalizeOr(const Vector3 &value, const Vector3 &fallback) {
		const float length = Length(value);
		if (length <= 0.0001f) {
			return fallback;
		}
		return Scale(value, 1.0f / length);
	}

	Vector3 BlendDirection(const Vector3 &from, const Vector3 &to, float blend) {
		return NormalizeOr(Add(Scale(from, 1.0f - blend), Scale(to, blend)), to);
	}

	bool HasPassedTarget(const Vector3& currentDirection, const Vector3& desiredDirection, float distanceToTarget) {
		// 十分に接近した後、目標が弾の後方へ回ったら回避成功として追尾を終了する。
		// 敵は横移動で回避できる一方、弾が反転して周回し続けることはない。
		return distanceToTarget < kTargetPassedDistance &&
			CG2::Engine::MyMath::Dot(currentDirection, desiredDirection) < kTargetBehindDotThreshold;
	}

}

void Missile::Initialize(const Vector3 &position, const Vector3 &velocity, MissileType type, const MissileTuning &tuning,
    CG2::Engine::ParticleManager* pManager, const Enemy* target, const Vector3* targetPoint) {
	type_ = type;
	tuning_ = tuning;
	particleManager_ = pManager;
	target_ = target;
	dodgedTarget_ = nullptr;
	hasTargetPoint_ = targetPoint != nullptr;
	if (targetPoint) {
		targetPoint_ = *targetPoint;
	}

	object_ = std::make_unique<CG2::Engine::Object3d>();
	object_->Initialize(CG2::Engine::Object3dCommon::GetInstance());
	beamSheath_.reset();
	beamGlow_.reset();
	if (type_ == MissileType::Normal) {
		PrepareBeamModel(kBeamCoreModel, { 0.92f, 1.0f, 1.0f, 1.0f });
		PrepareBeamModel(kBeamSheathModel, { 0.12f, 1.0f, 0.72f, 0.42f });
		PrepareBeamModel(kBeamGlowModel, { 0.05f, 0.70f, 0.85f, 0.14f });
		object_->SetModel(kBeamCoreModel);
		beamSheath_ = std::make_unique<CG2::Engine::Object3d>();
		beamSheath_->Initialize(CG2::Engine::Object3dCommon::GetInstance());
		beamSheath_->SetModel(kBeamSheathModel);
		beamGlow_ = std::make_unique<CG2::Engine::Object3d>();
		beamGlow_->Initialize(CG2::Engine::Object3dCommon::GetInstance());
		beamGlow_->SetModel(kBeamGlowModel);
	} else {
		// ホーミング弾は専用のミサイルモデルを使う。読み込みはシーン初期化時に行う。
		object_->SetModel(kHomingMissileModel);
	}

	const float visualScale = (std::max)(0.01f, tuning_.scale);
	object_->SetScale({ visualScale, visualScale, visualScale });
	collisionRadius_ = (std::max)(0.01f, tuning_.collisionRadius);

	position_ = position;
	velocity_ = velocity;
	travelledDistance_ = 0.0f;
	hasSeenTargetAhead_ = true;

	if (type_ == MissileType::MissileWithTrail) {
		Vector3 forward = NormalizeOr(velocity_, { 0.0f, 0.0f, 1.0f });
		if (target_ && !target_->IsDead() && !tuning_.launchForwardBeforeHoming) {
            const Vector3 targetPosition = hasTargetPoint_ ? targetPoint_ : target_->GetAimPosition();
			Vector3 toTarget = Subtract(targetPosition, position_);
			forward = NormalizeOr(toTarget, forward);
			const float speed = Length(velocity_);
			velocity_ = Scale(forward, speed > 0.001f ? speed : (std::max)(0.01f, tuning_.speed));
		}
		if (target_ && !target_->IsDead() && tuning_.launchForwardBeforeHoming) {
			const Vector3 targetPosition = hasTargetPoint_ ? targetPoint_ : target_->GetAimPosition();
			hasSeenTargetAhead_ = CG2::Engine::MyMath::Dot(forward, NormalizeOr(Subtract(targetPosition, position_), forward)) > 0.2f;
		}
		Vector3 right = NormalizeOr(CG2::Engine::MyMath::Cross(forward, { 0.0f, 1.0f, 0.0f }), { 1.0f, 0.0f, 0.0f });
		Vector3 up = NormalizeOr(CG2::Engine::MyMath::Cross(right, forward), { 0.0f, 1.0f, 0.0f });
		float spreadX = ((float)(rand() % 100) / 100.0f - 0.5f) * 2.0f;
		float spreadY = ((float)(rand() % 100) / 100.0f - 0.5f) * 2.0f;
		velocity_ = Add(velocity_, Scale(right, spreadX * 0.2f));
		velocity_ = Add(velocity_, Scale(up, spreadY * 0.2f));
	}

	lifeTimer_ = (std::max)(1, tuning_.lifeTime);
	elapsedFrames_ = 0;
	isDead_ = false;

	phaseOffset_ = (float)(rand() % 360) * 0.0174532925f;
	waveSign_ = (rand() % 2 == 0) ? 1.0f : -1.0f;
	spiralSpeed_ = 0.12f + (float)(rand() % 8) * 0.01f;

	UpdateModel();
}

void Missile::Update(CG2::Engine::Camera *camera) {
	if (isDead_) return;

	// 回避中に狙われていた誘導弾は追尾を失い、その敵を再捕捉しない。
	if (type_ == MissileType::MissileWithTrail && target_ && target_->IsDodging()) {
		dodgedTarget_ = target_;
		target_ = nullptr;
		hasTargetPoint_ = false;
		lifeTimer_ = (std::min)(lifeTimer_, kMissedTargetRemainingFrames);
	}

	if (type_ == MissileType::Normal && target_) {
		if (target_->IsDead()) {
			target_ = nullptr;
		} else {
            Vector3 targetPos = hasTargetPoint_ ? targetPoint_ : target_->GetAimPosition();
			if (!hasTargetPoint_ && !target_->IsBoss()) targetPos.y += target_->GetCollisionRadius() * 0.3f;
			const Vector3 toTarget = Subtract(targetPos, position_);
			const float distanceToTarget = Length(toTarget);
			Vector3 desiredDirection = NormalizeOr(toTarget, NormalizeOr(velocity_, { 0.0f, 0.0f, 1.0f }));
			const Vector3 currentDirection = NormalizeOr(velocity_, desiredDirection);
			if (tuning_.minimumDirectionY > -1.0f) {
				desiredDirection = MissileDirectionLimit::ClampDownward(
					desiredDirection, currentDirection, tuning_.minimumDirectionY);
			}

			if (HasPassedTarget(currentDirection, desiredDirection, distanceToTarget)) {
				target_ = nullptr;
				hasTargetPoint_ = false;
				lifeTimer_ = (std::min)(lifeTimer_, kMissedTargetRemainingFrames);
			} else {
				// 通常弾は直進らしさを残しつつ、接近時だけ曲がりを少し強めて
				// ロックオン中の移動目標を取り逃がさないようにする。
				float homingStrength = std::clamp(tuning_.homingStrength, 0.0f, 1.0f);
				if (distanceToTarget < 25.0f) {
					homingStrength = (std::max)(homingStrength, 0.55f);
				}
				Vector3 homingDirection = BlendDirection(currentDirection, desiredDirection, homingStrength);
				if (tuning_.minimumDirectionY > -1.0f) {
					homingDirection = MissileDirectionLimit::ClampDownward(
						homingDirection, currentDirection, tuning_.minimumDirectionY);
				}
				const float speed = (std::max)(0.01f, Length(velocity_));
				velocity_ = Scale(homingDirection, speed);
			}
		}
	}

	if (type_ == MissileType::MissileWithTrail && elapsedFrames_ >= kHomingForwardLaunchFrames) {
		Vector3 targetPos = position_;
		bool hasTarget = false;

		if (target_) {
			if (target_->IsDead()) {
				target_ = nullptr;
			} else {
                targetPos = hasTargetPoint_ ? targetPoint_ : target_->GetAimPosition();
				hasTarget = true;
			}
		}

		if (hasTarget) {
			Vector3 toTarget = Subtract(targetPos, position_);
			float distToTarget = Length(toTarget);
			Vector3 desiredDirection = NormalizeOr(toTarget, { 0.0f, 0.0f, 1.0f });
			Vector3 currentDirection = NormalizeOr(velocity_, desiredDirection);

			if (CG2::Engine::MyMath::Dot(currentDirection, desiredDirection) > 0.2f) {
				hasSeenTargetAhead_ = true;
			}
			if (hasSeenTargetAhead_ && HasPassedTarget(currentDirection, desiredDirection, distToTarget)) {
				target_ = nullptr;
				hasTargetPoint_ = false;
				lifeTimer_ = (std::min)(lifeTimer_, kMissedTargetRemainingFrames);
			} else {
				float actualHomingStrength = tuning_.homingStrength;
				if (distToTarget < 30.0f) {
					actualHomingStrength = (std::max)(actualHomingStrength, 1.0f - (distToTarget / 30.0f));
				}
				if (tuning_.launchForwardBeforeHoming && !hasSeenTargetAhead_) {
					// 背後の対象へは、前方射出後に旋回できるだけの誘導力を確保する。
					actualHomingStrength = (std::max)(actualHomingStrength, 0.75f);
				}

				Vector3 homingDirection = BlendDirection(currentDirection, desiredDirection, std::clamp(actualHomingStrength, 0.0f, 1.0f));

				Vector3 rightVec = NormalizeOr(CG2::Engine::MyMath::Cross(homingDirection, { 0.0f, 1.0f, 0.0f }), { 1.0f, 0.0f, 0.0f });
				if (LengthSq(rightVec) < 0.001f) {
					rightVec = { 1.0f, 0.0f, 0.0f };
				}
				Vector3 upVec = NormalizeOr(CG2::Engine::MyMath::Cross(rightVec, homingDirection), { 0.0f, 1.0f, 0.0f });

				float time = (float)(tuning_.lifeTime - lifeTimer_);
				float theta = time * spiralSpeed_ + phaseOffset_;

				float fade = std::clamp(distToTarget / 40.0f, 0.0f, 1.0f);
				if (lifeTimer_ < 60) {
					fade *= (lifeTimer_ / 60.0f);
				}

				// 振幅が強すぎるとうねりが蓄積して一定の場所をループしてしまうため弱める
				float amplitude = 0.2f * fade;
				Vector3 wave = Add(Scale(rightVec, std::cos(theta) * amplitude), Scale(upVec, std::sin(theta) * waveSign_ * amplitude));

				// 前進ベクトルを強めに合成して軌道の破綻を防ぐ
				Vector3 finalDirection = NormalizeOr(Add(Scale(homingDirection, 2.0f), wave), homingDirection);
				float homingSpeed = (std::max)(0.01f, tuning_.speed * 1.5f);
				velocity_ = Scale(finalDirection, homingSpeed);
			}
		} else {
			Vector3 currentDirection = NormalizeOr(velocity_, { 0.0f, 0.0f, 1.0f });
			Vector3 rightVec = NormalizeOr(CG2::Engine::MyMath::Cross(currentDirection, { 0.0f, 1.0f, 0.0f }), { 1.0f, 0.0f, 0.0f });
			if (LengthSq(rightVec) < 0.001f) rightVec = { 1.0f, 0.0f, 0.0f };
			Vector3 upVec = NormalizeOr(CG2::Engine::MyMath::Cross(rightVec, currentDirection), { 0.0f, 1.0f, 0.0f });

			float time = (float)(tuning_.lifeTime - lifeTimer_);
			float theta = time * spiralSpeed_ + phaseOffset_;
			
			float amplitude = 0.1f;
			Vector3 wave = Add(Scale(rightVec, std::cos(theta) * amplitude), Scale(upVec, std::sin(theta) * waveSign_ * amplitude));
			
			Vector3 finalDirection = NormalizeOr(Add(Scale(currentDirection, 2.0f), wave), currentDirection);
			velocity_ = Scale(finalDirection, (std::max)(0.01f, tuning_.speed * 1.5f));
		}
	}
	travelledDistance_ += Length(velocity_);
	position_.x += velocity_.x;
	position_.y += velocity_.y;
	position_.z += velocity_.z;
	elapsedFrames_++;

	lifeTimer_--;
	if (lifeTimer_ <= 0) {
		isDead_ = true;
	}

	UpdateModel(camera);

	// トレイルの代わりに煙パーティクルを放出する
	if (kEnableMissileTrails && type_ == MissileType::MissileWithTrail && particleManager_) {
		// 煙っぽく見せるため、初めは少しオレンジで、すぐにグレーになるようなパーティクルなどを想定。
		// 加算ブレンドの影響を抑えるため、色は暗めのグレーにし、サイズを大きくして放出数を増やします。
		particleManager_->Emit(
			"smoke",            // ParticleGroup の名前
			position_,          // 発生座標
			3,                  // count (1から3に増やして煙を濃くする)
			{ 0.2f, 0.2f, 0.2f, 0.5f }, // 色（暗いグレーにしてキラキラ感を抑える）
			0.01f,              // speed (その場に留まらせるため遅く)
			0.02f,              // speedVariance
			1.2f,               // scale (初期サイズを大きくしてモクモク感を出す)
			0.3f,               // scaleVariance
			0.4f,               // lifeTimeMin
			0.7f,               // lifeTimeMax
			0.2f                // posVariance
		);
	}
}

void Missile::UpdateModel(CG2::Engine::Camera *camera) {
	if (type_ == MissileType::Normal && object_) {
		const Vector3 forward = NormalizeOr(velocity_, { 0.0f, 0.0f, 1.0f });
		const Quaternion yaw = CG2::Engine::MyMath::MakeAxisAngle({ 0.0f, 1.0f, 0.0f }, std::atan2(forward.x, forward.z));
		const Quaternion pitch = CG2::Engine::MyMath::MakeAxisAngle({ 1.0f, 0.0f, 0.0f }, -std::asin(std::clamp(forward.y, -1.0f, 1.0f)));
		const Quaternion rotation = CG2::Engine::MyMath::Normalize(CG2::Engine::MyMath::Multiply(yaw, pitch));
		const float radius = std::clamp(tuning_.scale * 0.18f, 0.015f, 0.15f);
		const float fullLength = std::clamp(tuning_.scale * 8.0f, 0.4f, 6.0f);
		// 弾の先端=当たり判定中心。発射直後に後端が銃口より手前へ伸びないよう制限する。
		const float halfLength = (std::min)(fullLength, travelledDistance_ + radius * 2.0f) * 0.5f;
		const Vector3 center = Add(position_, Scale(forward, -halfLength));
		const auto updateLayer = [&](CG2::Engine::Object3d* layer, float widthMultiplier) {
			if (!layer) return;
			layer->SetScale({ radius * widthMultiplier, radius * widthMultiplier, halfLength });
			layer->SetQuaternionRotate(rotation);
			layer->SetTranslate(center);
			layer->Update(camera);
		};
		updateLayer(object_.get(), 1.0f);
		updateLayer(beamSheath_.get(), 1.9f);
		updateLayer(beamGlow_.get(), 3.2f);
		return;
	}
	if (object_) {
		// OBJ は +Z を機首にしているため、飛行ベクトルへ合わせて回転させる。
		const Vector3 forward = NormalizeOr(velocity_, { 0.0f, 0.0f, 1.0f });
		const Quaternion yaw = CG2::Engine::MyMath::MakeAxisAngle({ 0.0f, 1.0f, 0.0f }, std::atan2(forward.x, forward.z));
		const Quaternion pitch = CG2::Engine::MyMath::MakeAxisAngle({ 1.0f, 0.0f, 0.0f }, -std::asin(std::clamp(forward.y, -1.0f, 1.0f)));
		object_->SetQuaternionRotate(CG2::Engine::MyMath::Normalize(CG2::Engine::MyMath::Multiply(yaw, pitch)));
		object_->SetTranslate(position_);
		object_->Update(camera);
	}
}

void Missile::Draw(CG2::Engine::Camera* camera) {
	if (isDead_) return;
	UpdateModel(camera);

	if (object_) {
		object_->Draw();
	}
}

void Missile::DrawEffects(CG2::Engine::Camera* camera) {
	if (isDead_ || type_ != MissileType::Normal) return;
	UpdateModel(camera);
	// 呼び出し元が深度テストあり・深度書込なしの加算パスを設定する。
	if (beamGlow_) beamGlow_->Draw();
	if (beamSheath_) beamSheath_->Draw();
}

void Missile::OnCollision() {
	isDead_ = true;
}

void Missile::ResolveGroundContact(float terrainY, float clearance) {
	if (isDead_) {
		return;
	}

	const float minimumY = terrainY + (std::max)(clearance, collisionRadius_ + 0.05f);
	if (position_.y < minimumY) {
		position_.y = minimumY;
	}

	// 誘導が再び地面へ向いても次フレームで潜らないよう、速度を保ったまま
	// 下降成分を小さな上昇成分へ置き換える。
	if (velocity_.y < 0.05f) {
		const float speed = (std::max)(0.01f, Length(velocity_));
		velocity_.y = 0.05f;
		velocity_ = Scale(NormalizeOr(velocity_, { 0.0f, 1.0f, 0.0f }), speed);
	}

	UpdateModel(nullptr);
}

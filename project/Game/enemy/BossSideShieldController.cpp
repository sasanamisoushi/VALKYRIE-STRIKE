#include "Boss.h"
#include "3D/ModelManager.h"
#include "3D/Object3dCommon.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace {
constexpr Vector3 kBossScale = { 1.85f, 1.55f, 1.85f };

constexpr std::array<Vector3, 2> kSideShieldPlaneCenters = {
	Vector3{ 2.5535f, 3.5352f, 0.0243f },
	Vector3{ -2.5535f, 3.5352f, 0.0243f },
};
constexpr float kSideShieldHeight = 5.1700f;
constexpr float kSideShieldChordLength = 7.3200f;
constexpr float kSideShieldArcRadius = kSideShieldChordLength / 1.41421356f;
constexpr float kSideShieldArcHalfAngle = 45.0f;
constexpr float kSideShieldAnchorOffset = 0.0800f;
constexpr float kSideShieldShellThickness = 0.18f;
constexpr float kSideShieldEnergyMembraneThickness = 0.045f;
constexpr int kSideShieldArcSubdivisions = 16;
constexpr int kSideShieldChargingFrames = 48;
constexpr int kSideShieldDeployFrames = 72;
constexpr int kSideShieldActiveFrames = 300;
constexpr int kSideShieldWarningFrames = 60;
constexpr int kSideShieldCooldownFrames = 420;
constexpr float kFixedFrameDeltaSeconds = 1.0f / 60.0f;
constexpr float kSideShieldInitialArcStartDegree = 45.0f;
constexpr float kSideShieldInitialArcEndDegree = 45.1f;
constexpr float kSideShieldShininess = 24.0f;
constexpr float kSideShieldGeneratorShininess = 112.0f;
constexpr float kSideShieldFresnelStrength = 3.2f;
constexpr float kSideShieldFresnelPower = 1.65f;
constexpr float kSideShieldEnergyIntensity = 0.72f;
constexpr float kSideShieldEnergyGridScale = 9.0f;
constexpr float kSideShieldMembraneAlphaScale = 0.16f;
constexpr float kSideShieldMinActiveProgress = 0.001f;
constexpr float kSideShieldMeshRebuildEpsilon = 0.0001f;
constexpr float kSideShieldCos45 = 0.70710678f;
constexpr float kSideShieldRightCenterAngle = 270.0f;
constexpr float kSideShieldLeftCenterAngle = 90.0f;
constexpr int kSideShieldVerticalSubdivisions = 6;
constexpr Vector4 kSideShieldBaseColor = { 0.30f, 0.78f, 1.00f, 0.0f };
constexpr Vector4 kSideShieldMembraneColor = { 0.08f, 0.26f, 0.34f, 1.0f };
constexpr Vector4 kSideShieldGeneratorBaseColor = { 0.25f, 0.48f, 0.56f, 1.0f };

struct SideShieldStateTransition {
	Boss::SideShieldState state;
	int durationFrames;
	Boss::SideShieldState nextState;
};

constexpr std::array<SideShieldStateTransition, 5> kSideShieldTransitions = {{
	{ Boss::SideShieldState::Charging, kSideShieldChargingFrames, Boss::SideShieldState::Deploying },
	{ Boss::SideShieldState::Deploying, kSideShieldDeployFrames, Boss::SideShieldState::Active },
	{ Boss::SideShieldState::Active, kSideShieldActiveFrames, Boss::SideShieldState::Warning },
	{ Boss::SideShieldState::Warning, kSideShieldWarningFrames, Boss::SideShieldState::Cooldown },
	{ Boss::SideShieldState::Cooldown, kSideShieldCooldownFrames, Boss::SideShieldState::Charging },
}};

const SideShieldStateTransition& FindSideShieldTransition(Boss::SideShieldState state) {
	for (const SideShieldStateTransition& entry : kSideShieldTransitions) {
		if (entry.state == state) {
			return entry;
		}
	}
	return kSideShieldTransitions[0];
}
constexpr char kSideShieldTexturePath[] = "resources/boss_hex_shield_blue.png";
constexpr char kSideShieldEnergyMembraneTexturePath[] = "resources/white1x1.png";
constexpr std::array<const char*, 4> kSideShieldModels = {
	"BossSideHexShieldOuterLeft", "BossSideHexShieldOuterRight",
	"BossSideHexShieldInnerLeft", "BossSideHexShieldInnerRight",
};
constexpr std::array<const char*, Boss::kSideShieldGeneratorCount> kSideShieldGeneratorModels = {
	// OBJ ローダーは X 軸を反転するため、ゲーム座標 +X 側（face 0）は OBJ の group 28。
	"Boss1/Boss1.obj#groups=28",
	"Boss1/Boss1.obj#groups=24",
};

Vector3 SubtractVector(const Vector3& a, const Vector3& b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }

Quaternion MakeEulerQuaternion(const Vector3& euler) {
	const Quaternion qx = CG2::Engine::MyMath::MakeAxisAngle({ 1.0f, 0.0f, 0.0f }, euler.x);
	const Quaternion qy = CG2::Engine::MyMath::MakeAxisAngle({ 0.0f, 1.0f, 0.0f }, euler.y);
	const Quaternion qz = CG2::Engine::MyMath::MakeAxisAngle({ 0.0f, 0.0f, 1.0f }, euler.z);
	return CG2::Engine::MyMath::Normalize(CG2::Engine::MyMath::Multiply(CG2::Engine::MyMath::Multiply(qx, qy), qz));
}

float SmoothStep01(float value) {
	value = std::clamp(value, 0.0f, 1.0f);
	return value * value * (3.0f - 2.0f * value);
}
}

void Boss::InitializeSideShields() {
	CG2::Engine::ModelManager* modelManager = CG2::Engine::ModelManager::GetInstance();
	const bool useEnergyMembrane = tuning_.sideShieldVisualStyle == 1;
	const int energyEffects = tuning_.sideShieldEnergyEffects;
	const float shellThickness = useEnergyMembrane ? kSideShieldEnergyMembraneThickness : kSideShieldShellThickness;
	const char* texturePath = useEnergyMembrane ? kSideShieldEnergyMembraneTexturePath : kSideShieldTexturePath;
	const Vector3 energyCenter = LocalPointToWorld({ 0.0f, kSideShieldPlaneCenters[0].y, kSideShieldPlaneCenters[0].z });
	for (const char* modelName : kSideShieldModels) {
		// 初期状態はほぼ閉じた円弧。Update() で左右から開く角度へ更新する。
		modelManager->CreateCylinderArcShellModel(modelName, kSideShieldArcSubdivisions,
			kSideShieldArcRadius, kSideShieldHeight, shellThickness,
			kSideShieldInitialArcStartDegree, kSideShieldInitialArcEndDegree);
		CG2::Engine::Model* model = modelManager->FindModel(modelName);
		if (!model) continue;
		model->SetTextureFilePath(texturePath);
		// 曲面の法線へ光を当て、カメラ角度によっても円弧の陰影を見せる。
		model->SetEnableLighting(true);
		model->SetDoubleSidedLighting(true);
		model->SetShininess(kSideShieldShininess);
		model->SetAlphaReference(0.0f);
		model->SetFresnelEmission(useEnergyMembrane && (energyEffects & Boss::kSideShieldEnergyEffectFresnel) ? kSideShieldFresnelStrength : 0.0f,
			useEnergyMembrane && (energyEffects & Boss::kSideShieldEnergyEffectFresnel) ? kSideShieldFresnelPower : 0.0f);
		model->SetProceduralEnergy(0.0f, useEnergyMembrane ? kSideShieldEnergyIntensity : 0.0f,
			useEnergyMembrane ? kSideShieldEnergyGridScale : 0.0f, energyEffects, tuning_.sideShieldEnergyScanStyle, energyCenter);
		model->SetColor(kSideShieldBaseColor);
	}

	for (size_t index = 0; index < sideShieldSegments_.size(); ++index) {
		sideShieldSegments_[index] = std::make_unique<CG2::Engine::Object3d>();
		sideShieldSegments_[index]->Initialize(CG2::Engine::Object3dCommon::GetInstance());
		sideShieldSegments_[index]->SetModel(kSideShieldModels[index]);
	}

	for (size_t face = 0; face < Boss::kSideShieldGeneratorCount; ++face) {
		const char* modelName = kSideShieldGeneratorModels[face];
		if (!modelManager->FindModel(modelName)) {
			modelManager->LoadModel(modelName);
		}
		sideShieldGenerators_[face] = std::make_unique<CG2::Engine::Object3d>();
		sideShieldGenerators_[face]->Initialize(CG2::Engine::Object3dCommon::GetInstance());
		sideShieldGenerators_[face]->SetModel(modelName);
		if (CG2::Engine::Model* model = sideShieldGenerators_[face]->GetModel()) {
			model->SetEnableLighting(true);
			model->SetShininess(kSideShieldGeneratorShininess);
			model->SetColor(kSideShieldGeneratorBaseColor);
		}
	}
}

void Boss::SetSideShieldManualPreview(bool enabled) {
	sideShieldManualPreview_ = enabled;
	// 停止中でも、手動表示の有効・無効をすぐに見た目へ反映する。
	UpdateSideShields();
}

void Boss::SetSideShieldPreviewDeployProgress(float progress) {
	sideShieldManualPreview_ = true;
	sideShieldManualDeployProgress_ = std::clamp(progress, 0.0f, 1.0f);
	// ステージを停止したままでも、スライダー操作で円弧メッシュを作り直す。
	UpdateSideShields();
}

void Boss::AdvanceSideShieldPreviewVisual() {
	if (!sideShieldManualPreview_ && !sideShieldOnlyPreview_) return;
	sideShieldVisualTime_ += kFixedFrameDeltaSeconds;
	const bool useEnergyMembrane = tuning_.sideShieldVisualStyle == 1;
	const Vector3 energyCenter = LocalPointToWorld({ 0.0f, kSideShieldPlaneCenters[0].y, kSideShieldPlaneCenters[0].z });
	for (const char* modelName : kSideShieldModels) {
		if (CG2::Engine::Model* model = CG2::Engine::ModelManager::GetInstance()->FindModel(modelName)) {
			model->SetProceduralEnergy(sideShieldVisualTime_, useEnergyMembrane ? kSideShieldEnergyIntensity : 0.0f,
				useEnergyMembrane ? kSideShieldEnergyGridScale : 0.0f, tuning_.sideShieldEnergyEffects, tuning_.sideShieldEnergyScanStyle, energyCenter);
		}
	}
}

bool Boss::IsSideShieldVisible() const {
	return sideShieldState_ == Boss::SideShieldState::Deploying ||
		sideShieldState_ == Boss::SideShieldState::Active ||
		sideShieldState_ == Boss::SideShieldState::Warning;
}

bool Boss::IsSideShieldProtectingFace(size_t face) const {
	// テストアリーナの手動展開は、描画だけでなく実際の命中判定も同じ展開率で
	// 検証できるようにする。通常の戦闘では従来どおり状態遷移だけを参照する。
	const bool isManualPreviewShieldActive = sideShieldManualPreview_ && sideShieldManualDeployProgress_ > 0.001f;
	return face < Boss::kSideShieldGeneratorCount && !sideShieldGeneratorDestroyed_[face] &&
		(IsSideShieldVisible() || isManualPreviewShieldActive);
}

bool Boss::IsSideShieldGeneratorVulnerable(size_t face) const {
	return face < Boss::kSideShieldGeneratorCount && !sideShieldGeneratorDestroyed_[face] &&
		(sideShieldState_ == Boss::SideShieldState::Charging || sideShieldState_ == Boss::SideShieldState::Cooldown);
}

bool Boss::ApplySideShieldGeneratorDamage(size_t face, int damage) {
	if (!IsSideShieldGeneratorVulnerable(face) || damage <= 0) return false;
	sideShieldGeneratorHP_[face] = (std::max)(0, sideShieldGeneratorHP_[face] - damage);
	sideShieldGeneratorDestroyed_[face] = sideShieldGeneratorHP_[face] == 0;
	return true;
}

bool Boss::GetActiveSideShieldImpact(
	const Vector3& hitPosition,
	float impactRadius,
	Vector3& outNormal) const {
	size_t face = 0;
	if (!TryGetSideShieldFaceAtWorldPosition(hitPosition, impactRadius, face) ||
		!IsSideShieldProtectingFace(face)) {
		return false;
	}

	const float outwardDirection = face == 0 ? 1.0f : -1.0f;
	outNormal = CG2::Engine::MyMath::RotateVector({ outwardDirection, 0.0f, 0.0f }, MakeEulerQuaternion(GetRotation()));
	return true;
}

bool Boss::TryGetSideShieldFaceAtWorldPosition(
	const Vector3& worldPosition,
	float radius,
	size_t& outFace) const {
	const Vector3 relative = SubtractVector(worldPosition, GetPosition());
	const Quaternion hull = MakeEulerQuaternion(GetRotation());
	const Quaternion inverseHull = { -hull.x, -hull.y, -hull.z, hull.w };
	const Vector3 scaledLocal = CG2::Engine::MyMath::RotateVector(relative, inverseHull);
	const Vector3 local = {
		scaledLocal.x / kBossScale.x,
		scaledLocal.y / kBossScale.y,
		scaledLocal.z / kBossScale.z,
	};
	const float localRadius = radius / (std::min)(kBossScale.x, (std::min)(kBossScale.y, kBossScale.z));
	if (tuning_.sideShieldCollisionMode == static_cast<int>(SideShieldCollisionMode::ArcShell)) {
		return TryGetSideShieldFaceAtWorldPositionArc(local, localRadius, outFace);
	}
	return TryGetSideShieldFaceAtWorldPositionBroad(local, localRadius, outFace);
}

bool Boss::TryGetSideShieldFaceAtWorldPositionBroad(
	const Vector3& local,
	float localRadius,
	size_t& outFace) const {
	for (size_t face = 0; face < Boss::kSideShieldGeneratorCount; ++face) {
		const Vector3& center = kSideShieldPlaneCenters[face];
		const float outwardDirection = face == 0 ? 1.0f : -1.0f;
		const float outwardDistance = (local.x - center.x) * outwardDirection;
		const bool withinHeight = std::abs(local.y - center.y) <= kSideShieldHeight * 0.55f + localRadius;
		const bool withinLength = std::abs(local.z - center.z) <= kSideShieldChordLength * 0.55f + localRadius;
		// 弾はシールドを通過した後に船体側の OBB で着弾位置が確定する。
		// その位置でも防御を判定できるよう、発生装置から船体表面までを側面防御領域に含める。
		const bool withinArcDepth = outwardDistance >= -2.10f - localRadius &&
			outwardDistance <= kSideShieldArcRadius * 0.42f + localRadius;
		if (withinHeight && withinLength && withinArcDepth) {
			outFace = face;
			return true;
		}
	}
	return false;
}

bool Boss::TryGetSideShieldFaceAtWorldPositionArc(
	const Vector3& local,
	float localRadius,
	size_t& outFace) const {
	constexpr float kRadiansToDegrees = 57.295779513f;
	const float arcAngle = kSideShieldArcHalfAngle * (std::max)(0.001f, sideShieldDeployProgress_);
	const float shellThickness = tuning_.sideShieldVisualStyle == 1 ?
		kSideShieldEnergyMembraneThickness : kSideShieldShellThickness;
	const float endpointInset = kSideShieldArcRadius * 0.70710678f;

	for (size_t face = 0; face < Boss::kSideShieldGeneratorCount; ++face) {
		const float outwardDirection = face == 0 ? 1.0f : -1.0f;
		Vector3 origin = kSideShieldPlaneCenters[face];
		origin.x += outwardDirection * (kSideShieldAnchorOffset - endpointInset);
		origin.y -= kSideShieldHeight * 0.5f;
		const Vector3 relative = SubtractVector(local, origin);
		const float radialDistance = std::sqrt(relative.x * relative.x + relative.z * relative.z);
		float angle = std::atan2(-relative.x, relative.z) * kRadiansToDegrees;
		if (angle < 0.0f) angle += 360.0f;
		const float centerAngle = face == 0 ? 270.0f : 90.0f;
		float delta = std::fmod(angle - centerAngle + 540.0f, 360.0f) - 180.0f;
		const bool withinAngle = std::abs(delta) <= arcAngle;
		const bool withinHeight = relative.y >= -localRadius && relative.y <= kSideShieldHeight + localRadius;
		const bool withinShell = std::abs(radialDistance - kSideShieldArcRadius) <= shellThickness * 0.5f + localRadius;
		if (withinAngle && withinHeight && withinShell) {
			outFace = face;
			return true;
		}
	}
	return false;
}

Boss::SideShieldCollisionDebugInfo Boss::GetSideShieldCollisionDebugInfo() const {
	return { GetPosition(), GetRotation(), sideShieldDeployProgress_, tuning_.sideShieldCollisionMode };
}

void Boss::AdvanceSideShieldState() {
	const bool hasGenerator = std::any_of(sideShieldGeneratorDestroyed_.begin(), sideShieldGeneratorDestroyed_.end(),
		[](bool destroyed) { return !destroyed; });
	if (!hasGenerator) {
		sideShieldState_ = Boss::SideShieldState::Cooldown;
		sideShieldStateTimer_ = 0;
		return;
	}

	++sideShieldStateTimer_;
	const SideShieldStateTransition& transition = FindSideShieldTransition(sideShieldState_);
	if (sideShieldStateTimer_ < transition.durationFrames) return;

	sideShieldStateTimer_ = 0;
	sideShieldState_ = transition.nextState;
}

void Boss::UpdateSideShields() {
	AdvanceSideShieldState();
	sideShieldVisualTime_ += kFixedFrameDeltaSeconds;
	const bool useEnergyMembrane = tuning_.sideShieldVisualStyle == 1;
	const int energyEffects = tuning_.sideShieldEnergyEffects;
	const float shellThickness = useEnergyMembrane ? kSideShieldEnergyMembraneThickness : kSideShieldShellThickness;
	const char* texturePath = useEnergyMembrane ? kSideShieldEnergyMembraneTexturePath : kSideShieldTexturePath;
	const float energyTime = sideShieldVisualTime_;
	const Vector3 energyCenter = LocalPointToWorld({ 0.0f, kSideShieldPlaneCenters[0].y, kSideShieldPlaneCenters[0].z });

	if (sideShieldState_ == Boss::SideShieldState::Deploying) {
		sideShieldDeployProgress_ = SmoothStep01(
			static_cast<float>(sideShieldStateTimer_) / static_cast<float>(kSideShieldDeployFrames));
	} else if (sideShieldState_ == Boss::SideShieldState::Active) {
		sideShieldDeployProgress_ = 1.0f;
	} else if (sideShieldState_ == Boss::SideShieldState::Warning) {
		// 解除予告の点滅と同時に、外端から中央へ畳んで消す。
		sideShieldDeployProgress_ = 1.0f - SmoothStep01(
			static_cast<float>(sideShieldStateTimer_) / static_cast<float>(kSideShieldWarningFrames));
	} else {
		sideShieldDeployProgress_ = 0.0f;
	}
	// テストアリーナの単体表示中は、展開周期の切れ目で膜が消えないよう表示だけを固定する。
	// 状態遷移・当たり判定は従来のままなので、ゲームプレイ側の挙動は変わらない。
	if (sideShieldOnlyPreview_) {
		sideShieldDeployProgress_ = 1.0f;
	}
	if (sideShieldManualPreview_) {
		sideShieldDeployProgress_ = sideShieldManualDeployProgress_;
	}

	float alpha = tuning_.sideShieldOpacity;
	Vector4 shieldColor = { kSideShieldBaseColor.x, kSideShieldBaseColor.y, kSideShieldBaseColor.z, alpha };
	if (useEnergyMembrane) {
		// 発光膜のベース面は大きく透かし、シェーダー側の格子・走査線・縁だけを見せる。
		// 面全体が水色になって「半透明の板」に見えるのを避ける。
		alpha *= kSideShieldMembraneAlphaScale;
		shieldColor = { kSideShieldMembraneColor.x, kSideShieldMembraneColor.y, kSideShieldMembraneColor.z, alpha };
	}
	Vector4 generatorColor = kSideShieldGeneratorBaseColor;
	switch (sideShieldState_) {
	case Boss::SideShieldState::Charging: {
		const float pulse = 0.62f + 0.38f * std::sin(static_cast<float>(sideShieldStateTimer_) * 0.40f);
		generatorColor = { 0.20f + 0.30f * pulse, 0.64f + 0.28f * pulse, 0.92f + 0.08f * pulse, 1.0f };
		break;
	}
	case Boss::SideShieldState::Deploying:
		alpha *= 0.35f + 0.65f * sideShieldDeployProgress_;
		generatorColor = { 0.24f, 0.74f, 1.00f, 1.0f };
		break;
	case Boss::SideShieldState::Active:
		generatorColor = { 0.18f, 0.68f, 1.00f, 1.0f };
		break;
	case Boss::SideShieldState::Warning: {
		const float blink = 0.25f + 0.75f * (0.5f + 0.5f * std::sin(static_cast<float>(sideShieldStateTimer_) * 1.30f));
		alpha *= blink;
		generatorColor = blink > 0.62f
			? Vector4{ 1.00f, 0.34f, 0.06f, 1.0f }
			: Vector4{ 0.16f, 0.62f, 1.00f, 1.0f };
		break;
	}
	case Boss::SideShieldState::Cooldown:
		generatorColor = { 1.00f, 0.18f, 0.035f, 1.0f };
		break;
	}

	const float arcAngle = kSideShieldArcHalfAngle * (std::max)(kSideShieldMinActiveProgress, sideShieldDeployProgress_);
	const float endpointInset = kSideShieldArcRadius * kSideShieldCos45;
	const bool needsMeshRebuild = std::abs(sideShieldBuiltProgress_ - sideShieldDeployProgress_) > kSideShieldMeshRebuildEpsilon ||
		sideShieldBuiltVisualStyle_ != tuning_.sideShieldVisualStyle;
	if (needsMeshRebuild) {
		sideShieldBuiltProgress_ = sideShieldDeployProgress_;
		sideShieldBuiltVisualStyle_ = tuning_.sideShieldVisualStyle;
	}
	const Quaternion hullQuaternion = MakeEulerQuaternion(GetRotation());

	for (size_t face = 0; face < Boss::kSideShieldGeneratorCount; ++face) {
		CG2::Engine::Object3d* generator = sideShieldGenerators_[face].get();
		if (generator && !sideShieldGeneratorDestroyed_[face]) {
			if (CG2::Engine::Model* model = generator->GetModel()) {
				model->SetColor(generatorColor);
			}
			// 切り出した OBJ はボス原点基準の頂点座標を持つため、船体と同じ変換だけを適用する。
			generator->SetTranslate(GetPosition());
			generator->SetQuaternionRotate(hullQuaternion);
			generator->SetScale(kBossScale);
			generator->Update();
		}

		if (sideShieldGeneratorDestroyed_[face]) continue;
		const float outwardDirection = face == 0 ? 1.0f : -1.0f;
		for (size_t half = 0; half < 2; ++half) {
			CG2::Engine::Object3d* segment = sideShieldSegments_[face * 2 + half].get();
			if (!segment) continue;

			// 2枚とも中央から外端へ広げる。Warning では progress が 1→0 になるため、
			// 逆に外端から中央へ収束して消える。
			const float centerAngle = outwardDirection < 0.0f ? kSideShieldLeftCenterAngle : kSideShieldRightCenterAngle;
			const float startAngle = half == 0 ? centerAngle - arcAngle : centerAngle;
			const float endAngle = half == 0 ? centerAngle : centerAngle + arcAngle;

			CG2::Engine::Model* model = CG2::Engine::ModelManager::GetInstance()->FindModel(kSideShieldModels[face * 2 + half]);
			if (model) {
				if (needsMeshRebuild) {
					model->InitializeCylinderShell(model->GetModelCommon(), kSideShieldArcSubdivisions, kSideShieldVerticalSubdivisions,
						kSideShieldArcRadius, kSideShieldHeight, shellThickness,
						startAngle, endAngle);
				}
				model->SetTextureFilePath(texturePath);
				model->SetEnableLighting(!useEnergyMembrane);
				model->SetDoubleSidedLighting(true);
				model->SetShininess(useEnergyMembrane ? 0.0f : kSideShieldShininess);
				model->SetAlphaReference(0.0f);
				model->SetFresnelEmission(useEnergyMembrane && (energyEffects & Boss::kSideShieldEnergyEffectFresnel) ? kSideShieldFresnelStrength : 0.0f,
					useEnergyMembrane && (energyEffects & Boss::kSideShieldEnergyEffectFresnel) ? kSideShieldFresnelPower : 0.0f);
				model->SetProceduralEnergy(energyTime, useEnergyMembrane ? kSideShieldEnergyIntensity : 0.0f,
					useEnergyMembrane ? kSideShieldEnergyGridScale : 0.0f, energyEffects, tuning_.sideShieldEnergyScanStyle, energyCenter);
				model->SetColor({ shieldColor.x, shieldColor.y, shieldColor.z, alpha });
			}

			Vector3 localPosition = kSideShieldPlaneCenters[face];
			localPosition.x += outwardDirection * (kSideShieldAnchorOffset - endpointInset);
			localPosition.y -= kSideShieldHeight * 0.5f;
			segment->SetTranslate(LocalPointToWorld(localPosition));
			segment->SetRotate({ 0.0f, GetRotation().y, 0.0f });
			segment->SetScale(kBossScale);
			segment->Update();
		}
	}
}

void Boss::DrawSideShields() {
	if ((!IsSideShieldVisible() && !sideShieldOnlyPreview_ && !sideShieldManualPreview_) || sideShieldDeployProgress_ <= 0.001f) return;

	CG2::Engine::Object3dCommon* object3dCommon = CG2::Engine::Object3dCommon::GetInstance();
	// 発光膜は加算合成にし、空や地形の上でも光だけが重なるようにする。
	// 既存の六角形シールドは従来どおり通常の半透明合成を維持する。
	if (tuning_.sideShieldVisualStyle == 1) {
		object3dCommon->SetEffectDrawSettings();
	} else {
		object3dCommon->SetAlphaBlendDrawSettings();
	}
	for (size_t face = 0; face < Boss::kSideShieldGeneratorCount; ++face) {
		if (sideShieldGeneratorDestroyed_[face]) continue;
		for (size_t half = 0; half < 2; ++half) {
			if (const std::unique_ptr<CG2::Engine::Object3d>& segment = sideShieldSegments_[face * 2 + half]) {
				segment->Draw();
			}
		}
	}
	object3dCommon->SetCommonDrawSettings();
}

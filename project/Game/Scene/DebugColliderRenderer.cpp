#include "DebugColliderRenderer.h"

#include "3D/Model.h"
#include "3D/ModelManager.h"
#include "3D/Object3dCommon.h"
#include "Game/Player/Player.h"
#include "Game/bullet/MissileManager.h"
#include "Game/enemy/Enemy.h"
#include "Game/enemy/Boss.h"
#include "Game/enemy/EnemyBulletManager.h"
#include "Game/obstacle/Obstacle.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace {
Vector3 AddVector3(const Vector3& lhs, const Vector3& rhs) {
	return { lhs.x + rhs.x, lhs.y + rhs.y, lhs.z + rhs.z };
}

Vector3 ScaleVector3(const Vector3& v, float scale) {
	return { v.x * scale, v.y * scale, v.z * scale };
}

Quaternion MakeEulerQuaternion(const Vector3& euler) {
	const Quaternion qx = CG2::Engine::MyMath::MakeAxisAngle({ 1.0f, 0.0f, 0.0f }, euler.x);
	const Quaternion qy = CG2::Engine::MyMath::MakeAxisAngle({ 0.0f, 1.0f, 0.0f }, euler.y);
	const Quaternion qz = CG2::Engine::MyMath::MakeAxisAngle({ 0.0f, 0.0f, 1.0f }, euler.z);
	return CG2::Engine::MyMath::Normalize(CG2::Engine::MyMath::Multiply(CG2::Engine::MyMath::Multiply(qx, qy), qz));
}

Vector3 ToShieldWorld(const Vector3& local, const Boss::SideShieldCollisionDebugInfo& info) {
	constexpr Vector3 kBossScale = { 1.85f, 1.55f, 1.85f };
	const Vector3 scaled = { local.x * kBossScale.x, local.y * kBossScale.y, local.z * kBossScale.z };
	const Vector3 rotated = CG2::Engine::MyMath::RotateVector(scaled, MakeEulerQuaternion(info.rotation));
	return AddVector3(info.position, rotated);
}

void PushLine(std::vector<CG2::Engine::VertexData>& vertices, const Vector3& start, const Vector3& end, const Vector4& color) {
	CG2::Engine::VertexData v1{};
	CG2::Engine::VertexData v2{};
	v1.position = { start.x, start.y, start.z, 1.0f };
	v2.position = { end.x, end.y, end.z, 1.0f };
	v1.normal = { 0.0f, 1.0f, 0.0f, 0.0f };
	v2.normal = { 0.0f, 1.0f, 0.0f, 0.0f };
	v1.texcoord = { 0.0f, 0.0f, 0.0f, 0.0f };
	v2.texcoord = { 1.0f, 1.0f, 0.0f, 0.0f };
	v1.color = color;
	v2.color = color;
	vertices.push_back(v1);
	vertices.push_back(v2);
}

void AddOBBShape(std::vector<CG2::Engine::VertexData>& vertices, const OBB& obb, const Vector4& color) {
	Vector3 p[8] = {
		AddVector3(AddVector3(AddVector3(obb.center, ScaleVector3(obb.orientations[0], -obb.size.x)), ScaleVector3(obb.orientations[1], -obb.size.y)), ScaleVector3(obb.orientations[2], -obb.size.z)),
		AddVector3(AddVector3(AddVector3(obb.center, ScaleVector3(obb.orientations[0],  obb.size.x)), ScaleVector3(obb.orientations[1], -obb.size.y)), ScaleVector3(obb.orientations[2], -obb.size.z)),
		AddVector3(AddVector3(AddVector3(obb.center, ScaleVector3(obb.orientations[0],  obb.size.x)), ScaleVector3(obb.orientations[1],  obb.size.y)), ScaleVector3(obb.orientations[2], -obb.size.z)),
		AddVector3(AddVector3(AddVector3(obb.center, ScaleVector3(obb.orientations[0], -obb.size.x)), ScaleVector3(obb.orientations[1],  obb.size.y)), ScaleVector3(obb.orientations[2], -obb.size.z)),
		AddVector3(AddVector3(AddVector3(obb.center, ScaleVector3(obb.orientations[0], -obb.size.x)), ScaleVector3(obb.orientations[1], -obb.size.y)), ScaleVector3(obb.orientations[2],  obb.size.z)),
		AddVector3(AddVector3(AddVector3(obb.center, ScaleVector3(obb.orientations[0],  obb.size.x)), ScaleVector3(obb.orientations[1], -obb.size.y)), ScaleVector3(obb.orientations[2],  obb.size.z)),
		AddVector3(AddVector3(AddVector3(obb.center, ScaleVector3(obb.orientations[0],  obb.size.x)), ScaleVector3(obb.orientations[1],  obb.size.y)), ScaleVector3(obb.orientations[2],  obb.size.z)),
		AddVector3(AddVector3(AddVector3(obb.center, ScaleVector3(obb.orientations[0], -obb.size.x)), ScaleVector3(obb.orientations[1],  obb.size.y)), ScaleVector3(obb.orientations[2],  obb.size.z)),
	};
	const int edges[12][2] = {
		{ 0, 1 }, { 1, 2 }, { 2, 3 }, { 3, 0 },
		{ 4, 5 }, { 5, 6 }, { 6, 7 }, { 7, 4 },
		{ 0, 4 }, { 1, 5 }, { 2, 6 }, { 3, 7 },
	};
	for (const auto& edge : edges) {
		PushLine(vertices, p[edge[0]], p[edge[1]], color);
	}
}

void AddSphere(std::vector<CG2::Engine::VertexData>& vertices, const Vector3& center, float radius, const Vector4& color) {
	constexpr int kSegmentCount = 24;
	constexpr float kTwoPi = 6.283185307f;
	for (int i = 0; i < kSegmentCount; ++i) {
		const float angle1 = kTwoPi * static_cast<float>(i) / static_cast<float>(kSegmentCount);
		const float angle2 = kTwoPi * static_cast<float>(i + 1) / static_cast<float>(kSegmentCount);
		const float cos1 = std::cos(angle1);
		const float sin1 = std::sin(angle1);
		const float cos2 = std::cos(angle2);
		const float sin2 = std::sin(angle2);

		PushLine(vertices,
			{ center.x + radius * cos1, center.y + radius * sin1, center.z },
			{ center.x + radius * cos2, center.y + radius * sin2, center.z },
			color);
		PushLine(vertices,
			{ center.x, center.y + radius * cos1, center.z + radius * sin1 },
			{ center.x, center.y + radius * cos2, center.z + radius * sin2 },
			color);
		PushLine(vertices,
			{ center.x + radius * sin1, center.y, center.z + radius * cos1 },
			{ center.x + radius * sin2, center.y, center.z + radius * cos2 },
			color);
	}
}

void AddSideShieldBroadVolume(std::vector<CG2::Engine::VertexData>& vertices, const Boss::SideShieldCollisionDebugInfo& info, size_t face, const Vector4& color) {
	constexpr float kCenterX = 2.5535f;
	constexpr float kCenterY = 3.5352f;
	constexpr float kCenterZ = 0.0243f;
	constexpr float kHalfHeight = 5.1700f * 0.55f;
	constexpr float kHalfLength = 7.3200f * 0.55f;
	constexpr float kMinDepth = -2.10f;
	constexpr float kMaxDepth = (7.3200f / 1.41421356f) * 0.42f;
	const float direction = face == 0 ? 1.0f : -1.0f;
	const float centerX = (face == 0 ? kCenterX : -kCenterX) + direction * (kMinDepth + kMaxDepth) * 0.5f;
	const float halfX = (kMaxDepth - kMinDepth) * 0.5f;
	Vector3 p[8] = {};
	for (int x = 0; x < 2; ++x) {
		for (int y = 0; y < 2; ++y) {
			for (int z = 0; z < 2; ++z) {
				const int index = x * 4 + y * 2 + z;
				p[index] = ToShieldWorld({ centerX + (x ? halfX : -halfX), kCenterY + (y ? kHalfHeight : -kHalfHeight), kCenterZ + (z ? kHalfLength : -kHalfLength) }, info);
			}
		}
	}
	const int edges[12][2] = { {0,4},{4,6},{6,2},{2,0},{1,5},{5,7},{7,3},{3,1},{0,1},{4,5},{6,7},{2,3} };
	for (const auto& edge : edges) PushLine(vertices, p[edge[0]], p[edge[1]], color);
}

void AddSideShieldArc(std::vector<CG2::Engine::VertexData>& vertices, const Boss::SideShieldCollisionDebugInfo& info, size_t face, const Vector4& color) {
	constexpr float kPi = 3.141592654f;
	constexpr float kCenterX = 2.5535f;
	constexpr float kCenterY = 3.5352f;
	constexpr float kCenterZ = 0.0243f;
	constexpr float kHeight = 5.1700f;
	constexpr float kRadius = 7.3200f / 1.41421356f;
	constexpr float kAnchorOffset = 0.0800f;
	constexpr int kSegments = 20;
	const float direction = face == 0 ? 1.0f : -1.0f;
	const float centerAngle = face == 0 ? 270.0f : 90.0f;
	const float halfAngle = 45.0f * (std::max)(0.001f, info.deployProgress);
	const float originX = (face == 0 ? kCenterX : -kCenterX) + direction * (kAnchorOffset - kRadius * 0.70710678f);
	auto point = [&](float degrees, float y) {
		const float radians = degrees * kPi / 180.0f;
		return ToShieldWorld({ originX - std::sin(radians) * kRadius, kCenterY - kHeight * 0.5f + y, kCenterZ + std::cos(radians) * kRadius }, info);
	};
	Vector3 previousBottom = point(centerAngle - halfAngle, 0.0f);
	Vector3 previousTop = point(centerAngle - halfAngle, kHeight);
	for (int index = 1; index <= kSegments; ++index) {
		const float angle = centerAngle - halfAngle + (halfAngle * 2.0f * static_cast<float>(index) / static_cast<float>(kSegments));
		const Vector3 bottom = point(angle, 0.0f);
		const Vector3 top = point(angle, kHeight);
		PushLine(vertices, previousBottom, bottom, color);
		PushLine(vertices, previousTop, top, color);
		if (index == kSegments / 2 || index == kSegments) PushLine(vertices, bottom, top, color);
		previousBottom = bottom;
		previousTop = top;
	}
	PushLine(vertices, point(centerAngle - halfAngle, 0.0f), point(centerAngle - halfAngle, kHeight), color);
}
} // namespace

void DebugColliderRenderer::Initialize() {
	CG2::Engine::ModelManager::GetInstance()->CreateLineModel("DebugColliderLines");
	colliderLinesObject_ = std::make_unique<CG2::Engine::Object3d>();
	colliderLinesObject_->Initialize(CG2::Engine::Object3dCommon::GetInstance());
	colliderLinesObject_->SetModel("DebugColliderLines");
}

void DebugColliderRenderer::Update(const DebugColliderContext& context) {
	if (!context.enabled || !context.updateWireframes || !colliderLinesObject_ || !colliderLinesObject_->GetModel()) {
		return;
	}

	std::vector<CG2::Engine::VertexData> colliderVertices;
	const bool drawAll = context.drawAllDebugFrames;
	const bool drawPlayer = drawAll || context.currentSimulationTarget == 0;
	const bool drawMissile = drawAll || context.currentSimulationTarget == 1;
	const bool drawEnemy = drawAll || context.currentSimulationTarget == 2;
	const bool drawObstacle = drawAll;

	if (!context.showOnlyActiveSideShieldCollider && drawPlayer && context.player && !context.player->IsDead()) {
		AddOBBShape(colliderVertices, context.player->GetOBB(), { 0.0f, 1.0f, 0.0f, 1.0f });
	}

	if (!context.showOnlyActiveSideShieldCollider && drawObstacle && context.obstacles) {
		for (const auto& obstacle : context.obstacles) {
			if (!obstacle || obstacle->IsStageBounds()) {
				continue;
			}
			AddOBBShape(colliderVertices, obstacle->GetOBB(), { 0.0f, 1.0f, 1.0f, 1.0f });
		}
	}

	if (drawEnemy && context.enemies) {
		for (const auto& enemy : context.enemies) {
			if (enemy && !enemy->IsDead()) {
				if (!context.showOnlyActiveSideShieldCollider) {
					AddOBBShape(colliderVertices, enemy->GetOBB(), { 1.0f, 0.0f, 0.0f, 1.0f });
				}
				if (context.drawSideShieldComparison) {
					if (const auto* boss = dynamic_cast<const Boss*>(enemy)) {
						const auto shieldInfo = boss->GetSideShieldCollisionDebugInfo();
						const bool useBroadVolume = shieldInfo.activeMode == static_cast<int>(Boss::SideShieldCollisionMode::BroadVolume);
						for (size_t face = 0; face < Boss::kSideShieldGeneratorCount; ++face) {
							if (useBroadVolume) {
								AddSideShieldBroadVolume(colliderVertices, shieldInfo, face, { 1.0f, 0.15f, 0.15f, 1.0f });
							} else {
								AddSideShieldArc(colliderVertices, shieldInfo, face, { 0.15f, 1.0f, 1.0f, 1.0f });
							}
						}
					}
				}
			}
		}
	}

	if (!context.showOnlyActiveSideShieldCollider && (drawEnemy || drawMissile) && context.lockedEnemy && !context.lockedEnemy->IsDead()) {
		AddSphere(colliderVertices, context.lockedEnemy->GetAimPosition(),
			context.lockedEnemy->GetCollisionRadius() + 0.35f, { 1.0f, 0.95f, 0.0f, 1.0f });
	}

	if (drawMissile && context.missileManager) {
		for (const auto& missile : context.missileManager->GetMissiles()) {
			if (missile && !missile->IsDead()) {
				AddSphere(colliderVertices, missile->GetPosition(), missile->GetCollisionRadius(), { 1.0f, 0.0f, 1.0f, 1.0f });
			}
		}
	}

	if (!context.showOnlyActiveSideShieldCollider && drawEnemy && context.enemyBulletManager) {
		for (const auto& bullet : context.enemyBulletManager->GetActiveBulletDebugInfo()) {
			AddSphere(colliderVertices, bullet.position, 0.5f, { 1.0f, 0.5f, 0.0f, 1.0f });
		}
	}

	if (colliderVertices.empty()) {
		CG2::Engine::VertexData v1{};
		CG2::Engine::VertexData v2{};
		v1.position = { 0.0f, 0.0f, 0.0f, 1.0f };
		v1.color = { 0.0f, 0.0f, 0.0f, 0.0f };
		v2.position = { 0.0f, 0.0f, 0.0f, 1.0f };
		v2.color = { 0.0f, 0.0f, 0.0f, 0.0f };
		colliderVertices.push_back(v1);
		colliderVertices.push_back(v2);
	}

	colliderLinesObject_->GetModel()->UpdateLineVertices(colliderVertices);
	colliderLinesObject_->Update();
}

void DebugColliderRenderer::Draw(bool enabled) const {
	if (enabled && colliderLinesObject_ && colliderLinesObject_->GetModel()) {
		colliderLinesObject_->Draw();
	}
}

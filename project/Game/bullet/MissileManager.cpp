#include "engine/Utility/ObjectView.h"
#include "MissileManager.h"
#include "Game/enemy/Boss.h"
#include "Game/enemy/Enemy.h"
#include "Game/enemy/GroundEnemy.h"
#include "Game/obstacle/Obstacle.h" // 追加
#include <cmath>

namespace {
    bool GetTriangleY(const Vector3& p0, const Vector3& p1, const Vector3& p2, float x, float z, float& outY) {
        const float denom = (p1.z - p2.z) * (p0.x - p2.x) + (p2.x - p1.x) * (p0.z - p2.z);
        if (std::abs(denom) < 0.00001f) {
            return false;
        }

        const float w0 = ((p1.z - p2.z) * (x - p2.x) + (p2.x - p1.x) * (z - p2.z)) / denom;
        const float w1 = ((p2.z - p0.z) * (x - p2.x) + (p0.x - p2.x) * (z - p2.z)) / denom;
        const float w2 = 1.0f - w0 - w1;
        if (w0 < -0.01f || w1 < -0.01f || w2 < -0.01f) {
            return false;
        }

        outY = w0 * p0.y + w1 * p1.y + w2 * p2.y;
        return true;
    }
}

std::vector<const Missile*> MissileManager::GetMissiles() const {
	std::vector<const Missile*> view;
	view.reserve(missiles_.size());
	for (const auto& missile : missiles_) view.push_back(missile.get());
	return view;
}

void MissileManager::Initialize(CG2::Engine::ParticleManager* particleManager) {
	particleManager_ = particleManager;
	missiles_.clear();
	damageCarry_.clear();
}

void MissileManager::Update(CG2::Engine::Camera *camera, CG2::Engine::ObjectView<Enemy> enemies,
    CG2::Engine::ObjectView<const Obstacle> obstacles,
    std::vector<Vector3> &hitPositions, std::vector<Vector3>& homingHitPositions,
	std::vector<ShieldImpact>& shieldImpacts,
    std::vector<DefeatedEnemy> &destroyedEnemies) {
    for (auto it = missiles_.begin(); it != missiles_.end(); ) {
        Missile *missile = it->get();

        const Vector3 previousPos = missile->GetPosition();

        // ==========================================
        // 2. ミサイルの更新（自身が保持するターゲットに向かう）
        // ==========================================
        missile->Update(camera);

        // ==========================================
        // 3. 移動後の最新座標で当たり判定
        // ==========================================
        Vector3 mPos = missile->GetPosition();

        // 3-1. 障害物との当たり判定
        bool hitObstacle = false;
        Sphere bulletSphere;
        bulletSphere.center = mPos;
        bulletSphere.radius = missile->GetCollisionRadius();

        for (const auto& obstacle : obstacles) {
            if (!obstacle || obstacle->IsStageBounds() || !obstacle->IsCollisionEnabled()) {
                continue;
            }

            OBB obsOBB = obstacle->GetOBB(); if (!CG2::Engine::MyMath::IsCollision(bulletSphere, obsOBB)) { continue; } if (obstacle->IsUseMeshCollider()) {
                const std::vector<Triangle>& triangles = obstacle->GetWorldTriangles();
                Vector3 pushVector;
                for (const size_t triangleIndex : obstacle->GetNearbyWorldTriangleIndices(bulletSphere)) {
                    const Triangle& tri = triangles[triangleIndex];
                    float minX = tri.p[0].x;
                    if (tri.p[1].x < minX) minX = tri.p[1].x;
                    if (tri.p[2].x < minX) minX = tri.p[2].x;

                    float maxX = tri.p[0].x;
                    if (tri.p[1].x > maxX) maxX = tri.p[1].x;
                    if (tri.p[2].x > maxX) maxX = tri.p[2].x;

                    float minY = tri.p[0].y;
                    if (tri.p[1].y < minY) minY = tri.p[1].y;
                    if (tri.p[2].y < minY) minY = tri.p[2].y;

                    float maxY = tri.p[0].y;
                    if (tri.p[1].y > maxY) maxY = tri.p[1].y;
                    if (tri.p[2].y > maxY) maxY = tri.p[2].y;

                    float minZ = tri.p[0].z;
                    if (tri.p[1].z < minZ) minZ = tri.p[1].z;
                    if (tri.p[2].z < minZ) minZ = tri.p[2].z;

                    float maxZ = tri.p[0].z;
                    if (tri.p[1].z > maxZ) maxZ = tri.p[1].z;
                    if (tri.p[2].z > maxZ) maxZ = tri.p[2].z;

                    // 地形を1フレームでまたいでも、移動後の弾が地表より下なら確実に命中扱いにする。
                    // OBJの面方向には依存せず、弾の下面と直下の地表高度を比較する。
                    if (std::abs(tri.normal.y) > 0.1f) {
                        float terrainY = 0.0f;
                        const bool endInsideXZ =
                            mPos.x >= minX - 0.01f && mPos.x <= maxX + 0.01f &&
                            mPos.z >= minZ - 0.01f && mPos.z <= maxZ + 0.01f;
                        bool touchedGround = false;
                        if (endInsideXZ &&
                            GetTriangleY(tri.p[0], tri.p[1], tri.p[2], mPos.x, mPos.z, terrainY) &&
                            mPos.y - bulletSphere.radius <= terrainY) {
                            touchedGround = true;
                        }

                        // 高速移動で終点が別の三角形へ出る場合も、軌跡中央で地表を横切っていないか確認する。
                        const Vector3 midPos = {
                            (previousPos.x + mPos.x) * 0.5f,
                            (previousPos.y + mPos.y) * 0.5f,
                            (previousPos.z + mPos.z) * 0.5f
                        };
                        const bool midInsideXZ =
                            midPos.x >= minX - 0.01f && midPos.x <= maxX + 0.01f &&
                            midPos.z >= minZ - 0.01f && midPos.z <= maxZ + 0.01f;
                        if (!touchedGround && midInsideXZ &&
                            GetTriangleY(tri.p[0], tri.p[1], tri.p[2], midPos.x, midPos.z, terrainY) &&
                            midPos.y - bulletSphere.radius <= terrainY &&
                            previousPos.y + bulletSphere.radius >= terrainY) {
                            touchedGround = true;
                        }

                        if (touchedGround) {
                            missile->OnCollision();
                            hitObstacle = true;
                            break;
                        }

                        // 地形面は上向きでも弾着として扱う。
                        continue;
                    }

                    if (bulletSphere.center.x + bulletSphere.radius < minX || bulletSphere.center.x - bulletSphere.radius > maxX ||
                        bulletSphere.center.y + bulletSphere.radius < minY || bulletSphere.center.y - bulletSphere.radius > maxY ||
                        bulletSphere.center.z + bulletSphere.radius < minZ || bulletSphere.center.z - bulletSphere.radius > maxZ) {
                        continue;
                    }

                    if (CG2::Engine::MyMath::IsCollision(bulletSphere, tri, pushVector)) {
                        missile->OnCollision();
                        hitObstacle = true;
                        break;
                    }
                }
                if (hitObstacle) {
                    break;
                }
            } else {
                OBB obsOBB = obstacle->GetOBB();
                if (CG2::Engine::MyMath::IsCollision(bulletSphere, obsOBB)) {
                    missile->OnCollision();
                    hitObstacle = true;
                    break;
                }
            }
        }

		if (hitObstacle) {
			if (missile->GetType() == MissileType::MissileWithTrail) {
				homingHitPositions.push_back(missile->GetPosition());
			} else {
				hitPositions.push_back(missile->GetPosition());
			}
		}

        if (!hitObstacle) {
            for (auto &enemy : enemies) {
                if (enemy->CanReceiveDamage() && !missile->IsDead() && !missile->WasDodgedBy(enemy)) {
                    // 前フレームから今フレームまでを分割して調べる。
                    // 実際に敵の当たり判定を横切った弾は命中する一方、敵が横へ回避して
                    // 経路にいなければ命中しないため、ロックオンによる必中にはならない。
                    const Vector3 travel = {
                        mPos.x - previousPos.x,
                        mPos.y - previousPos.y,
                        mPos.z - previousPos.z
                    };
                    const float travelLength = std::sqrt(
                        travel.x * travel.x + travel.y * travel.y + travel.z * travel.z);
                    const float sampleSpacing = (std::max)(0.10f, missile->GetCollisionRadius() * 0.5f);
                    const int sampleCount = (std::min)(16,
                        (std::max)(1, static_cast<int>(std::ceil(travelLength / sampleSpacing))));
                    Sphere impactSphere = bulletSphere;
                    bool hitEnemy = false;
                    for (int sampleIndex = 1; sampleIndex <= sampleCount; ++sampleIndex) {
                        const float t = static_cast<float>(sampleIndex) / static_cast<float>(sampleCount);
                        impactSphere.center = {
                            previousPos.x + travel.x * t,
                            previousPos.y + travel.y * t,
                            previousPos.z + travel.z * t
                        };
                        if (enemy->IsHitBy(impactSphere)) {
                            hitEnemy = true;
                            break;
                        }
                    }

                    if (hitEnemy) {
                        missile->OnCollision();
						// シールド防御中のボスには、本体の橙色ヒットを出さない。
						Vector3 shieldNormal{};
						const bool hitActiveShield = [&]() {
							if (Boss* boss = dynamic_cast<Boss*>(enemy)) {
								return boss->GetActiveSideShieldImpact(impactSphere.center, impactSphere.radius, shieldNormal);
							}
							return false;
						}();
                        // ボスなど部位ごとの当たり判定を持つ敵へ、実際の着弾位置を渡す。
                        // 通常敵は Enemy::TakeDamageAt が既存の本体ダメージへ委譲する。
                        float& carry = damageCarry_[enemy];
                        carry += missile->GetDamageMultiplier();
                        const int damage = static_cast<int>(std::floor(carry));
                        carry -= static_cast<float>(damage);
                        if (damage > 0) {
                            if (missile->HasTargetPoint() && missile->GetTarget() == enemy) {
                                enemy->TakeDamageAtTargetPoint(damage, missile->GetTargetPoint(),
                                    impactSphere.center, missile->GetVelocity(), impactSphere.radius);
                            } else {
                                enemy->TakeDamageAt(damage, impactSphere.center, missile->GetVelocity(), impactSphere.radius);
                            }
                        }

                        // 地上敵は即死せず、固有の倒壊シーケンスを経てから最終演出を出す。
                        // 致命傷を与えた弾種をここで記録しておく。
                        bool startedGroundEnemyDestruction = false;
                        if (GroundEnemy* groundEnemy = dynamic_cast<GroundEnemy*>(enemy);
                            groundEnemy && !groundEnemy->CanReceiveDamage()) {
                            groundEnemy->SetFinalDestructionEffect(
                                missile->GetType() == MissileType::Normal
                                    ? GroundEnemy::DestructionEffect::NormalShot
                                    : GroundEnemy::DestructionEffect::HomingMissile);
                            startedGroundEnemyDestruction = true;
                        }

                        if (enemy->IsDead()) {
                            // 削除はシーン側が後で行うため、このフレーム中は実型を保持できる。
                            // これにより敵種別と撃破した弾種ごとの演出を選択できる。
                            destroyedEnemies.push_back({ enemy, missile->GetType() });
						} else if (hitActiveShield) {
							shieldImpacts.push_back({ impactSphere.center, shieldNormal });
						} else if (!startedGroundEnemyDestruction) {
							if (missile->GetType() == MissileType::MissileWithTrail) {
								homingHitPositions.push_back(impactSphere.center);
							} else {
								hitPositions.push_back(impactSphere.center);
							}
                        }
                        break;
                    }
                }
            }
        }

        // ==========================================
        // 4. 寿命・衝突で死んでいたら削除
        // ==========================================
        if (missile->IsDead()) {
            it = missiles_.erase(it);
        } else {
            ++it;
        }
    }
}

void MissileManager::UpdateModels(CG2::Engine::Camera *camera) {
    for (const auto &missile : missiles_) {
        missile->UpdateModel(camera);
    }
}

void MissileManager::Draw(CG2::Engine::Camera* camera) {
	for (const auto &missile : missiles_) {
		missile->Draw(camera);
	}
}

void MissileManager::DrawEffects(CG2::Engine::Camera* camera) {
	for (const auto& missile : missiles_) {
		missile->DrawEffects(camera);
	}
}

void MissileManager::Shoot(const Vector3 &position, const Vector3 &velocity, MissileType type, const MissileTuning &tuning,
    const Enemy* target, const Vector3* targetPoint) {
	// 新しいミサイルを生み出してリストに追加する
	auto newMissile = std::make_unique<Missile>();
	newMissile->Initialize(position, velocity, type, tuning, particleManager_, target, targetPoint);

	missiles_.push_back(std::move(newMissile));
}

void MissileManager::ClearTarget(const Enemy* target) {
    if (!target) {
        return;
    }

    for (const auto& missile : missiles_) {
        if (missile) {
            missile->ClearTargetIfMatches(target);
        }
	damageCarry_.erase(const_cast<Enemy*>(target));
    }
}

void MissileManager::ClearAllTargets() {
    for (const auto& missile : missiles_) {
        if (missile) {
            missile->ClearTargetIfMatches(missile->GetTarget());
        }
	damageCarry_.clear();
    }
}


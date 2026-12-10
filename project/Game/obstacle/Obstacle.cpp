#include "Obstacle.h"
#include "3D/Object3dCommon.h"
#include "3D/ModelManager.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <numeric>
#include <vector>

void Obstacle::Initialize(const std::string& modelName, const Vector3& position, const Vector3& rotation, const Vector3& scale) {
    object_ = std::make_unique<CG2::Engine::Object3d>();
    object_->Initialize(CG2::Engine::Object3dCommon::GetInstance());
    modelName_ = modelName;

    if (modelName.find("StageBounds") != std::string::npos) {
        isStageBounds_ = true;

        const std::string wireModelName = "StageBoundsWire";
        CG2::Engine::ModelManager::GetInstance()->CreateLineModel(wireModelName);

        if (CG2::Engine::Model* wireModel = CG2::Engine::ModelManager::GetInstance()->FindModel(wireModelName)) {
            std::vector<CG2::Engine::VertexData> vertices;
            vertices.reserve(24);

            Vector4 color = { 0.0f, 1.0f, 1.0f, 1.0f };
            Vector3 corners[] = {
                { -1.0f, -1.0f, -1.0f }, {  1.0f, -1.0f, -1.0f },
                {  1.0f,  1.0f, -1.0f }, { -1.0f,  1.0f, -1.0f },
                { -1.0f, -1.0f,  1.0f }, {  1.0f, -1.0f,  1.0f },
                {  1.0f,  1.0f,  1.0f }, { -1.0f,  1.0f,  1.0f },
            };

            auto addLine = [&](int start, int end) {
                CG2::Engine::VertexData v1{};
                CG2::Engine::VertexData v2{};
                v1.position = { corners[start].x, corners[start].y, corners[start].z, 1.0f };
                v2.position = { corners[end].x, corners[end].y, corners[end].z, 1.0f };
                v1.color = color;
                v2.color = color;
                vertices.push_back(v1);
                vertices.push_back(v2);
            };

            addLine(0, 1); addLine(1, 2); addLine(2, 3); addLine(3, 0);
            addLine(4, 5); addLine(5, 6); addLine(6, 7); addLine(7, 4);
            addLine(0, 4); addLine(1, 5); addLine(2, 6); addLine(3, 7);
            wireModel->UpdateLineVertices(vertices);
        }

        object_->SetModel(wireModelName);
    } else if (CG2::Engine::ModelManager::GetInstance()->FindModel(modelName) != nullptr) {
        object_->SetModel(modelName);
    } else {
        object_->SetModel("ObstacleBox");
    }

    // 地形は鏡面反射・環境マップを持たないマットなマテリアルとして描画する。
    isTerrainModel_ =
        modelName.find("Terrain") != std::string::npos ||
        modelName.find("terrain") != std::string::npos;
    if (isTerrainModel_) {
        object_->SetEnvironmentMapEnabled(false);
        if (CG2::Engine::Model* terrainModel = object_->GetModel()) {
            terrainModel->SetShininess(0.0f);
        }
    }

    position_ = position;
    rotation_ = rotation;
    scale_ = scale;

    object_->SetTranslate(position_);
    object_->SetRotate(rotation_);
    object_->SetScale(scale_);
    object_->Update();
}

void Obstacle::Update() {
    if (object_) {
        object_->SetTranslate(position_);
        object_->SetRotate(rotation_);
        object_->SetScale(scale_);
        object_->Update();
    }
    UpdateMeshCollider();
}

void Obstacle::Draw() {
    // StageBounds は移動範囲とスポーン判定専用の不可視コライダー。
    // ここを描画すると、タイトル・ゲーム画面の両方に水色の枠線が出てしまう。
    if (!object_ || isStageBounds_) {
        return;
    }
    object_->Draw();
}

Obstacle::TerrainTilingStats Obstacle::terrainTilingStats_{};
Obstacle::FarTerrainSettings Obstacle::farTerrainSettings_{};

Obstacle::TerrainTilingStats Obstacle::GetTerrainTilingStats() {
    return terrainTilingStats_;
}

const Obstacle::FarTerrainSettings& Obstacle::GetFarTerrainSettings() {
    return farTerrainSettings_;
}

void Obstacle::SetFarTerrainSettings(const FarTerrainSettings& settings) {
    farTerrainSettings_.apronHeightOffset = std::clamp(settings.apronHeightOffset, -30.0f, 30.0f);
    farTerrainSettings_.apronExtentMultiplier = std::clamp(settings.apronExtentMultiplier, 2.0f, 30.0f);
    farTerrainSettings_.apronUvTiling = std::clamp(settings.apronUvTiling, 1.0f, 256.0f);
    farTerrainSettings_.apronTint.x = std::clamp(settings.apronTint.x, 0.0f, 1.0f);
    farTerrainSettings_.apronTint.y = std::clamp(settings.apronTint.y, 0.0f, 1.0f);
    farTerrainSettings_.apronTint.z = std::clamp(settings.apronTint.z, 0.0f, 1.0f);
	farTerrainSettings_.apronLakeEnabled = settings.apronLakeEnabled;
	farTerrainSettings_.apronWaveSpeed = std::clamp(settings.apronWaveSpeed, 0.0f, 2.0f);
    farTerrainSettings_.enableDistantMountains = settings.enableDistantMountains;
    farTerrainSettings_.mountainRingRadius = std::clamp(settings.mountainRingRadius, 250.0f, 2400.0f);
    farTerrainSettings_.mountainPeakHeight = std::clamp(settings.mountainPeakHeight, 10.0f, 500.0f);
    farTerrainSettings_.mountainTint.x = std::clamp(settings.mountainTint.x, 0.0f, 1.0f);
    farTerrainSettings_.mountainTint.y = std::clamp(settings.mountainTint.y, 0.0f, 1.0f);
    farTerrainSettings_.mountainTint.z = std::clamp(settings.mountainTint.z, 0.0f, 1.0f);
	farTerrainSettings_.debugWireframe = settings.debugWireframe;
}

void Obstacle::DrawTiledTerrain(const Vector3& focusPosition, const Vector4 frustumPlanes[6]) {
	(void)focusPosition; // 地形の継ぎ目は固定。カメラ／プレイヤーの移動で再配置しない。
    if (!isTerrainModel_ || !object_ || !object_->GetModel()) {
        Draw();
        return;
    }

    const auto start = std::chrono::steady_clock::now();
	farTerrainVisualTime_ += farTerrainSettings_.apronWaveSpeed / 60.0f;
    terrainTilingStats_ = {};
    const Vector3 halfExtent = GetWorldHalfExtents();
    const CG2::Engine::Model* terrainModel = object_->GetModel();
    const CG2::Engine::ModelData& terrainData = terrainModel->GetModelData();
    const uint64_t terrainTriangles = !terrainData.indices.empty()
        ? terrainData.indices.size() / 3 : terrainData.vertices.size() / 3;
    terrainTilingStats_.legacyNineTileTriangles = terrainTriangles * 9;
	const Vector3 terrainCenter = GetOBB().center;

    // 外周平面（Step 2）：2三角形の広大な平面を沈めた外周と谷間の間に配置し、
    // 距離フォグで地平線へ溶かす。
    constexpr char kFarTerrainModelName[] = "TerrainFarField";
    if (!farTerrainApron_) {
        CG2::Engine::ModelManager::GetInstance()->CreatePlaneModel(kFarTerrainModelName);
        if (CG2::Engine::Model* farModel = CG2::Engine::ModelManager::GetInstance()->FindModel(kFarTerrainModelName)) {
			// 巨大な面に地形テクスチャを貼ると、V方向Clampにより縞模様になる。
			// 遠景の下地は単色・マットにして、フォグだけで地平線へ溶かす。
            farModel->SetTextureFilePath("resources/white1x1.png");
            farModel->SetEnableLighting(false);
            farModel->SetShininess(0.0f);
        }
        farTerrainApron_ = std::make_unique<CG2::Engine::Object3d>();
        farTerrainApron_->Initialize(CG2::Engine::Object3dCommon::GetInstance());
        farTerrainApron_->SetModel(kFarTerrainModelName);
        farTerrainApron_->SetEnvironmentMapEnabled(false);
		// 谷間を覆う湖面だけを高さ・距離フォグの対象にする。
		farTerrainApron_->SetFogEnabled(true);
    }

    if (CG2::Engine::Model* farModel = farTerrainApron_->GetModel()) {
        farModel->SetColor({
            farTerrainSettings_.apronTint.x,
            farTerrainSettings_.apronTint.y,
            farTerrainSettings_.apronTint.z,
            1.0f
        });
        CG2::Engine::MyMath math;
        farModel->SetUvTransform(math.MakeAffineMatrix(
            Vector3{ farTerrainSettings_.apronUvTiling, farTerrainSettings_.apronUvTiling, 1.0f },
            Vector3{ 0.0f, 0.0f, 0.0f },
            Vector3{ 0.0f, 0.0f, 0.0f }));
		// style 6 は外周平面だけに使う、霧の湖面用シェーダー分岐。
		farModel->SetProceduralEnergy(farTerrainVisualTime_, 0.0f, 0.0f, 0,
			farTerrainSettings_.apronLakeEnabled ? 6 : 0);
    }

    // 巨大な平面はプレイヤーの周囲でだけグリッド移動するため、遠景の模様が細かく
    // 揺れず、地面端へ達しても継ぎ目のない下地が常に残る。
    // 山リングの外側と山の裾野まで覆う最低半径を確保する。地形サイズ依存だけに
    // すると、小さな地形で山の外に湖面が届かず、スカイボックスが見えてしまう。
    constexpr float kMaxMountainRadiusVariation = 1.22f;
    constexpr float kMaxMountainHeightVariation = 1.35f;
    constexpr float kMaxMountainWidthVariation = 1.40f;
    constexpr float kFarFieldSafetyMargin = 96.0f;
    const float mountainOuterRadius = farTerrainSettings_.mountainRingRadius * kMaxMountainRadiusVariation;
    const float mountainMaxBaseRadius = farTerrainSettings_.mountainPeakHeight *
        kMaxMountainHeightVariation * 1.65f * kMaxMountainWidthVariation;
    const float minimumApronHalfExtent = mountainOuterRadius + mountainMaxBaseRadius + kFarFieldSafetyMargin;
    const float apronHalfWidth = (std::max)(halfExtent.x * farTerrainSettings_.apronExtentMultiplier, minimumApronHalfExtent);
    const float apronHalfDepth = (std::max)(halfExtent.z * farTerrainSettings_.apronExtentMultiplier, minimumApronHalfExtent);
	// floor()による追従は中心をまたいだ瞬間に平面一枚分ずれ、リングを折り返してしまう。
	// 中央地形と外周は同じ中心に固定して接続を安定させる。
    const float snappedX = terrainCenter.x;
    const float snappedZ = terrainCenter.z;
	// 旧来の巨大平面は穴の最終フォールバック用の下地にだけ使う。
	// 地面リングと同じ深度に置くと遠景でZ-fightingを起こすため、十分下へ沈める。
	constexpr float kFarFieldUnderlayDepth = 24.0f;
    const float apronY = terrainCenter.y - halfExtent.y + farTerrainSettings_.apronHeightOffset;
    farTerrainApron_->SetTranslate({ snappedX, apronY - kFarFieldUnderlayDepth, snappedZ });
    farTerrainApron_->SetRotate({ -1.5707963f, 0.0f, 0.0f });
    farTerrainApron_->SetScale({ apronHalfWidth, apronHalfDepth, 1.0f });
    farTerrainApron_->Update();
    farTerrainApron_->Draw();
    terrainTilingStats_.drawCalls = 1;
    terrainTilingStats_.drawnTriangles = 2;

	// 中央地形と外周山の間を埋める地面リング。従来の巨大平面だけでは、
	// 視線が地形端の下へ抜けたときに空が見えるため、ここで実際の三角形を
	// 地形の外周から湖面まで連続配置する。これは描画専用で当たり判定を持たない。
	constexpr char kTerrainGapGroundModelName[] = "TerrainGapGround";
	if (!terrainGapGround_) {
		CG2::Engine::ModelManager::GetInstance()->CreateTrailModel(kTerrainGapGroundModelName);
		if (CG2::Engine::Model* gapModel = CG2::Engine::ModelManager::GetInstance()->FindModel(kTerrainGapGroundModelName)) {
			// 接続部のみ元地形のUVを引き継ぎ、外側は暗い単色へ滑らかに変える。
			gapModel->SetTextureFilePath(terrainData.material.textureFilePath.empty()
				? "resources/ohirayama_terrain/textures/material_0_baseColor.png" : terrainData.material.textureFilePath);
			gapModel->SetEnableLighting(true);
			gapModel->SetShininess(0.0f);
			gapModel->SetColor({ 1.0f, 1.0f, 1.0f, 1.0f });
			gapModel->SetProceduralEnergy(0.0f, 0.0f, 0.0f, 0, 7);
		}
		terrainGapGround_ = std::make_unique<CG2::Engine::Object3d>();
		terrainGapGround_->Initialize(CG2::Engine::Object3dCommon::GetInstance());
		terrainGapGround_->SetModel(kTerrainGapGroundModelName);
		terrainGapGround_->SetEnvironmentMapEnabled(false);
		terrainGapGround_->SetFogEnabled(true);
	}

	if (CG2::Engine::Model* gapModel = terrainGapGround_->GetModel()) {
		const std::array<float, 13> geometryKey = { position_.x, position_.y, position_.z,
			rotation_.x, rotation_.y, rotation_.z, scale_.x, scale_.y, scale_.z,
			terrainCenter.x, terrainCenter.z, apronHalfWidth, apronHalfDepth };
		if (groundConnectionDirty_ || geometryKey != groundConnectionKey_ || groundConnectionY_ != apronY) {
		constexpr float kTerrainOverlap = 6.0f;
		const float groundOuterY = apronY + 0.10f;
		const float innerHalfWidth = (std::max)(halfExtent.x * 0.5f, halfExtent.x - kTerrainOverlap);
		const float innerHalfDepth = (std::max)(halfExtent.z * 0.5f, halfExtent.z - kTerrainOverlap);

		// 地形の外周高さを複数点で読む。全体の最低Yを使う平面と違い、
		// 切り立った地形端へスカートを自然に接続できる。
		const Matrix4x4 world = CG2::Engine::MyMath::Multiply(CG2::Engine::MyMath::Multiply(CG2::Engine::MyMath::MkeScaleMatrix(scale_),
			CG2::Engine::MyMath::Multiply(CG2::Engine::MyMath::Multiply(CG2::Engine::MyMath::MakeRoteXMatrix(rotation_.x), CG2::Engine::MyMath::MakeRotateYMatrix(rotation_.y)),
				CG2::Engine::MyMath::MakeRotateZMatrix(rotation_.z))), CG2::Engine::MyMath::MakeTranslateMatrix(position_));
		CG2::Engine::MyMath math;
		const Matrix4x4 normalMatrix = math.Transpose(math.Inverse(world));
		const auto sampleTerrainSurface = [this, &terrainCenter, &halfExtent, &terrainData, &normalMatrix](float x, float z) {
			constexpr float kSampleRadius = 0.5f;
			constexpr float kEpsilon = 0.001f;
			const Sphere probe{ { x, terrainCenter.y, z }, kSampleRadius };
			const std::vector<size_t>& nearby = GetNearbyWorldTriangleIndices(probe);
			float highestY = terrainCenter.y - halfExtent.y;
			CG2::Engine::VertexData surface{};
			surface.position = { x, highestY, z, 1.0f };
			surface.normal = { 0.0f, 1.0f, 0.0f, 0.0f };
			surface.color = { 1.0f, 1.0f, 1.0f, 0.0f };
			for (const size_t index : nearby) {
				if (index >= worldTriangles_.size()) continue;
				const Triangle& triangle = worldTriangles_[index];
				const Vector3& a = triangle.p[0];
				const Vector3& b = triangle.p[1];
				const Vector3& c = triangle.p[2];
				const float denominator = (b.z - c.z) * (a.x - c.x) + (c.x - b.x) * (a.z - c.z);
				if (std::abs(denominator) <= kEpsilon) continue;
				const float weightA = ((b.z - c.z) * (x - c.x) + (c.x - b.x) * (z - c.z)) / denominator;
				const float weightB = ((c.z - a.z) * (x - c.x) + (a.x - c.x) * (z - c.z)) / denominator;
				const float weightC = 1.0f - weightA - weightB;
				if (weightA < -kEpsilon || weightB < -kEpsilon || weightC < -kEpsilon) continue;
				const float height = weightA * a.y + weightB * b.y + weightC * c.y;
				if (height < highestY) continue;
				highestY = height;
				surface.position.y = height;
				const auto& vertices = terrainData.vertices;
				const auto& indices = terrainData.indices;
				const size_t base = index * 3;
				const CG2::Engine::VertexData& v0 = vertices[indices.empty() ? base : indices[base]];
				const CG2::Engine::VertexData& v1 = vertices[indices.empty() ? base + 1 : indices[base + 1]];
				const CG2::Engine::VertexData& v2 = vertices[indices.empty() ? base + 2 : indices[base + 2]];
				surface.texcoord = { weightA * v0.texcoord.x + weightB * v1.texcoord.x + weightC * v2.texcoord.x,
					weightA * v0.texcoord.y + weightB * v1.texcoord.y + weightC * v2.texcoord.y, 0.0f, 0.0f };
				Vector3 normal = { weightA * v0.normal.x + weightB * v1.normal.x + weightC * v2.normal.x,
					weightA * v0.normal.y + weightB * v1.normal.y + weightC * v2.normal.y,
					weightA * v0.normal.z + weightB * v1.normal.z + weightC * v2.normal.z };
				normal = CG2::Engine::MyMath::Normalize(CG2::Engine::MyMath::Transform(normal, normalMatrix));
				surface.normal = { normal.x, normal.y, normal.z, 0.0f };
			}
			return surface;
		};

		constexpr int kSkirtSegmentsPerSide = 64;
		constexpr int kSkirtBands = 8;
		std::vector<CG2::Engine::VertexData> groundTriangles;
		groundTriangles.reserve(kSkirtSegmentsPerSide * 4 * kSkirtBands * 6);
		cameraOnlyGroundTriangles_.clear();
		cameraOnlyGroundTriangles_.reserve(kSkirtSegmentsPerSide * 4 * kSkirtBands * 2);
		const auto addTriangle = [this, &groundTriangles](const CG2::Engine::VertexData& a, const CG2::Engine::VertexData& b, const CG2::Engine::VertexData& c) {
			groundTriangles.push_back(a);
			groundTriangles.push_back(b);
			groundTriangles.push_back(c);
			Triangle cameraTriangle{};
			cameraTriangle.p[0] = { a.position.x, a.position.y, a.position.z };
			cameraTriangle.p[1] = { b.position.x, b.position.y, b.position.z };
			cameraTriangle.p[2] = { c.position.x, c.position.y, c.position.z };
			cameraTriangle.normal = { 0.0f, 1.0f, 0.0f };
			cameraOnlyGroundTriangles_.push_back(cameraTriangle);
		};
		const auto addQuad = [&addTriangle](const CG2::Engine::VertexData& a, const CG2::Engine::VertexData& b,
			const CG2::Engine::VertexData& c, const CG2::Engine::VertexData& d) {
			addTriangle(a, b, c);
			addTriangle(a, c, d);
		};

		const auto buildSide = [&](const Vector3& innerStart, const Vector3& innerEnd,
			const Vector3& sampleStart, const Vector3& sampleEnd,
			const Vector3& outerStart, const Vector3& outerEnd) {
			for (int segment = 0; segment < kSkirtSegmentsPerSide; ++segment) {
				const float t0 = static_cast<float>(segment) / static_cast<float>(kSkirtSegmentsPerSide);
				const float t1 = static_cast<float>(segment + 1) / static_cast<float>(kSkirtSegmentsPerSide);
				auto lerpPoint = [](const Vector3& from, const Vector3& to, float t) {
					return Vector3{ from.x + (to.x - from.x) * t, from.y + (to.y - from.y) * t, from.z + (to.z - from.z) * t };
				};
				Vector3 innerA = lerpPoint(innerStart, innerEnd, t0);
				Vector3 innerB = lerpPoint(innerStart, innerEnd, t1);
				const Vector3 sampleA = lerpPoint(sampleStart, sampleEnd, t0);
				const Vector3 sampleB = lerpPoint(sampleStart, sampleEnd, t1);
				const CG2::Engine::VertexData surfaceA = sampleTerrainSurface(sampleA.x, sampleA.z);
				const CG2::Engine::VertexData surfaceB = sampleTerrainSurface(sampleB.x, sampleB.z);
				Vector3 outerA = lerpPoint(outerStart, outerEnd, t0);
				Vector3 outerB = lerpPoint(outerStart, outerEnd, t1);
				outerA.y = groundOuterY;
				outerB.y = groundOuterY;
				const auto bandVertex = [groundOuterY](const CG2::Engine::VertexData& surface, const Vector3& inner,
					const Vector3& outer, int band) {
					// 最初の80mでゆっくり下り、残りは遠景の平地。巨大な一枚斜面にしない。
					const float dx = outer.x - inner.x;
					const float dz = outer.z - inner.z;
					const float span = (std::max)(1.0f, std::sqrt(dx * dx + dz * dz));
					const float distance = band == kSkirtBands ? span : (std::min)(span, static_cast<float>(band) * 12.0f);
					const float t = distance / span;
					const float fade = (std::min)(1.0f, distance / 80.0f);
					const float smooth = fade * fade * (3.0f - 2.0f * fade);
					CG2::Engine::VertexData vertex = surface;
					vertex.position = { inner.x + dx * t,
						(surface.position.y - 0.15f) * (1.0f - smooth) + groundOuterY * smooth,
						inner.z + dz * t, 1.0f };
					const Vector3 normal = CG2::Engine::MyMath::Normalize(Vector3{ surface.normal.x * (1.0f - smooth),
						surface.normal.y * (1.0f - smooth) + smooth, surface.normal.z * (1.0f - smooth) });
					vertex.normal = { normal.x, normal.y, normal.z, 0.0f };
					vertex.color.w = smooth; // style 7では透明度でなく色・霧の接続量。
					return vertex;
				};
				for (int band = 0; band < kSkirtBands; ++band) {
					addQuad(bandVertex(surfaceA, innerA, outerA, band), bandVertex(surfaceB, innerB, outerB, band),
						bandVertex(surfaceB, innerB, outerB, band + 1), bandVertex(surfaceA, innerA, outerA, band + 1));
				}
			}
		};

		const float sampleHalfWidth = innerHalfWidth;
		const float sampleHalfDepth = innerHalfDepth;
		buildSide(
			{ terrainCenter.x - innerHalfWidth, 0.0f, terrainCenter.z - innerHalfDepth },
			{ terrainCenter.x + innerHalfWidth, 0.0f, terrainCenter.z - innerHalfDepth },
			{ terrainCenter.x - sampleHalfWidth, 0.0f, terrainCenter.z - sampleHalfDepth },
			{ terrainCenter.x + sampleHalfWidth, 0.0f, terrainCenter.z - sampleHalfDepth },
			{ snappedX - apronHalfWidth, 0.0f, snappedZ - apronHalfDepth },
			{ snappedX + apronHalfWidth, 0.0f, snappedZ - apronHalfDepth });
		buildSide(
			{ terrainCenter.x + innerHalfWidth, 0.0f, terrainCenter.z - innerHalfDepth },
			{ terrainCenter.x + innerHalfWidth, 0.0f, terrainCenter.z + innerHalfDepth },
			{ terrainCenter.x + sampleHalfWidth, 0.0f, terrainCenter.z - sampleHalfDepth },
			{ terrainCenter.x + sampleHalfWidth, 0.0f, terrainCenter.z + sampleHalfDepth },
			{ snappedX + apronHalfWidth, 0.0f, snappedZ - apronHalfDepth },
			{ snappedX + apronHalfWidth, 0.0f, snappedZ + apronHalfDepth });
		buildSide(
			{ terrainCenter.x + innerHalfWidth, 0.0f, terrainCenter.z + innerHalfDepth },
			{ terrainCenter.x - innerHalfWidth, 0.0f, terrainCenter.z + innerHalfDepth },
			{ terrainCenter.x + sampleHalfWidth, 0.0f, terrainCenter.z + sampleHalfDepth },
			{ terrainCenter.x - sampleHalfWidth, 0.0f, terrainCenter.z + sampleHalfDepth },
			{ snappedX + apronHalfWidth, 0.0f, snappedZ + apronHalfDepth },
			{ snappedX - apronHalfWidth, 0.0f, snappedZ + apronHalfDepth });
		buildSide(
			{ terrainCenter.x - innerHalfWidth, 0.0f, terrainCenter.z + innerHalfDepth },
			{ terrainCenter.x - innerHalfWidth, 0.0f, terrainCenter.z - innerHalfDepth },
			{ terrainCenter.x - sampleHalfWidth, 0.0f, terrainCenter.z + sampleHalfDepth },
			{ terrainCenter.x - sampleHalfWidth, 0.0f, terrainCenter.z - sampleHalfDepth },
			{ snappedX - apronHalfWidth, 0.0f, snappedZ + apronHalfDepth },
			{ snappedX - apronHalfWidth, 0.0f, snappedZ - apronHalfDepth });
		gapModel->UpdateTrailVertices(groundTriangles, false);
		groundConnectionKey_ = geometryKey;
		groundConnectionY_ = apronY;
		groundConnectionDirty_ = false;
		}
		terrainGapGround_->SetTranslate({ 0.0f, 0.0f, 0.0f });
		terrainGapGround_->SetRotate({ 0.0f, 0.0f, 0.0f });
		terrainGapGround_->SetScale({ 1.0f, 1.0f, 1.0f });
		terrainGapGround_->Update();
		terrainGapGround_->Draw();
		++terrainTilingStats_.drawCalls;
		terrainTilingStats_.drawnTriangles += static_cast<uint64_t>(gapModel->GetModelData().vertices.size() / 3);
	}

    // 遠景ローポリ山並み（Step 4）：当たり判定なしの超ローポリ山をプレイエリア外周に
    // リング配置し、距離フォグで霞んだ遠景シルエットを作る。
    if (farTerrainSettings_.enableDistantMountains) {
        constexpr char kMountainModelName[] = "DistantMountainPeak";
        constexpr size_t kMountainCount = 24;
        constexpr int kMountainSubdivision = 7;
        constexpr uint64_t kMountainTriangles = kMountainSubdivision * 2;
        if (distantMountains_.empty()) {
            if (!CG2::Engine::ModelManager::GetInstance()->FindModel(kMountainModelName)) {
                CG2::Engine::ModelManager::GetInstance()->CreateCylinderModel(kMountainModelName, kMountainSubdivision, 0.08f, 1.0f, 1.0f);
                if (CG2::Engine::Model* mountainModel = CG2::Engine::ModelManager::GetInstance()->FindModel(kMountainModelName)) {
                    mountainModel->SetTextureFilePath("resources/ohirayama_terrain/textures/material_0_baseColor.png");
                    mountainModel->SetEnableLighting(true);
                    mountainModel->SetShininess(0.0f);
                }
            }
            distantMountains_.reserve(kMountainCount);
            for (size_t i = 0; i < kMountainCount; ++i) {
                auto mountain = std::make_unique<CG2::Engine::Object3d>();
                mountain->Initialize(CG2::Engine::Object3dCommon::GetInstance());
                mountain->SetModel(kMountainModelName);
                mountain->SetEnvironmentMapEnabled(false);
				// 地平線の山だけを霞ませ、プレイ領域の地形へは適用しない。
				mountain->SetFogEnabled(true);
                distantMountains_.push_back(std::move(mountain));
            }
        }

        if (CG2::Engine::Model* mountainModel = CG2::Engine::ModelManager::GetInstance()->FindModel(kMountainModelName)) {
            mountainModel->SetColor({
                farTerrainSettings_.mountainTint.x,
                farTerrainSettings_.mountainTint.y,
                farTerrainSettings_.mountainTint.z,
                1.0f
            });
        }

        constexpr float kTwoPi = 6.2831853f;
        for (size_t i = 0; i < distantMountains_.size(); ++i) {
            const float ratio = static_cast<float>(i) / static_cast<float>(kMountainCount);
            const float angle = ratio * kTwoPi + 0.17f * std::sin(static_cast<float>(i) * 2.31f);
            const float radiusVariation = 0.88f + 0.34f * (0.5f + 0.5f * std::sin(static_cast<float>(i) * 1.73f + 0.4f));
            const float heightVariation = 0.65f + 0.70f * (0.5f + 0.5f * std::cos(static_cast<float>(i) * 2.91f + 1.1f));
            const float widthVariation = 0.85f + 0.55f * (0.5f + 0.5f * std::sin(static_cast<float>(i) * 3.47f));

            const float radius = farTerrainSettings_.mountainRingRadius * radiusVariation;
            const float peakHeight = farTerrainSettings_.mountainPeakHeight * heightVariation;
            const float baseRadiusX = peakHeight * 1.65f * widthVariation;
            const float baseRadiusZ = peakHeight * 1.45f * (1.2f - 0.2f * widthVariation);
            // 円錐モデルの底面はローカルY=0にある。湖面へ十分めり込ませることで、
            // 遠景山の底からスカイボックスが見える隙間をなくす。
            const float mountainBaseSink = (std::max)(10.0f, peakHeight * 0.15f);
            const Vector3 mountainPos = {
                terrainCenter.x + std::cos(angle) * radius,
                apronY - mountainBaseSink,
                terrainCenter.z + std::sin(angle) * radius
            };
            const float boundRadius = (std::max)(peakHeight, (std::max)(baseRadiusX, baseRadiusZ));
            const Sphere mountainSphere{ { mountainPos.x, mountainPos.y + peakHeight * 0.5f, mountainPos.z }, boundRadius };
            if (CG2::Engine::MyMath::IsInFrustum(mountainSphere, frustumPlanes)) {
                auto& mountain = distantMountains_[i];
                mountain->SetTranslate(mountainPos);
                mountain->SetRotate({ 0.0f, angle + 0.5f, 0.0f });
                mountain->SetScale({ baseRadiusX, peakHeight, baseRadiusZ });
                mountain->Update();
                mountain->Draw();
                ++terrainTilingStats_.drawCalls;
                terrainTilingStats_.drawnTriangles += kMountainTriangles;
            }
        }
    }

    const Sphere terrainSphere{ terrainCenter, CG2::Engine::MyMath::Length(halfExtent) };
    if (CG2::Engine::MyMath::IsInFrustum(terrainSphere, frustumPlanes)) {
        object_->Draw();
        ++terrainTilingStats_.drawCalls;
        ++terrainTilingStats_.highDetailDrawCalls;
        terrainTilingStats_.drawnTriangles += terrainTriangles;
    }

	if (farTerrainSettings_.debugWireframe) {
		constexpr char kFarTerrainDebugModelName[] = "TerrainFarFieldDebugWire";
		if (!farTerrainDebugLines_) {
			CG2::Engine::ModelManager::GetInstance()->CreateLineModel(kFarTerrainDebugModelName);
			farTerrainDebugLines_ = std::make_unique<CG2::Engine::Object3d>();
			farTerrainDebugLines_->Initialize(CG2::Engine::Object3dCommon::GetInstance());
			farTerrainDebugLines_->SetModel(kFarTerrainDebugModelName);
		}

		if (CG2::Engine::Model* debugModel = farTerrainDebugLines_->GetModel()) {
			std::vector<CG2::Engine::VertexData> lines;
			lines.reserve(8 * 2 + 4 * 2 + 48 * 2);
			const auto addLine = [&lines](const Vector3& from, const Vector3& to, const Vector4& color) {
				CG2::Engine::VertexData first{};
				CG2::Engine::VertexData second{};
				first.position = { from.x, from.y, from.z, 1.0f };
				second.position = { to.x, to.y, to.z, 1.0f };
				first.color = color;
				second.color = color;
				lines.push_back(first);
				lines.push_back(second);
			};
			const auto addRectangle = [&addLine](float centerX, float centerZ, float halfWidth, float halfDepth,
				float height, const Vector4& color) {
				const Vector3 p0{ centerX - halfWidth, height, centerZ - halfDepth };
				const Vector3 p1{ centerX + halfWidth, height, centerZ - halfDepth };
				const Vector3 p2{ centerX + halfWidth, height, centerZ + halfDepth };
				const Vector3 p3{ centerX - halfWidth, height, centerZ + halfDepth };
				addLine(p0, p1, color); addLine(p1, p2, color);
				addLine(p2, p3, color); addLine(p3, p0, color);
			};

			// 地形境界は少し高く描き、地面に埋もれず位置のずれを確認できるようにする。
			addRectangle(terrainCenter.x, terrainCenter.z, halfExtent.x, halfExtent.z,
				terrainCenter.y + halfExtent.y + 2.0f, { 1.0f, 0.85f, 0.10f, 1.0f });
			// 湖面の外周。山リングより十分外側まで届いていることを確認するための線。
			addRectangle(snappedX, snappedZ, apronHalfWidth, apronHalfDepth,
				apronY + 1.0f, { 0.10f, 0.75f, 1.0f, 1.0f });
			// 遠景山の基準リング。
			constexpr float kDebugTwoPi = 6.2831853f;
			constexpr int kRingSegments = 48;
			for (int segment = 0; segment < kRingSegments; ++segment) {
				const float startAngle = kDebugTwoPi * static_cast<float>(segment) / static_cast<float>(kRingSegments);
				const float endAngle = kDebugTwoPi * static_cast<float>(segment + 1) / static_cast<float>(kRingSegments);
				const Vector3 from{ terrainCenter.x + std::cos(startAngle) * farTerrainSettings_.mountainRingRadius,
					apronY + 2.0f, terrainCenter.z + std::sin(startAngle) * farTerrainSettings_.mountainRingRadius };
				const Vector3 to{ terrainCenter.x + std::cos(endAngle) * farTerrainSettings_.mountainRingRadius,
					apronY + 2.0f, terrainCenter.z + std::sin(endAngle) * farTerrainSettings_.mountainRingRadius };
				addLine(from, to, { 0.92f, 0.20f, 1.0f, 1.0f });
			}
			debugModel->UpdateLineVertices(lines);
			farTerrainDebugLines_->SetTranslate({ 0.0f, 0.0f, 0.0f });
			farTerrainDebugLines_->SetRotate({ 0.0f, 0.0f, 0.0f });
			farTerrainDebugLines_->SetScale({ 1.0f, 1.0f, 1.0f });
			farTerrainDebugLines_->Update();
			farTerrainDebugLines_->Draw();
		}
	}

    const auto end = std::chrono::steady_clock::now();
    terrainTilingStats_.updateMilliseconds =
        std::chrono::duration<float, std::milli>(end - start).count();
}

OBB Obstacle::GetOBB() const {
    OBB obb;
    obb.center = position_;
    obb.orientations[0] = { 1.0f, 0.0f, 0.0f };
    obb.orientations[1] = { 0.0f, 1.0f, 0.0f };
    obb.orientations[2] = { 0.0f, 0.0f, 1.0f };
    obb.size = GetWorldHalfExtents();

    if (object_ && object_->GetModel()) {
        Vector3 localCenter = object_->GetModel()->GetBoundsCenter();
        Vector3 scaledCenter = { 
            (localCenter.x + collisionOffset_.x) * scale_.x, 
            (localCenter.y + collisionOffset_.y) * scale_.y, 
            (localCenter.z + collisionOffset_.z) * scale_.z 
        };
        Vector3 rotatedCenter = CG2::Engine::MyMath::Transform(scaledCenter, CG2::Engine::MyMath::Multiply(CG2::Engine::MyMath::MakeRoteXMatrix(rotation_.x), CG2::Engine::MyMath::Multiply(CG2::Engine::MyMath::MakeRotateYMatrix(rotation_.y), CG2::Engine::MyMath::MakeRotateZMatrix(rotation_.z))));
        obb.center = { position_.x + rotatedCenter.x, position_.y + rotatedCenter.y, position_.z + rotatedCenter.z };

        Matrix4x4 rotMat = CG2::Engine::MyMath::Multiply(CG2::Engine::MyMath::MakeRoteXMatrix(rotation_.x), CG2::Engine::MyMath::Multiply(CG2::Engine::MyMath::MakeRotateYMatrix(rotation_.y), CG2::Engine::MyMath::MakeRotateZMatrix(rotation_.z)));
        obb.orientations[0] = { rotMat.m[0][0], rotMat.m[0][1], rotMat.m[0][2] };
        obb.orientations[1] = { rotMat.m[1][0], rotMat.m[1][1], rotMat.m[1][2] };
        obb.orientations[2] = { rotMat.m[2][0], rotMat.m[2][1], rotMat.m[2][2] };
    }
    return obb;
}

const std::vector<size_t>& Obstacle::GetNearbyWorldTriangleIndices(const Sphere& sphere) const {
    if (!hasMeshTriangleGrid_) {
        return allTriangleIndices_;
    }

    const float extentX = meshGridMax_.x - meshGridMin_.x;
    const float extentZ = meshGridMax_.z - meshGridMin_.z;
    const float sphereMinX = sphere.center.x - sphere.radius;
    const float sphereMaxX = sphere.center.x + sphere.radius;
    const float sphereMinZ = sphere.center.z - sphere.radius;
    const float sphereMaxZ = sphere.center.z + sphere.radius;

    nearbyTriangleIndices_.clear();
    if (sphereMaxX < meshGridMin_.x || sphereMinX > meshGridMax_.x ||
        sphereMaxZ < meshGridMin_.z || sphereMinZ > meshGridMax_.z) {
        return nearbyTriangleIndices_;
    }

    const auto toCell = [](float coordinate, float minimum, float extent) {
        const float normalized = (coordinate - minimum) / extent;
        return std::clamp(static_cast<int>(std::floor(normalized * kMeshGridDimension)), 0, kMeshGridDimension - 1);
    };
    const int minCellX = toCell(sphereMinX, meshGridMin_.x, extentX);
    const int maxCellX = toCell(sphereMaxX, meshGridMin_.x, extentX);
    const int minCellZ = toCell(sphereMinZ, meshGridMin_.z, extentZ);
    const int maxCellZ = toCell(sphereMaxZ, meshGridMin_.z, extentZ);

    for (int cellZ = minCellZ; cellZ <= maxCellZ; ++cellZ) {
        for (int cellX = minCellX; cellX <= maxCellX; ++cellX) {
            const auto& cellTriangles = meshTriangleGrid_[static_cast<size_t>(cellZ * kMeshGridDimension + cellX)];
            nearbyTriangleIndices_.insert(nearbyTriangleIndices_.end(), cellTriangles.begin(), cellTriangles.end());
        }
    }
    return nearbyTriangleIndices_;
}

void Obstacle::UpdateMeshCollider() {
    if (!useMeshCollider_) return;
    
    if (prevPosition_.x == position_.x && prevPosition_.y == position_.y && prevPosition_.z == position_.z &&
        prevRotation_.x == rotation_.x && prevRotation_.y == rotation_.y && prevRotation_.z == rotation_.z &&
        prevScale_.x == scale_.x && prevScale_.y == scale_.y && prevScale_.z == scale_.z && 
        !worldTriangles_.empty()) {
        return;
    }

    worldTriangles_.clear();
    if (!object_ || !object_->GetModel()) return;
    
    const auto& modelData = object_->GetModel()->GetModelData();
    if (modelData.vertices.empty()) return;

    Matrix4x4 rotMat = CG2::Engine::MyMath::Multiply(CG2::Engine::MyMath::Multiply(CG2::Engine::MyMath::MakeRoteXMatrix(rotation_.x), CG2::Engine::MyMath::MakeRotateYMatrix(rotation_.y)), CG2::Engine::MyMath::MakeRotateZMatrix(rotation_.z));
    Matrix4x4 worldMatrix = CG2::Engine::MyMath::Multiply(CG2::Engine::MyMath::Multiply(CG2::Engine::MyMath::MkeScaleMatrix(scale_), rotMat), CG2::Engine::MyMath::MakeTranslateMatrix(position_));

    auto getTransformedPos = [&](const Vector4& localPos) -> Vector3 {
        Vector3 v = { localPos.x, localPos.y, localPos.z };
        return CG2::Engine::MyMath::Transform(v, worldMatrix);
    };

    // OBJ は左手系へ変換する際に X 座標だけを反転しているため、面の頂点順から
    // 再計算した法線がモデル法線と逆向きになる場合がある。接触判定用法線を
    // 頂点法線と同じ半球へ揃え、地表を裏面として扱わないようにする。
    auto alignNormalToVertexNormals = [&](Triangle& triangle, const CG2::Engine::VertexData& v0, const CG2::Engine::VertexData& v1, const CG2::Engine::VertexData& v2) {
        Vector3 localNormal = {
            v0.normal.x + v1.normal.x + v2.normal.x,
            v0.normal.y + v1.normal.y + v2.normal.y,
            v0.normal.z + v1.normal.z + v2.normal.z
        };
        if (CG2::Engine::MyMath::Length(localNormal) <= 0.00001f) {
            return;
        }

        const float safeScaleX = std::abs(scale_.x) > 0.00001f ? scale_.x : 1.0f;
        const float safeScaleY = std::abs(scale_.y) > 0.00001f ? scale_.y : 1.0f;
        const float safeScaleZ = std::abs(scale_.z) > 0.00001f ? scale_.z : 1.0f;
        localNormal = {
            localNormal.x / safeScaleX,
            localNormal.y / safeScaleY,
            localNormal.z / safeScaleZ
        };
        const Vector3 worldVertexNormal = CG2::Engine::MyMath::Normalize(CG2::Engine::MyMath::Transform(localNormal, rotMat));
        if (CG2::Engine::MyMath::Dot(triangle.normal, worldVertexNormal) < 0.0f) {
            triangle.normal = CG2::Engine::MyMath::Multiply(-1.0f, triangle.normal);
        }
    };

    if (!modelData.indices.empty()) {
        for (size_t i = 0; i < modelData.indices.size(); i += 3) {
            const CG2::Engine::VertexData& v0 = modelData.vertices[modelData.indices[i]];
            const CG2::Engine::VertexData& v1 = modelData.vertices[modelData.indices[i + 1]];
            const CG2::Engine::VertexData& v2 = modelData.vertices[modelData.indices[i + 2]];
            Triangle t;
            t.p[0] = getTransformedPos(v0.position);
            t.p[1] = getTransformedPos(v1.position);
            t.p[2] = getTransformedPos(v2.position);
            Vector3 edge1 = CG2::Engine::MyMath::Subtract(t.p[1], t.p[0]);
            Vector3 edge2 = CG2::Engine::MyMath::Subtract(t.p[2], t.p[0]);
            t.normal = CG2::Engine::MyMath::Normalize(CG2::Engine::MyMath::Cross(edge1, edge2));
            alignNormalToVertexNormals(t, v0, v1, v2);
            worldTriangles_.push_back(t);
        }
    } else {
        for (size_t i = 0; i < modelData.vertices.size(); i += 3) {
            if (i + 2 >= modelData.vertices.size()) break;
            const CG2::Engine::VertexData& vertex0 = modelData.vertices[i];
            const CG2::Engine::VertexData& vertex1 = modelData.vertices[i + 1];
            const CG2::Engine::VertexData& vertex2 = modelData.vertices[i + 2];
            Triangle t;
            t.p[0] = getTransformedPos(vertex0.position);
            t.p[1] = getTransformedPos(vertex1.position);
            t.p[2] = getTransformedPos(vertex2.position);
            Vector3 edge1 = CG2::Engine::MyMath::Subtract(t.p[1], t.p[0]);
            Vector3 edge2 = CG2::Engine::MyMath::Subtract(t.p[2], t.p[0]);
            t.normal = CG2::Engine::MyMath::Normalize(CG2::Engine::MyMath::Cross(edge1, edge2));
            alignNormalToVertexNormals(t, vertex0, vertex1, vertex2);
            worldTriangles_.push_back(t);
        }
    }
    
    RebuildMeshTriangleGrid();
    prevPosition_ = position_;
    prevRotation_ = rotation_;
    prevScale_ = scale_;
}

void Obstacle::RebuildMeshTriangleGrid() {
	groundConnectionDirty_ = true;
    for (auto& cell : meshTriangleGrid_) {
        cell.clear();
    }
    allTriangleIndices_.resize(worldTriangles_.size());
    std::iota(allTriangleIndices_.begin(), allTriangleIndices_.end(), size_t{ 0 });
    nearbyTriangleIndices_.clear();
    hasMeshTriangleGrid_ = false;
    if (worldTriangles_.empty()) {
        return;
    }

    meshGridMin_ = worldTriangles_[0].p[0];
    meshGridMax_ = worldTriangles_[0].p[0];
    for (const Triangle& triangle : worldTriangles_) {
        for (const Vector3& point : triangle.p) {
            meshGridMin_.x = (std::min)(meshGridMin_.x, point.x);
            meshGridMin_.z = (std::min)(meshGridMin_.z, point.z);
            meshGridMax_.x = (std::max)(meshGridMax_.x, point.x);
            meshGridMax_.z = (std::max)(meshGridMax_.z, point.z);
        }
    }

    const float extentX = meshGridMax_.x - meshGridMin_.x;
    const float extentZ = meshGridMax_.z - meshGridMin_.z;
    if (extentX <= 0.0001f || extentZ <= 0.0001f) {
        return;
    }

    const auto toCell = [](float coordinate, float minimum, float extent) {
        const float normalized = (coordinate - minimum) / extent;
        return std::clamp(static_cast<int>(std::floor(normalized * kMeshGridDimension)), 0, kMeshGridDimension - 1);
    };
    for (size_t index = 0; index < worldTriangles_.size(); ++index) {
        const Triangle& triangle = worldTriangles_[index];
        float minX = triangle.p[0].x;
        float maxX = triangle.p[0].x;
        float minZ = triangle.p[0].z;
        float maxZ = triangle.p[0].z;
        for (int pointIndex = 1; pointIndex < 3; ++pointIndex) {
            minX = (std::min)(minX, triangle.p[pointIndex].x);
            maxX = (std::max)(maxX, triangle.p[pointIndex].x);
            minZ = (std::min)(minZ, triangle.p[pointIndex].z);
            maxZ = (std::max)(maxZ, triangle.p[pointIndex].z);
        }
        const int minCellX = toCell(minX, meshGridMin_.x, extentX);
        const int maxCellX = toCell(maxX, meshGridMin_.x, extentX);
        const int minCellZ = toCell(minZ, meshGridMin_.z, extentZ);
        const int maxCellZ = toCell(maxZ, meshGridMin_.z, extentZ);
        for (int cellZ = minCellZ; cellZ <= maxCellZ; ++cellZ) {
            for (int cellX = minCellX; cellX <= maxCellX; ++cellX) {
                meshTriangleGrid_[static_cast<size_t>(cellZ * kMeshGridDimension + cellX)].push_back(index);
            }
        }
    }
    hasMeshTriangleGrid_ = true;
}

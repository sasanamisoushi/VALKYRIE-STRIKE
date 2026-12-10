#pragma once
#include "3D/Object3d.h"
#include "engine/math/MyMath.h"
#include <array>
#include <memory>
#include <string>
#include <vector>

class Obstacle {
public:
	struct TerrainTilingStats {
		uint32_t drawCalls = 0;
		uint32_t highDetailDrawCalls = 0;
		uint64_t drawnTriangles = 0;
		uint64_t legacyNineTileTriangles = 0;
		float updateMilliseconds = 0.0f;
	};

	struct FarTerrainSettings {
		// 中央地形の最下端より少し下へ沈め、地形端の下に空の穴を作らない。
		float apronHeightOffset = -3.0f;
		float apronExtentMultiplier = 12.0f;
		float apronUvTiling = 48.0f;
		Vector3 apronTint = { 0.56f, 0.62f, 0.50f };
		bool apronLakeEnabled = true;
		float apronWaveSpeed = 0.32f;
		bool enableDistantMountains = true;
		float mountainRingRadius = 760.0f;
		float mountainPeakHeight = 130.0f;
		Vector3 mountainTint = { 0.50f, 0.58f, 0.52f };
		bool debugWireframe = false;
	};

    // 初期化
    void Initialize(const std::string& modelName, const Vector3& position, const Vector3& rotation = {0.0f, 0.0f, 0.0f}, const Vector3& scale = {1.0f, 1.0f, 1.0f});

    // 更新
    void Update();

    // 描画
    void Draw();

    // 地形だけをプレイヤー周辺へ循環配置して描画する。複製は見た目専用で、
    // 既存の地形コライダーやステージ境界には一切影響しない。
    void DrawTiledTerrain(const Vector3& focusPosition, const Vector4 frustumPlanes[6]);

    // ゲッター
    Vector3 GetPosition() const { return position_; }
    Vector3 GetRotation() const { return rotation_; }
    Vector3 GetScale() const { return scale_; }
    bool IsStageBounds() const { return isStageBounds_; }
    bool IsTerrainModel() const { return isTerrainModel_; }
	static TerrainTilingStats GetTerrainTilingStats();
	static const FarTerrainSettings& GetFarTerrainSettings();
	static void SetFarTerrainSettings(const FarTerrainSettings& settings);
    Vector3 GetCollisionOffset() const { return collisionOffset_; }
    Vector3 GetCollisionScale() const { return collisionScale_; }
    bool IsCollisionEnabled() const { return isCollisionEnabled_; }
    bool IsUseMeshCollider() const { return useMeshCollider_; }

    // モデルの頂点からワールド座標系の三角形リストを生成して返す（キャッシュ版）
    const std::vector<Triangle>& GetWorldTriangles() const { return worldTriangles_; }
	// 描画専用の外周地面。プレイヤー当たり判定には使わず、カメラだけが貫通しないようにする。
	const std::vector<Triangle>& GetCameraOnlyGroundTriangles() const { return cameraOnlyGroundTriangles_; }
    const std::vector<size_t>& GetNearbyWorldTriangleIndices(const Sphere& sphere) const;
    Vector3 GetWorldHalfExtents() const {
        auto absf = [](float value) { return value < 0.0f ? -value : value; };
        Vector3 absScale = { absf(scale_.x * collisionScale_.x), absf(scale_.y * collisionScale_.y), absf(scale_.z * collisionScale_.z) };

        if (!isStageBounds_ && object_ && object_->GetModel()) {
            Vector3 localHalf = object_->GetModel()->GetHalfExtents();
            return { localHalf.x * absScale.x, localHalf.y * absScale.y, localHalf.z * absScale.z };
        }
        return absScale;
    }

    // 当たり判定用のOBBを取得
    OBB GetOBB() const;

    // セッター
    void SetPosition(const Vector3& position) { position_ = position; }
    void SetRotation(const Vector3& rotation) { rotation_ = rotation; }
    void SetScale(const Vector3& scale) { scale_ = scale; }
    void SetStageBounds(bool isStageBounds) { isStageBounds_ = isStageBounds; }
    void SetCollisionOffset(const Vector3& offset) { collisionOffset_ = offset; }
    void SetCollisionScale(const Vector3& scale) { collisionScale_ = scale; }
    void SetCollisionEnabled(bool enabled) { isCollisionEnabled_ = enabled; }
    void SetUseMeshCollider(bool use) { useMeshCollider_ = use; }

private:
    std::unique_ptr<CG2::Engine::Object3d> object_;
	std::unique_ptr<CG2::Engine::Object3d> farTerrainApron_;
	// 中央地形と外周山の間を実ポリゴンでつなぐ、当たり判定なしの地面リング。
	std::unique_ptr<CG2::Engine::Object3d> terrainGapGround_;
	std::vector<std::unique_ptr<CG2::Engine::Object3d>> distantMountains_;
	std::unique_ptr<CG2::Engine::Object3d> farTerrainDebugLines_;
	float farTerrainVisualTime_ = 0.0f;
    std::string modelName_;
    Vector3 position_ = { 0.0f, 0.0f, 0.0f };
    Vector3 rotation_ = { 0.0f, 0.0f, 0.0f };
    Vector3 scale_ = { 1.0f, 1.0f, 1.0f };
    Vector3 collisionOffset_ = { 0.0f, 0.0f, 0.0f };
    Vector3 collisionScale_ = { 1.0f, 1.0f, 1.0f };
    bool isStageBounds_ = false;
    bool isTerrainModel_ = false;
	static TerrainTilingStats terrainTilingStats_;
	static FarTerrainSettings farTerrainSettings_;
    bool isCollisionEnabled_ = true;
    bool useMeshCollider_ = false;

    // メッシュコライダー用キャッシュ
    std::vector<Triangle> worldTriangles_;
	std::vector<Triangle> cameraOnlyGroundTriangles_;
	std::array<float, 13> groundConnectionKey_{};
	float groundConnectionY_ = 0.0f;
	bool groundConnectionDirty_ = true;
    // 高密度な地形でも近傍検索が十分に絞り込まれるよう、32 x 32 の空間グリッドを使う。
    static constexpr int kMeshGridDimension = 32;
    std::array<std::vector<size_t>, kMeshGridDimension * kMeshGridDimension> meshTriangleGrid_;
    std::vector<size_t> allTriangleIndices_;
    mutable std::vector<size_t> nearbyTriangleIndices_;
    Vector3 meshGridMin_ = { 0.0f, 0.0f, 0.0f };
    Vector3 meshGridMax_ = { 0.0f, 0.0f, 0.0f };
    bool hasMeshTriangleGrid_ = false;
    Vector3 prevPosition_ = { 0,0,0 };
    Vector3 prevRotation_ = { 0,0,0 };
    Vector3 prevScale_ = { 0,0,0 };

    void UpdateMeshCollider();
    void RebuildMeshTriangleGrid();
};

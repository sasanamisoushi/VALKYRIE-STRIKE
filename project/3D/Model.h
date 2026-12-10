#pragma once
#include "ModelCommon.h"
#include "MyMath.h"
#include "engine/Resource/TextureManager.h"
#include <memory>
#include <optional>
#include <map>
#include <cstdint>
#include <string>
#include <vector>
#include "engine/Camera/Camera.h"

struct aiNode;

namespace CG2::Engine {


struct VertexData {
	Vector4 position;
	Vector4 texcoord;
	Vector4 normal;
	Vector4 color;
	float weight[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	int32_t index[4] = { 0, 0, 0, 0 };
};

struct VertexWeightData {
	float weight;
	uint32_t vertexIndex;
};

struct JointWeightData {
	Matrix4x4 inverseBindMatrix;
	std::vector<VertexWeightData> vertexWeights;
};

struct WellKnownPalette {
	Matrix4x4 skeletonSpaceMatrix;
};

struct SkinningInformation {
	uint32_t numVertices;
	uint32_t numBones;
	uint32_t padding[62];
};

struct Skeleton;
struct ModelData;

class SkinCluster {
public:
	SkinCluster() = default;
	~SkinCluster();
	SkinCluster(const SkinCluster&) = delete;
	SkinCluster& operator=(const SkinCluster&) = delete;
	SkinCluster(SkinCluster&& other) noexcept;
	SkinCluster& operator=(SkinCluster&& other) noexcept;

	static SkinCluster Create(const ModelData& modelData, const Skeleton& skeleton, ModelCommon* modelCommon, ID3D12Resource* inputVertexResource, ID3D12Resource* vertexResource);
	void UpdatePose(const Skeleton& skeleton);
	bool Dispatch();
	bool IsValid() const { return isValid_; }
	D3D12_GPU_VIRTUAL_ADDRESS GetPaletteAddress() const { return isValid_ ? paletteAddress_ : 0; }

private:
	ModelCommon* modelCommon_ = nullptr;
	Microsoft::WRL::ComPtr<ID3D12Resource> outputVertexResource_;
	uint32_t vertexCount_ = 0;
	std::vector<Matrix4x4> inverseBindMatrices_;
	Microsoft::WRL::ComPtr<ID3D12Resource> paletteResource_;
	WellKnownPalette* mappedPalette_ = nullptr;
	D3D12_GPU_VIRTUAL_ADDRESS paletteAddress_ = 0;

	// GPU Skinning用
	Microsoft::WRL::ComPtr<ID3D12Resource> skinningInfoResource_;
	SkinningInformation* mappedSkinningInfo_ = nullptr;

	// 入力頂点SRV、出力頂点UAV
	uint32_t srvIndexInputVertex_ = UINT32_MAX;
	uint32_t srvIndexPalette_ = UINT32_MAX;
	uint32_t uavIndexOutputVertex_ = UINT32_MAX;

	std::vector<int32_t> boneIndexToJointIndex_; // モデルのボーンIndexからSkeletonのJointIndexへのマッピング
	bool isValid_ = false;
	bool isUpdated_ = false; // フレーム内更新フラグ
	void ReleaseDescriptorIndices() noexcept;
};

struct MaterialData {
	std::string textureFilePath;
	uint32_t textureIndex = 0;
	float alphaReference = 0.0f;
	Vector4 color = { 1.0f, 1.0f, 1.0f, 1.0f };
};

struct Node {
	QuaternionTransform transform;
	Matrix4x4 localMatrix;
	std::string name;
	std::vector<Node> children;
};

struct Joint {
    QuaternionTransform transform; // Transform情報
    Matrix4x4 localMatrix; // localMatrix
    Matrix4x4 skeletonSpaceMatrix; // skeletonSpaceでの変換行列
    std::string name; // 名前
    std::vector<int32_t> children; // 子JointのIndexのリスト。いなければ空
    int32_t index; // 自身のIndex
    std::optional<int32_t> parent; // 親JointのIndex。いなければnull
};

struct Skeleton {
    int32_t root; // RootJointのIndex
    std::map<std::string, int32_t> jointMap; // Joint名とIndexとの辞書
    std::vector<Joint> joints; // 所属しているジョイント
};

Skeleton CreateSkeleton(const Node& rootNode);
void Update(Skeleton& skeleton);

struct ModelData {
	std::vector<VertexData>vertices;
	std::vector<uint32_t> indices;
	MaterialData material;
	Node rootNode;
	std::map<std::string, JointWeightData> skinClusterData; // スキニング用のデータ
	std::vector<std::string> boneNames; // ボーンIndex順のジョイント名
	bool isSkinned = false; // スキニングモデルかどうか
	bool isLine = false; // ラインプリミティブかどうか
	bool isStrip = false; // ストリップ（帯）描画フラグ
};

struct Material {
	Vector4 color;
	int32_t enableLighting;
	// 背面を描くときに法線を反転して照らす。薄い曲面シールド専用の設定。
	int32_t doubleSidedLighting;
	float padding[2];
	Matrix4x4 uvTransform;
	float shininess;
	float alphaReference;
	// 0 のときは従来どおり。正の値なら、薄いエネルギー面に縁発光を加える。
	float fresnelExponent;
	float fresnelIntensity;
	// 0 のときは無効。正の値なら、画像を使わずに走査線・六角格子・揺らぎの膜模様を加える。
	float proceduralEnergyTime;
	float proceduralEnergyIntensity;
	float proceduralEnergyCellScale;
	int32_t proceduralEnergyEffects;
	// 0: 縦方向に流れる従来の走査線、1: 面の中心から広がる円状の走査波。
	int32_t proceduralEnergyScanStyle;
	// 円状走査の共通発生源。各シールド面のUV中心ではなく、ボス中央から波を出せる。
	Vector3 proceduralEnergyCenter;
	float proceduralEnergyPadding;
};

class Model {
public:

	//初期化
	void Initialize(ModelCommon *modelCommon,const std::string& directorypath,const std::string& filename);

	//描画
	void Draw();

	//頂点データ作成
	void CreateVertexData();

	//インデックスデータ作成
	void CreateIndexData();

	//マテリアルデータ作成
	void CreateMaterialData();

	//.mtlファイルの読み込み
	static MaterialData LoadMaterialTemplateFile(const std::string &directoryPath, const std::string &filename);

	// Nodeの読み取り
	static Node ReadNode(aiNode* node);
	
	// GLTF等からノード階層のみを読み取る
	static Node LoadNodeHierarchy(const std::string& directoryPath, const std::string& filename);

	//.objファイルの読み取り
	static ModelData LoadObjFile(const std::string &directoryPath, const std::string &filename);

	// .gltf等のメッシュ読み取り (Assimpを使用)
	static ModelData LoadGltfFile(const std::string &directoryPath, const std::string &filename);

	// 球の初期化
	void InitializeSphere(ModelCommon *modelCommon, int subdivision);

	// 平面の初期化
	void InitializePlane(ModelCommon *modelCommon);

	// ボックスの初期化
	void InitializeBox(ModelCommon *modelCommon);

	// リングの初期化
	void InitializeRing(ModelCommon *modelCommon, int subdivision = 32, float outerRadius = 1.0f, float innerRadius = 0.5f,
		bool isUvHorizontal = true, const Vector4& innerColor = { 1.0f, 1.0f, 1.0f, 1.0f }, const Vector4& outerColor = { 1.0f, 1.0f, 1.0f, 1.0f },
		float startAngleDegree = 0.0f, float endAngleDegree = 360.0f, float fadeAngleDegree = 0.0f);

	// 円柱（Cylinder）の初期化（拡張版）
	void InitializeCylinder(ModelCommon *modelCommon,
		int subdivision = 32,
		int verticalSubdivision = 1,
		float topRadiusX = 1.0f, float topRadiusZ = 1.0f,
		float bottomRadiusX = 1.0f, float bottomRadiusZ = 1.0f,
		float height = 3.0f,
		const Vector4& topColor = { 1.0f, 1.0f, 1.0f, 1.0f },
		const Vector4& bottomColor = { 1.0f, 1.0f, 1.0f, 1.0f },
		float startAngleDegree = 0.0f, float endAngleDegree = 360.0f,
		bool isUvFlipped = false);

	// 内側・外側・端面を持つ、厚み付きの円弧シェルを生成する。
	void InitializeCylinderShell(ModelCommon* modelCommon,
		int subdivision, int verticalSubdivision, float radius, float height, float thickness,
		float startAngleDegree, float endAngleDegree);

	// ラインの初期化
	void InitializeLine(ModelCommon *modelCommon);
	void UpdateLineVertices(const std::vector<VertexData>& lines);

	void SetUvTransform(const Matrix4x4& transform) {
		if (materialData) {
			materialData->uvTransform = transform;
		}
	}

	void SetTextureFilePath(const std::string& path) {
		textureFilePath_ = path;
		modelData.material.textureFilePath = path;
		CG2::Engine::TextureManager::GetInstance()->LoadTexture(path);
		modelData.material.textureIndex = CG2::Engine::TextureManager::GetInstance()->GetTextureIndexByFilePath(path);
	}

	void SetAlphaReference(float alphaRef) {
		if (materialData) {
			materialData->alphaReference = alphaRef;
		}
		modelData.material.alphaReference = alphaRef;
	}

	SkinCluster CreateSkinCluster(const Skeleton& skeleton);
	void UpdateSkinCluster(SkinCluster& skinCluster, const Skeleton& skeleton);

	void SetColor(const Vector4& color) {
		if (materialData) {
			materialData->color = color;
		}
	}

	void SetEnableLighting(bool enable) {
		if (materialData) {
			materialData->enableLighting = enable ? 1 : 0;
		}
	}

	// カリングなしで描く曲面について、内側から見た背面にも正しい照明を適用する。
	void SetDoubleSidedLighting(bool enable) {
		if (materialData) {
			materialData->doubleSidedLighting = enable ? 1 : 0;
		}
	}

	// 0以下を指定すると、マテリアルのスペキュラーハイライトを描画しない。
	void SetShininess(float shininess) {
		if (materialData) {
			materialData->shininess = shininess;
		}
	}

	// シールドなど、視線と平行な縁を発光させたい半透明面用。
	// 初期値は 0 のため、既存モデルの見た目には影響しない。
	void SetFresnelEmission(float exponent, float intensity) {
		if (materialData) {
			materialData->fresnelExponent = exponent;
			materialData->fresnelIntensity = intensity;
		}
	}

	// 発光膜用のプロシージャル模様。time は秒、intensity は 0 で無効、cellScale は格子密度。
	void SetProceduralEnergy(float time, float intensity, float cellScale, int32_t effects,
		int32_t scanStyle = 0, Vector3 energyCenter = {}) {
		if (materialData) {
			materialData->proceduralEnergyTime = time;
			materialData->proceduralEnergyIntensity = intensity;
			materialData->proceduralEnergyCellScale = cellScale;
			materialData->proceduralEnergyEffects = effects;
			materialData->proceduralEnergyScanStyle = scanStyle;
			materialData->proceduralEnergyCenter = energyCenter;
		}
	}

	// スキニング
	bool Skinning(SkinCluster& skinCluster);

	const ModelData& GetModelData()const { return modelData; }

	ModelCommon* GetModelCommon() const { return modelCommon_; }

	// トレイル（帯）の初期化と頂点更新関数
	void InitializeTrail(ModelCommon *modelCommon);
	void UpdateTrailVertices(const std::vector<VertexData> &vertices, bool isTriangleStrip = true);

	Vector3 GetHalfExtents() const { return cachedHalfExtents_; }
	Vector3 GetBoundsCenter() const { return cachedBoundsCenter_; }

private:
	void RecalculateBounds();

	ModelCommon *modelCommon_;

	std::unique_ptr<MyMath> math = std::make_unique<MyMath>();

	//Objファイルのデータ
	ModelData modelData;
	Vector3 cachedHalfExtents_ = { 1.0f, 1.0f, 1.0f };
	Vector3 cachedBoundsCenter_ = { 0.0f, 0.0f, 0.0f };

	//バッファリソース
	Microsoft::WRL::ComPtr<ID3D12Resource> vertexResource;
	//スキニング用入力頂点リソース
	Microsoft::WRL::ComPtr<ID3D12Resource> inputVertexResource;
	//バッファリソース内のデータを指すポインタ
	VertexData *vertexData = nullptr;
	//バッファリソースの使い道を補足するバッファビュー
	D3D12_VERTEX_BUFFER_VIEW vertexBufferView;

	//インデックスバッファリソース
	Microsoft::WRL::ComPtr<ID3D12Resource> indexResource;
	//インデックスバッファビュー
	D3D12_INDEX_BUFFER_VIEW indexBufferView{};

	//マテリアルリソース
	Microsoft::WRL::ComPtr<ID3D12Resource> matetialResource;
	//バッファリソース内のデータを指すポイント
	Material *materialData = nullptr;

	// テクスチャファイルパス
	std::string textureFilePath_;

};

} // namespace CG2::Engine

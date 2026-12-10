#pragma once
#include <d3d12.h>
#include <wrl.h>
#include <cstdint>
#include <vector>
#include <random>
#include "engine/Graphics/DirectXCommon.h" 
#include "engine/Graphics/SrvManager.h"
#include "engine/Math/MyMath.h"
#include "engine/Camera/Camera.h"


namespace CG2::Engine {

class ParticleManager {
public://構造体定義
	~ParticleManager();

	//パーティクル1粒のデータ構造 (CPU用)
	struct Particle {
		EulerTransform transform;
		Vector3 velocity;
		float angularVelocity;
		float initialScale;
		float finalScale;
		Vector4 color;
		// 同じ粒子の寿命内で色を変化させるためのパラメータ。
		// 炎から煙への遷移など、別の粒子を発生させずに表現できる。
		Vector4 startColor;
		Vector4 endColor;
		float colorTransitionStart = 0.0f;
		float velocityDrag = 0.0f;
		float upwardAcceleration = 0.0f;
		bool useColorTransition = false;
		float lifeTime;
		float currentTime;
		// CPU描画専用。既存粒子は従来の正方形・自由回転のまま。
		Vector2 aspectScale = { 1.0f, 1.0f };
		bool alignToVelocity = false;
		float cameraFadeDistance = 0.0f;
	};

	// パーティクル1粒のデータ構造 (GPU用)
	struct ParticleCS {
		Vector3 translate;
		Vector3 scale;
		float lifeTime;
		Vector3 velocity;
		float currentTime;
		Vector4 color;
	};

	// 頂点データ（ビルボード用の四角形を作るため）
	struct VertexData {
		Vector4 position;
		Vector2 texcoord;
		Vector3 normal;
	};

	struct ParticleForGPU {
		Matrix4x4 WVP;    // World * View * Projection 行列 (画面上の座標決定用)
		Matrix4x4 World;  // World 行列 (本来の座標やライティング用)
		Vector4 color;    // 色 (フェードアウトさせるためのalpha値含む)
	};

	// カメラデータ (GPU用)
	struct CameraForGPU {
		Matrix4x4 viewProjection;
		Matrix4x4 billboard;
	};

	// GPUエミッターパラメータ
	struct EmitterSphere {
		Vector3 translate; // 位置
		float radius; // 射出半径
		uint32_t count; // 射出数
		float frequency; // 射出間隔
		float frequencyTime; // 射出間隔調整用時間
		uint32_t emit; // 射出許可
	};

	// GPU用PerFrame
	struct PerFrame {
		float time;
		float deltaTime;
	};

	struct ParticleGroup {
		//マテリアルデータ(テクスチャファイルパスとティクスチャ用SRVインデックス)
		std::string textureFilePath;
		uint32_t textureSrvIndex = 0;
		//パーティクルのリスト(std::list<Particle>型)
		std::list<Particle> particle;
		//インスタンシングデータ用SRVインデックス
		uint32_t instancingSrvIndex = UINT32_MAX;
		//インスタンシングリソース
		Microsoft::WRL::ComPtr<ID3D12Resource> instancingResource;
		//インスタンス数
		uint32_t kNumMaxInstance;
		// インスタンシングデータを書き込むためのポインタ
		ParticleForGPU *instancingDataPtr = nullptr;

		// --- GPU Particle 追加分 ---
		Microsoft::WRL::ComPtr<ID3D12Resource> particleResource;
		uint32_t uavIndex = UINT32_MAX;
		uint32_t srvIndex = UINT32_MAX;
		
		Microsoft::WRL::ComPtr<ID3D12Resource> freeListIndexResource;
		uint32_t freeListIndexUavIndex = UINT32_MAX;

		Microsoft::WRL::ComPtr<ID3D12Resource> freeListResource;
		uint32_t freeListUavIndex = UINT32_MAX;

		bool isGpuInitialized = false;
		bool useAlphaBlend = false;
	};

public://メンバ関数

	//初期化
	void Initialize(CG2::Engine::DirectXCommon *dxCommon);

	//更新
	void Update(CG2::Engine::Camera* camera);

	//描画
	void Draw();

	//パーティクルグループの生成
	void CreateParticleGroup(const std::string &name, const std::string &textureFilePath);
	void SetParticleGroupAlphaBlend(const std::string& name, bool enabled);
	// エディタのプレビューを即座に消去・集計するための操作。
	void ClearParticleGroup(const std::string& name);
	std::size_t GetParticleCount(const std::string& name) const;

	void Emit(const std::string &name, const Vector3 &position, uint32_t count, const Vector4 &color,
		float speed = 0.5f, float speedVariance = 0.2f,
		float scale = 0.1f, float scaleVariance = 0.05f,
		float lifeTimeMin = 0.5f, float lifeTimeMax = 1.0f,
		float posVariance = 0.1f);
	// 指定方向を中心に円錐状へ散らす、衝撃波・噴射向けの短命バースト。
	void EmitDirectionalBurst(const std::string &name, const Vector3 &position, const Vector3 &direction,
		uint32_t count, const Vector4 &color, float spreadRadians,
		float speed = 0.5f, float speedVariance = 0.2f,
		float scale = 0.1f, float scaleVariance = 0.05f,
		float lifeTimeMin = 0.5f, float lifeTimeMax = 1.0f,
		float posVariance = 0.1f);
	// 球面上に配置した粒子を中心へ向けて飛ばす、収束・吸い込み演出用のバースト。
	void EmitInwardBurst(const std::string &name, const Vector3& position, uint32_t count,
		const Vector4& color, float innerRadius, float outerRadius,
		float speed, float speedVariance, float scale, float scaleVariance,
		float lifeTimeMin, float lifeTimeMax);

	// 中心に留まり、回転しながら膨らんで消える火球用Plane粒子
	void EmitFireball(const std::string &name, const Vector3 &position, uint32_t count, const Vector4 &color,
		float initialScale = 0.5f, float finalScale = 2.5f,
		float lifeTime = 0.65f, float radius = 0.25f);

	// 小さく発生して大きく膨らみ、上方向へ立ち上りながら薄く消える煙用パーティクル
	void EmitSmoke(const std::string& name, const Vector3& position, uint32_t count, const Vector4& color,
		float initialScale, float finalScale,
		float riseSpeed, float spreadSpeed,
		float lifeTimeMin, float lifeTimeMax,
		float posVariance);

	// 炎色で発生して、減速・上昇しながら煙色へ変化する単一粒子のバースト。
	void EmitFlameToSmoke(const std::string& name, const Vector3& position, uint32_t count,
		const Vector4& flameColor, const Vector4& smokeColor,
		float initialScale, float finalScale,
		float speed, float speedVariance,
		float lifeTimeMin, float lifeTimeMax,
		float posVariance, float transitionStart);

	// 速度・膨張・空気抵抗・重力（上昇加速度）を個別に指定して1粒生成するためのパラメータ。
	struct CustomParticleParams {
		Vector3 position = { 0.0f, 0.0f, 0.0f };
		Vector3 velocity = { 0.0f, 0.0f, 0.0f };
		Vector4 color = { 1.0f, 1.0f, 1.0f, 1.0f };
		float initialScale = 1.0f;
		float finalScale = 1.0f;
		float lifeTime = 1.0f;
		float velocityDrag = 0.0f;
		float upwardAcceleration = 0.0f;
		float angularVelocity = 0.0f;
		float initialRotation = 0.0f;
		Vector2 aspectScale = { 1.0f, 1.0f };
		bool alignToVelocity = false;
		float cameraFadeDistance = 0.0f;
	};

	// 任意の物理パラメータでパーティクルを1粒生成する。
	void EmitCustom(const std::string& name, const CustomParticleParams& params);

	// 編集用設定は値で渡し、GPU内部のタイマーと射出フラグを保護する。
	struct GpuEmitterSettings {
		Vector3 position = { 0.0f, 0.0f, 0.0f };
		float radius = 1.0f;
		int count = 10;
		float frequency = 0.5f;
	};
	bool HasGpuEmitter() const { return emitterDataPtr_ != nullptr; }
	GpuEmitterSettings GetEmitterSettings() const;
	void SetEmitterSettings(const GpuEmitterSettings& settings);
	void RequestGpuInitialize() { requestGpuInitialize_ = true; }

private://メンバ関数
	//パイプライン生成関数
	void CreateRootSignature();
	void CreatePipelineState();
	void ReleaseParticleGroupDescriptors();

private://メンバ変数

	CG2::Engine::DirectXCommon *dxCommon_ = nullptr;


	//ランダムエンジン
	std::mt19937 randomEngine_;

	//頂点リソース
	Microsoft::WRL::ComPtr<ID3D12Resource> vertexResource_;
	//頂点バッファビュー
	D3D12_VERTEX_BUFFER_VIEW vertexBufferView_{};

	//パイプライン関連
	Microsoft::WRL::ComPtr<ID3D12RootSignature> rootSignature_;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> graphicsPipelineState_;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> graphicsPipelineStateCPU_;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> graphicsPipelineStateCPUAlpha_;

	// --- GPU Particle 追加分 ---
	Microsoft::WRL::ComPtr<ID3D12RootSignature> computeRootSignature_;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> computePipelineStateInit_;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> computePipelineStateEmit_;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> computePipelineStateUpdate_;
	void CreateComputeRootSignature();
	void CreateComputePipelineState();

	Microsoft::WRL::ComPtr<ID3D12Resource> cameraResource_;
	CameraForGPU *cameraDataPtr_ = nullptr;

	Microsoft::WRL::ComPtr<ID3D12Resource> emitterResource_;
	EmitterSphere *emitterDataPtr_ = nullptr;

	Microsoft::WRL::ComPtr<ID3D12Resource> perFrameResource_;
	PerFrame *perFrameDataPtr_ = nullptr;

	// --- GPU Particle 操作用 ---
	bool requestGpuInitialize_ = false;

	//パーティクル管理用リスト
	std::list<Particle> particles_;

	//パーティクルグループコンテナ
	std::unordered_map<std::string, ParticleGroup> particleGroups_;
};

} // namespace CG2::Engine


#pragma once
#include <algorithm>
#include <engine/Graphics/DirectXCommon.h>
#include "engine/Camera/Camera.h"

namespace CG2::Engine {

class Object3dCommon {
public:
	struct FogSettings {
		bool enabled = true;
		float start = 420.0f;
		float end = 1650.0f;
		Vector3 color = { 0.68f, 0.78f, 0.88f };
		// 地形の裾野・湖面を霞ませる高さフォグ。bottom 以下で最大、top で消える。
		bool heightEnabled = true;
		float heightBottom = 52.0f;
		float heightTop = 155.0f;
		float heightStrength = 0.78f;
	};

	// シングルトンインスタンスの取得
	static Object3dCommon *GetInstance();

	//初期化
	void Initialize(CG2::Engine::DirectXCommon* dxCommon);

	//共通描画設定
	void SetCommonDrawSettings();
	// UI やワープ演出の上へ 3D 本体を描く設定。深度を参照しないが、色は通常の不透明描画のまま維持する。
	void SetOverlayDrawSettings();

	//エフェクト用描画設定
	void SetEffectDrawSettings();
	// 空間に広がる発光フィールド用。描画先のαを保ち、Game Viewの背景が透けるのを防ぐ。
	void SetAdditiveFieldDrawSettings();

	// 常時見せたい発光用。深度テストを行わず、機体や地形の裏でも光を失わない。
	void SetOverlayEffectDrawSettings();
	// スラスター用。加算合成＋深度テストあり・深度書き込みなし＋背面カリング。
	void SetThrusterDrawSettings();
	// スラスターの短い発光帯用。カメラ正対の三角形ストリップを加算合成する。
	void SetSpeedTrailDrawSettings();
	
	//アルファブレンド（半透明）用描画設定
	void SetAlphaBlendDrawSettings();
	void SetAlphaBlendStripDrawSettings();
	
	void SetLineDrawSettings();

	//シェーダーの読み込み
	void LoadShaders();

	CG2::Engine::DirectXCommon *GetDxCommon()const { return dxCommon_; }

	//setter
	void SetDefaultCamera(CG2::Engine::Camera *camera) { this->defaultCamera = camera; }

	//getter
	CG2::Engine::Camera *GetDefaultCamera()const { return defaultCamera; }

	void SetFogSettings(const FogSettings& settings) {
		fogSettings_.enabled = settings.enabled;
		fogSettings_.start = (std::max)(0.0f, settings.start);
		fogSettings_.end = (std::max)(fogSettings_.start + 1.0f, settings.end);
		fogSettings_.color.x = std::clamp(settings.color.x, 0.0f, 1.0f);
		fogSettings_.color.y = std::clamp(settings.color.y, 0.0f, 1.0f);
		fogSettings_.color.z = std::clamp(settings.color.z, 0.0f, 1.0f);
		fogSettings_.heightEnabled = settings.heightEnabled;
		fogSettings_.heightBottom = settings.heightBottom;
		fogSettings_.heightTop = (std::max)(settings.heightBottom + 1.0f, settings.heightTop);
		fogSettings_.heightStrength = std::clamp(settings.heightStrength, 0.0f, 1.0f);
	}
	const FogSettings& GetFogSettings() const { return fogSettings_; }

private:

	//コンストラクタを隠蔽・コピー禁止にする
	Object3dCommon() = default;
	~Object3dCommon() = default;
	Object3dCommon(const Object3dCommon &) = delete;
	Object3dCommon &operator=(const Object3dCommon &) = delete;

	//ルートシグネチャの作成
	void CreateRootSignature();

	//グラフィックスパイプラインの生成
	void CreateGraphicsPipeline();


	CG2::Engine::DirectXCommon *dxCommon_;

	Microsoft::WRL::ComPtr<ID3D12RootSignature> rootSignature_;

	Microsoft::WRL::ComPtr<ID3D12PipelineState> pipelineState_;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> overlayPipelineState_;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> effectPipelineState_;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> additiveFieldPipelineState_;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> overlayEffectPipelineState_;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> thrusterPipelineState_;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> speedTrailPipelineState_;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> alphaBlendPipelineState_;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> linePipelineState_;

	// Shader blobs
	Microsoft::WRL::ComPtr<IDxcBlob> vertexShaderBlob;
	Microsoft::WRL::ComPtr<IDxcBlob> pixelShaderBlob;
	Microsoft::WRL::ComPtr<IDxcBlob> thrusterPixelShaderBlob;
	Microsoft::WRL::ComPtr<IDxcBlob> speedTrailPixelShaderBlob;

	CG2::Engine::Camera *defaultCamera = nullptr;
	FogSettings fogSettings_{};
};

} // namespace CG2::Engine

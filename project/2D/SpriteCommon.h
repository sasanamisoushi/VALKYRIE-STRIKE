#pragma once
#include "engine/Graphics/DirectXCommon.h"
#include "MyMath.h"



namespace CG2::Engine {

class SpriteCommon {
public:

	static SpriteCommon *GetInstance();

	//初期化
	void Initialize(CG2::Engine::DirectXCommon* dxCommon);

	CG2::Engine::DirectXCommon *GetDxCommon() { return dxCommon_; }

	//共通描画設定
	void SetCommonPipelineState();
	// 発光エフェクト用。描画済みの色へソース色を加算する。
	void SetAdditivePipelineState();

private:

	// コンストラクタを隠蔽・コピー禁止にする
	SpriteCommon() = default;
	~SpriteCommon() = default;
	SpriteCommon(const SpriteCommon &) = delete;
	SpriteCommon &operator=(const SpriteCommon &) = delete;

	//ピクセルシェーダーの読み込み
	void LoadShaders();

	//ルートシグナルチャ
	void CreateRootSignature();

	//グラフィックスパイプライン生成
	void CreateGraphicsPipeline();

	CG2::Engine::DirectXCommon *dxCommon_;


	Microsoft::WRL::ComPtr<ID3D12RootSignature> rootSignature_;

	Microsoft::WRL::ComPtr<ID3D12PipelineState> pipelineState_;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> additivePipelineState_;

	// InputLayout
	D3D12_INPUT_ELEMENT_DESC inputElementDescs_[3] = {};
	D3D12_INPUT_LAYOUT_DESC inputLayoutDesc_{};

	// Shader blobs
	Microsoft::WRL::ComPtr<IDxcBlob> vertexShaderBlob_;
	Microsoft::WRL::ComPtr<IDxcBlob> pixelShaderBlob_;

	//BlendStateの設定
	D3D12_BLEND_DESC blendDesc_{};

	//RasiterzerStateの設定
	D3D12_RASTERIZER_DESC rasterizerDesc_{};
};

} // namespace CG2::Engine

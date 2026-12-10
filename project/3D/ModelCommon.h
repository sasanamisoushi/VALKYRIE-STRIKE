#pragma once
#include "engine/Graphics/DirectXCommon.h"

namespace CG2::Engine {

class ModelCommon {
public:
	//初期化
	void Initialize(CG2::Engine::DirectXCommon *dxCommon);

	CG2::Engine::DirectXCommon *GetDxCommon()const { return dxCommon_; }

	ID3D12RootSignature* GetSkinningRootSignature() const { return skinningRootSignature_.Get(); }
	ID3D12PipelineState* GetSkinningPipelineState() const { return skinningPipelineState_.Get(); }

private:
	CG2::Engine::DirectXCommon *dxCommon_;

	Microsoft::WRL::ComPtr<ID3D12RootSignature> skinningRootSignature_;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> skinningPipelineState_;
};

} // namespace CG2::Engine

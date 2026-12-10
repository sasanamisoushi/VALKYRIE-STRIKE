#pragma once
#include "DirectXCommon.h"
#include <memory>
#include <vector>

namespace CG2::Engine {
//SRV管理
class SrvManager {
public:

	// シングルトンインスタンスの取得
	static SrvManager *GetInstance();

	// 終了処理
	void Finalize();

	//初期化
	void Initialize(CG2::Engine::DirectXCommon *dxCommon);

	// デスクリプタヒープの取得（★追加：これをCG2::Engine::DirectXCommon::PreDrawで使う）
	ID3D12DescriptorHeap *GetDescriptorHeap() const { return descriptorHeap.Get(); }

	uint32_t Allocate();
	// フレーム終了時には GPU 完了待ちを行っているため、シーン破棄時に返された
	// 動的リソース用ディスクリプタは次のシーンで安全に再利用できる。
	void Release(uint32_t index);

	D3D12_CPU_DESCRIPTOR_HANDLE GetCPUDescriptorHandle(uint32_t index);
	D3D12_GPU_DESCRIPTOR_HANDLE GetGPUDescriptorHandle(uint32_t index);

	//SRV生成
	void CreateSRVforTexture2D(uint32_t srvIndex, ID3D12Resource *pResource, DXGI_FORMAT Format, UINT MipLevels);

	//SRV生成
	void CreateSRVforStructuredBuffer(uint32_t srvIndex, ID3D12Resource *pResource, UINT numElements, UINT structureByteStride);

	//UAV生成
	void CreateUAVforStructuredBuffer(uint32_t uavIndex, ID3D12Resource *pResource, UINT numElements, UINT structureByteStride);

	void PreDraw();

	//SRVセットコマンド
	void SetGraphicsRootDescriptorTable(UINT RootParameterIndex, uint32_t srvIndex);

	void SetComputeRootDescriptorTable(UINT RootParameterIndex, uint32_t srvIndex);

	struct ConstructionKey {
	private:
		ConstructionKey() = default;
		friend class SrvManager;
	};
	explicit SrvManager(ConstructionKey) {}
	~SrvManager() = default;


private:

	static std::unique_ptr<SrvManager> instance;

	SrvManager(const SrvManager &) = delete;
	SrvManager &operator=(const SrvManager &) = delete;

	CG2::Engine::DirectXCommon *directXCommon = nullptr;

	//最大SRV数
	static const uint32_t kMaxSRVCount;

	//SRV用のデスクリプタサイズ
	uint32_t descriptorSize;
	//SRV用デスクリプタヒープ
	Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> descriptorHeap;

	//次に使用するSRVインデックス
	uint32_t useIndex = 0;
	// 再利用可能なディスクリプタ番号と、二重解放検出用の使用状態。
	std::vector<uint32_t> freeIndices_;
	std::vector<bool> isAllocated_;

};
}


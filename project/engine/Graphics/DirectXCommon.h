#pragma once
#include <array>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl.h>
#include <string>
#include "WinApp.h"
#include <dxcapi.h>
#include <chrono>

#include "externals/DirectXTex/DirectXTex.h"

namespace CG2::Engine {
class SrvManager;
class DirectXCommon {

public:

	// シングルトンインスタンスの取得
	static DirectXCommon *GetInstance();

	//初期化
	void Initialize(CG2::Engine::WinApp *winApp);

	//デバイスの初期化
	void CreateDevice();

	//コマンド関連の初期化
	void CreateCommand();

	//スワップチェーンの初期化
	void CreateSwapChain();

	//深度バッファの生成
	void DepthBufferGeneration(int32_t width, int32_t height);

	// 深度バッファのSRVを作成する
	void CreateDepthSrv(D3D12_CPU_DESCRIPTOR_HANDLE cpuHandle);
	// 深度バッファの読み書きステートを変更する
	void SetDepthStateToSRV();
	void SetDepthStateToDSV();

	//各種デスクリプタヒープの生成
	void CreateDescriptorHeaps();

	//デスクリプタヒープを生成する
	Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> CreateDescriptorHesp(D3D12_DESCRIPTOR_HEAP_TYPE heapType, UINT numDescriptors, bool shaderVisible);

	//レンダーターゲットビューの初期化
	void CreateRenderTargetView();

	//SRVの指定番号のCPUデスクリプトハンドルを取得
	D3D12_CPU_DESCRIPTOR_HANDLE GetSRVCPUDescriptorHandle(uint32_t index);

	//SRVの指定番号のGPUデスクリプトハンドルを取得する
	D3D12_GPU_DESCRIPTOR_HANDLE GetSRVGPUDescriptorHandle(uint32_t index);

	//深度ステンシルビューの初期化
	void CreateDepthStencilView();

	//フェンスの初期化
	void CreateFence();

	//ビューポート矩形の初期化
	void CreateViewportScissorRect();

	//シザリング矩形の初期化
	void CreateScissorRect();

	//DXCコンパイラの生成
	void CreateDXCCompiler();

	//ImGuiの初期化
	void InitializeImGui();

	//描画前処理
	void PreDraw(CG2::Engine::SrvManager *srvManager, D3D12_CPU_DESCRIPTOR_HANDLE renderTextureRtvHandle);

	//描画後処理
	void PostDraw();

	//スワップチェーンの描画前処理
	void PreDrawSwapchain();

	void Resize(int32_t width, int32_t height);

	//getter
	ID3D12Device *GetDevice() { return device.Get(); }
	ID3D12GraphicsCommandList *GetCommandList() { return commandList.Get(); }
	ID3D12DescriptorHeap *GetSRVDescriptorHeap() { return srvDescriptorHeap.Get(); }
	uint32_t GetDescriptorSizeSRV() { return descriptorSizeSRV; }
	HANDLE GetFenceEvent() { return fenceEvent; }
	int32_t GetRenderWidth() const { return renderWidth_; }
	int32_t GetRenderHeight() const { return renderHeight_; }

	// シェーダーのコンパイル
	Microsoft::WRL::ComPtr<IDxcBlob> CompileShader(const std::wstring& filePath, const wchar_t *profile);

	//バッファリソースの生成
	Microsoft::WRL::ComPtr<ID3D12Resource> CreateBufferResource(size_t sizeInBytes, D3D12_RESOURCE_FLAGS flags = D3D12_RESOURCE_FLAG_NONE);

	//テクスチャリソースの生成
	Microsoft::WRL::ComPtr<ID3D12Resource> CreateTextureResource(const DirectX::TexMetadata& metadata);	

	//テクスチャデータの転送
	Microsoft::WRL::ComPtr<ID3D12Resource> UploadTextureData(const Microsoft::WRL::ComPtr<ID3D12Resource> &texture, const DirectX::ScratchImage &mipImages);

	//テクスチャファイルの読み込み
	static DirectX::ScratchImage LoadTexture(const std::string& filePath);

	////ルートシグネチャの生成
	//Microsoft::WRL::ComPtr<ID3D12RootSignature> CreateRootSignature(const D3D12_ROOT_SIGNATURE_DESC &desc);

	//指定番号のCPUデスクリプトハンドルを取得
	static D3D12_CPU_DESCRIPTOR_HANDLE GetCPUDescriptorHandle(const Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> &descriptorHeap, uint32_t descriptorSize, uint32_t index);

	//指定番号のGPUデスクリプトハンドルを取得
	static D3D12_GPU_DESCRIPTOR_HANDLE GetGPUDescriptorHandle(const Microsoft::WRL::ComPtr <ID3D12DescriptorHeap> &descriptorHeap, uint32_t descriptorSize, uint32_t index);

	//最大SRV数
	static const uint32_t kMaxSRVCount;

	D3D12_CPU_DESCRIPTOR_HANDLE GetNewRtvHandle();

private:

	// コンストラクタを隠蔽・コピー禁止にする
	DirectXCommon() = default;
	~DirectXCommon() = default;
	DirectXCommon(const DirectXCommon &) = delete;
	DirectXCommon &operator=(const DirectXCommon &) = delete;

	//DirectX12デバイス
	Microsoft::WRL::ComPtr<ID3D12Device> device;

	//DXGIファクトリ
	Microsoft::WRL::ComPtr<IDXGIFactory7> dxgiFactory;

	//コマンドアロケータ
	Microsoft::WRL::ComPtr<ID3D12CommandAllocator> commandAllocator = nullptr;

	//コマンドリスト
	Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> commandList = nullptr;

	//コマンドキュー
	Microsoft::WRL::ComPtr<ID3D12CommandQueue> commandQueue;

	//WindownAPI
	CG2::Engine::WinApp *winApp = nullptr;

	//RTV用のデスクリプタヒープ
	Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> rtvDescriptorHeap = nullptr;

	// SRV用デスクリプタヒープ
	Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> srvDescriptorHeap = nullptr;

	// DSV用デスクリプタヒープ
	Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> dsvDescriptorHeap = nullptr;

	//深度ステンシルバッファ
	Microsoft::WRL::ComPtr<ID3D12Resource> depthStencilResource;

	// デスクリプタサイズ（SRV用）
	uint32_t descriptorSizeSRV = 0;
	// デスクリプタサイズ（RTV用）
	uint32_t descriptorSizeRTV = 0;
	// デスクリプタサイズ（DSV用）
	uint32_t descriptorSizeDSV = 0;

	//スワップチェーンリソース
	Microsoft::WRL::ComPtr<IDXGISwapChain4> swapChain;
	std::array<Microsoft::WRL::ComPtr<ID3D12Resource>, 2> swapChainResources;

	//スワップチェーン設定
	DXGI_SWAP_CHAIN_DESC1 swapChainDesc{};

	//RTVフォーマット
	DXGI_FORMAT rtvFormat = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;

	//RTVを2つ作るのでディスクリプタを2つ用意
	D3D12_CPU_DESCRIPTOR_HANDLE rtvHandles[2];

	//ビューポート
	D3D12_VIEWPORT viewport{};

	//シザー矩形
	D3D12_RECT scissorRecct{};

	//DXCコンパイラ
	Microsoft::WRL::ComPtr<ID3D12Fence> fence = nullptr;

	//フェンス用イベントハンドル
	HANDLE fenceEvent = nullptr;

	//フェンス値
	uint64_t fenceValue = 0;

	//TransitionBarrierの設定
	D3D12_RESOURCE_BARRIER barrier{};

	int32_t renderWidth_ = CG2::Engine::WinApp::kClientWidth;
	int32_t renderHeight_ = CG2::Engine::WinApp::kClientHeight;

	//DXC関連
	Microsoft::WRL::ComPtr<IDxcUtils> dxcUtils_;
	Microsoft::WRL::ComPtr<IDxcCompiler3> dxcCompiler_;
	Microsoft::WRL::ComPtr<IDxcIncludeHandler> includeHandler_;

	//FPS固定初期化
	void InitialieFixFPS();
	//FPS固定更新
	void UpdateFixFPS();

	//記録時間
	std::chrono::steady_clock::time_point reference_;

	void WaitForGPU();

	size_t Align256(size_t size) {
		return (size + 255) & ~255;
	}
	
	// RTVの現在の使用数
	uint32_t rtvHeapIndex_ = 2;
};
}



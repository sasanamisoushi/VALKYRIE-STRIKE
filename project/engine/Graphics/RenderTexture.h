#pragma once
#include "engine/Graphics/DirectXCommon.h"
#include <wrl.h>
#include <d3d12.h>
#include <string>


namespace CG2::Engine {
class RenderTexture {
public:
    // 初期化：テクスチャの幅と高さを指定
    void Initialize(uint32_t width, uint32_t height);
    void Resize(uint32_t width, uint32_t height);
    void Transition(D3D12_RESOURCE_STATES stateBefore, D3D12_RESOURCE_STATES stateAfter);

    // ゲッター
    ID3D12Resource *GetResource() const { return resource_.Get(); }
    D3D12_CPU_DESCRIPTOR_HANDLE GetRtvHandle() const { return rtvHandle_; }
    D3D12_GPU_DESCRIPTOR_HANDLE GetSrvHandle() const { return srvHandleGPU_; }
    uint32_t GetWidth() const { return width_; }
    uint32_t GetHeight() const { return height_; }

private:
    Microsoft::WRL::ComPtr<ID3D12Resource> resource_;
    uint32_t width_ = 0;
    uint32_t height_ = 0;

    // 描画先として使うためのハンドル (RTV)
    D3D12_CPU_DESCRIPTOR_HANDLE rtvHandle_{};

    // 画像として使うためのハンドル (SRV)
    D3D12_CPU_DESCRIPTOR_HANDLE srvHandleCPU_{};
    D3D12_GPU_DESCRIPTOR_HANDLE srvHandleGPU_{};
};
}


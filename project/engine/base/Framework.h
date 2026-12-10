#pragma once
#include "WinApp.h"
#include "engine/Graphics/DirectXCommon.h"
#include "engine/Debug/ImGuiManager.h"
#include "engine/Input/Input.h"
#include "2D/SpriteCommon.h"
#include "3D/Object3dCommon.h"
#include "3D/SkyboxCommon.h"

namespace CG2::Engine {
class Framework {
public:

	//初期化
	virtual void Initialize();

	//終了
	virtual void Finalize();

	//更新
	virtual void Update();

	//描画
	virtual void Draw() = 0;

	//終了チェック
	virtual bool IsEndRequest() { return endRequest_; }

	//実行
	void Run();

	virtual ~Framework() = default;

protected:
	void FinalizeWindow() { winApp_->Finalize(); }
	void SetCursorVisible(bool visible) { winApp_->SetCursorVisible(visible); }
	bool ConsumeF1Pressed() { return winApp_->ConsumeF1Pressed(); }
	void BeginUiFrame() { imGuiManager_->BeginFrame(); }
	void EndUiFrame(ID3D12GraphicsCommandList* commandList) { imGuiManager_->EndFrame(commandList); }

private:
	bool endRequest_ = false;

	//基盤系
	std::unique_ptr<CG2::Engine::WinApp> winApp_;
	std::unique_ptr<CG2::Engine::ImGuiManager> imGuiManager_;
};
}


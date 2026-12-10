#include "Framework.h"
#include "engine/Graphics/SrvManager.h"
#include "engine/Resource/TextureManager.h"
#include "3D/ModelManager.h"
#include "engine/Audio/AudioManager.h"

namespace CG2::Engine {
void Framework::Initialize() {

#ifdef _DEBUG
	Microsoft::WRL::ComPtr<ID3D12Debug1> debugController = nullptr;
	if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&debugController)))) {
		//デバッグレイヤーを有効化する
		debugController->EnableDebugLayer();
		//さらにGPU側でもチェックを行うようにする
		debugController->SetEnableGPUBasedValidation(TRUE);
	}
#endif 

	//誰も捕捉しなかった場合に補足する関数の登録
	SetUnhandledExceptionFilter(CG2::Engine::WinApp::ExportDump);

	//---------基盤システムの初期化---------
	// windowsAppの初期化
	winApp_ = std::make_unique<CG2::Engine::WinApp>();
	winApp_->Initialize();

	// DirectXCommon の生成と初期化
	
	CG2::Engine::DirectXCommon::GetInstance()->Initialize(winApp_.get());
	CG2::Engine::DirectXCommon::GetInstance()->GetCommandList();

	// SRVマネージャの初期化
	CG2::Engine::SrvManager::GetInstance()->Initialize(CG2::Engine::DirectXCommon::GetInstance());

	// ImGuiManagerの生成と初期化
	imGuiManager_ = std::make_unique<CG2::Engine::ImGuiManager>();
	HWND hwnd = winApp_->GetHwnd();
	ID3D12Device *device = CG2::Engine::DirectXCommon::GetInstance()->GetDevice();
	int numFramesInFlight = 2; //バックバッファの数
	DXGI_FORMAT rtvFormat = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
	ID3D12DescriptorHeap *srvHeap = CG2::Engine::SrvManager::GetInstance()->GetDescriptorHeap();

	imGuiManager_->Initialize(hwnd, device, numFramesInFlight, rtvFormat, srvHeap);

	// テクスチャマネージャの初期化
	CG2::Engine::TextureManager::GetInstance()->Initialize(CG2::Engine::DirectXCommon::GetInstance(), CG2::Engine::SrvManager::GetInstance());

	// 3Dモデルマネージャーの初期化
	ModelManager::GetInstance()->Initialize(CG2::Engine::DirectXCommon::GetInstance());

	// オーディオマネージャーの初期化
	CG2::Engine::AudioManager::GetInstance()->Initialize();

	// 入力デバイス
	CG2::Engine::Input::GetInstance()->Initialize(winApp_.get());

	//---------共通部の初期化---------
	//スプライト共通部の初期化
	SpriteCommon::GetInstance()->Initialize(CG2::Engine::DirectXCommon::GetInstance());

	//3Dオブジェクト共通部の初期化
	Object3dCommon::GetInstance()->Initialize(CG2::Engine::DirectXCommon::GetInstance());

	//Skybox共通部の初期化
	SkyboxCommon::GetInstance()->Initialize(CG2::Engine::DirectXCommon::GetInstance());

}

void Framework::Update() {
	// 毎フレーム必ず行う基盤の更新処理
	if (winApp_->ProcessMessage()) {
		endRequest_ = true;
	}
	CG2::Engine::Input::GetInstance()->Update();
}

void Framework::Finalize() {
	CG2::Engine::AudioManager::GetInstance()->Finalize();

	//テクスチャマネージャの終了
	CG2::Engine::TextureManager::GetInstance()->Finalize();
}

void Framework::Run() {

	//ゲームの初期化
	Initialize();

	while (true) {//ゲームループ
		//毎フレーム更新
		Update();

		//終了リクエストが来たら抜ける
		if (IsEndRequest()) {
			break;
		}

		//描画
		Draw();

	}
	//ゲームの終了
	Finalize();
}
}

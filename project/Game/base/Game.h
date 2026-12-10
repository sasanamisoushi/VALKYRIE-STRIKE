#pragma once
#include <memory>
#include "Framework.h"
#include "Game/base/SceneFactory.h"
#include "engine/Graphics/RenderTexture.h"
#include "engine/Graphics/PostEffect.h"

class Game : public CG2::Engine::Framework {
public:

	//初期化
	void Initialize() override;

	//終了
	void Finalize() override;

	//更新
	void Update() override;

	//描画
	void Draw() override;

private:

	//シーンファクトリー
	void HandleResize();

	std::unique_ptr<AbstractSceneFactory> sceneFactory_;

	// オフスクリーンレンダリング用のテクスチャ
	std::unique_ptr<CG2::Engine::RenderTexture> renderTexture_;

	// ポストエフェクト描画用のテクスチャ (ImGuiのGame Viewに貼る用)
	std::unique_ptr<CG2::Engine::RenderTexture> postEffectTexture_;

	// ポストエフェクト
	std::unique_ptr<CG2::Engine::PostEffect> postEffect_;

	// 深度バッファのSRVの番号を覚えておく変数
	uint32_t depthSrvIndex_ = 0;

	// ImGuiを表示するかどうか
	// 通常プレイでは編集UIを描画しない。F1で必要なときだけ有効化する。
	bool showImGui_ = false;

	uint32_t renderWidth_ = 0;
	uint32_t renderHeight_ = 0;
};


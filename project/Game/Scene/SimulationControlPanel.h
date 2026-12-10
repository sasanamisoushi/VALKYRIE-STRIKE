#pragma once

#include <functional>
#include <list>
#include <memory>

class Enemy;

// 上部エディタツールバー（再生／停止・シーン切替）描画に必要なデータ。
struct EditorToolbarContext {
	bool isBossBattleActive = false;
	bool isEditorPreviewPlaying = false;
	std::function<void(bool)> setEditorPreviewPlaying;
	std::function<bool()> readEditorPreviewPlaying;
	std::function<void()> resetEditorPreview;
};

// 表示設定・デバッグ表示トグル描画に必要なデータ。
struct DebugDisplayControlsContext {
	std::function<void(const DebugDisplayControlsContext&)> apply;
	bool showSkybox = false;
	bool showPlane = false;
	bool showSphere = false;
	bool showNormalRing = false;
	bool showPartialRing = false;
	bool showCylinder = false;
	bool showTrail = false;
	bool showModel = false;
	bool showParticles = false;
	bool showBones = false;
	bool showSprite = false;
	bool showDebugColliders = false;
	bool isDebugCameraActive = false;
	std::function<void(bool)> setDebugCameraActive;
};

// ImGui 上部ツールバー（再生／停止・シーン切替）、設定カテゴリ切替（対象切替）、
// およびデバッグ表示トグル群を描画する。
class SimulationControlPanel {
public:
	void DrawEditorToolbar(const EditorToolbarContext& context);
	void DrawCategorySidebar(const char* const* categories, int categoryCount, int& selectedCategory) const;
	void DrawDebugDisplayControls(const DebugDisplayControlsContext& context) const;

private:
	int selectedSceneIndex_ = 1;
};

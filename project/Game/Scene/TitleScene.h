#pragma once
#include "engine/Camera/Camera.h"
#include "3D/Object3d.h"
#include "Game/base/BaseScene.h"
#include "Game/Scene/GamePlayScene.h"
#include "Game/Player/Player.h"
#include "engine/Audio/AudioManager.h"
#include "2D/Sprite.h"
#include <array>
#include <memory>

class TitleScene : public BaseScene {
public:
	void Initialize() override;

	void Finalize() override;

	void Update() override;

	void Draw() override;
	// ポーズ等の中断遷移からタイトルへ戻った時のフェードイン制御
	static void SetPendingFadeIn(bool pending) { isPendingFadeIn_ = pending; }
	// TAB で開始／終了するアトラクトデモの状態を切り替える。
	static void StartAttractDemo() { if (isAttractDemoAvailable_) isAttractDemoEnabled_ = true; }
	static void StopAttractDemo() { isAttractDemoEnabled_ = false; }
	// 配布ZIPでクリア演出デモが選ばれた時だけ、TABの再生内容を切り替える。
	static bool ShouldPlayClearCinematicDemo() { return playClearCinematicDemo_; }
	static bool IsAttractDemoAvailable() { return isAttractDemoAvailable_; }
	static bool IsAttractDemoEnabled() { return isAttractDemoEnabled_; }
	bool IsSettingsOpen() const { return isSettingsOpen_; }
private:
	static constexpr int kLaunchDurationFrames = 84;
	static inline bool isPendingFadeIn_ = false;
	// 配布ZIPの runtime_options.json で無効化できる。設定ファイルがない開発版は有効。
	static inline bool isAttractDemoAvailable_ = true;
	// 起動時は通常タイトル。TAB で開始したデモは、解除されるまでリザルト後も次周回へ進む。
	static inline bool isAttractDemoEnabled_ = false;
	static inline bool playClearCinematicDemo_ = false;
	float titleFadeInAlpha_ = 0.0f;
	enum class MenuItem {
		Start,
		Settings,
		Exit,
		Count
	};
	enum class SettingsItem {
		MasterVolume,
		MouseSensitivity,
		ControlGuide,
		Back,
		Count
	};

	void DrawMenuOverlay(float screenWidth, float screenHeight, float opacity = 1.0f);
	void UpdateSettingsInput();
	void UpdateTitleFlight();
	void BeginLaunchSequence();
	void ToggleBackgroundMode();
	void UpdateGameplayBackground();
	void DrawBackgroundModeImGui();
	void DrawAttractDemoStartPrompt(float screenWidth, float screenHeight);
	void DrawFoldTransition(float screenWidth, float screenHeight);
	void DrawWarpCloudLayers(float screenWidth, float screenHeight);
	std::unique_ptr<CG2::Engine::Camera> camera;

	std::unique_ptr<CG2::Engine::Sprite> titleSprite;
	std::unique_ptr<CG2::Engine::Sprite> menuPanelSprite_;
	std::unique_ptr<CG2::Engine::Sprite> menuRowSprite_;
	// メインメニュー時に右下へ置く、ゲーム内操作一覧。
	std::unique_ptr<CG2::Engine::Sprite> titleControlsGuideSprite_;
	std::array<std::unique_ptr<CG2::Engine::Sprite>, 8> menuLabelSprites_;
	std::array<std::unique_ptr<CG2::Engine::Sprite>, 40> settingMeterSegments_;
	std::array<std::array<std::unique_ptr<CG2::Engine::Sprite>, 5>, 2> settingValueDigitSprites_;
	// START GAME 後にフレームごとに生成する、中心へ吸い込まれるフォールド粒子・核・ビーム。
	std::array<std::unique_ptr<CG2::Engine::Sprite>, 240> foldStreakSprites_;
	std::unique_ptr<CG2::Engine::Sprite> foldVeilSprite_;
	// 奥へ落ち込む穴を作る、深い青と紫の二重核。
	std::unique_ptr<CG2::Engine::Sprite> foldDepthSprite_;
	std::unique_ptr<CG2::Engine::Sprite> foldPurpleCoreSprite_;
	std::unique_ptr<CG2::Engine::Sprite> foldCoreSprite_;
	std::unique_ptr<CG2::Engine::Sprite> foldBeamSprite_;
	std::unique_ptr<CG2::Engine::Sprite> foldFlashSprite_;
	// 同じ雲リングを奥・手前で逆回転させる、フォールド開始直前の加算合成レイヤー。
	std::unique_ptr<CG2::Engine::Sprite> warpCloudRearSprite_;
	std::unique_ptr<CG2::Engine::Sprite> warpCloudFrontSprite_;

	std::unique_ptr<Player> titlePlayer_;
	std::unique_ptr<GamePlayScene> gameplayBackground_;
	CG2::Engine::SoundData launchSoundData_;
	IXAudio2SourceVoice* launchVoice_ = nullptr;

	enum class TitleFlightState {
		Cruising,
		Launching,
	};
	TitleFlightState flightState_ = TitleFlightState::Cruising;
	int titleFlightFrame_ = 0;
	int launchFrame_ = 0;
	float launchFadeAlpha_ = 0.0f;
	enum class BackgroundMode {
		FlightDemo,
		GameplayBackground,
	};
	// タイトルを開いた直後から本編を背景として動かす。
	BackgroundMode backgroundMode_ = BackgroundMode::GameplayBackground;
	MenuItem selectedMenuItem_ = MenuItem::Start;
	SettingsItem selectedSettingsItem_ = SettingsItem::MasterVolume;
	bool isSettingsOpen_ = false;
	int attractDemoTitleFrames_ = 0;
};




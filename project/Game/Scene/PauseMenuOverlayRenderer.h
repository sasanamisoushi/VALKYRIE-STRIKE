#pragma once

class PauseMenuState;
namespace CG2::Engine { class Sprite; }

// 通常のポーズメニュー背景、選択枠、ラベル画像を描画する。
class PauseMenuOverlayRenderer {
public:
	void Draw(const PauseMenuState& state, CG2::Engine::Sprite* overlaySprite, CG2::Engine::Sprite* panelSprite,
		CG2::Engine::Sprite* labelsSprite, float screenWidth, float screenHeight) const;
};

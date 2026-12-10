#pragma once

class ReturnToTitleTransition;
namespace CG2::Engine { class Sprite; }

// タイトル帰還時のノイズと CRT 収束演出を描画する。
class ReturnToTitleOverlayRenderer {
public:
	void Draw(const ReturnToTitleTransition& transition, CG2::Engine::Sprite* overlaySprite,
		CG2::Engine::Sprite* panelSprite, float screenWidth, float screenHeight) const;
};

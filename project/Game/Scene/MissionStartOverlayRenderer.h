#pragma once

namespace CG2::Engine { class Sprite; }
class WarpExitPresentationState;

// ワープ出口からの出撃を知らせる MISSION START スプライトを描画する。
class MissionStartOverlayRenderer {
public:
	void Draw(CG2::Engine::Sprite* sprite, const WarpExitPresentationState& presentation) const;
};

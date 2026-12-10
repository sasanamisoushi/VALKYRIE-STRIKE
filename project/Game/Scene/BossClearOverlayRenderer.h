#pragma once

class BossClearEffectState;
class BossClearPhaseState;
class BossClearTimelineState;
namespace CG2::Engine { class Sprite; }

// ボス撃破演出中の上下シネマティック帯・ホワイトフラッシュ・MISSION CLEAR 表示を描画する。
class BossClearOverlayRenderer {
public:
	void Draw(
		const BossClearPhaseState& phaseState,
		const BossClearTimelineState& timeline,
		const BossClearEffectState& effectState,
		float flashDurationSec,
		float missionClearDurationSec,
		CG2::Engine::Sprite* topBarSprite,
		CG2::Engine::Sprite* bottomBarSprite,
		CG2::Engine::Sprite* whiteoutSprite,
		CG2::Engine::Sprite* missionClearSprite,
		float screenWidth,
		float screenHeight) const;
};

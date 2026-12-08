#include "PlayerTuningPanel.h"

#include "Game/Player/BoosterEffect.h"
#include "Game/Player/Player.h"

#ifdef ENABLE_IMGUI
#include <externals/imgui/imgui.h>
#endif

#include <algorithm>
#include <string>

void PlayerTuningPanel::DrawGameplayBalanceTab(const PlayerBalancePanelContext& context) {
#ifdef ENABLE_IMGUI
	if (!context.balanceManager) {
		return;
	}

	GameplayBalanceSettings balance = context.balanceManager->Get();
	GameplayBalanceMissileSettings missileSettings = context.missileSettings;
	bool changed = false;
	bool saveAfterEdit = false;
	auto editFloat = [&changed, &saveAfterEdit](const char* label, float* value, float min, float max, const char* format) {
		changed |= ImGui::SliderFloat(label, value, min, max, format, ImGuiSliderFlags_AlwaysClamp);
		saveAfterEdit |= ImGui::IsItemDeactivatedAfterEdit();
	};
	auto editInt = [&changed, &saveAfterEdit](const char* label, int* value, int min, int max) {
		changed |= ImGui::SliderInt(label, value, min, max, "%d", ImGuiSliderFlags_AlwaysClamp);
		saveAfterEdit |= ImGui::IsItemDeactivatedAfterEdit();
	};

	ImGui::TextWrapped("プレイヤー操作、武器、必殺技、歌、ボス増援のゲームプレイ数値をまとめて調整します。変更は即時反映され、操作を確定すると自動保存されます。");
	ImGui::SetNextItemWidth(210.0f);
	if (ImGui::InputInt("プレイヤー最大HP", &balance.playerMaxHP, 1, 10)) {
		balance.playerMaxHP = std::clamp(balance.playerMaxHP, 1, 1000);
		changed = true;
		saveAfterEdit = true;
	}
	ImGui::TextDisabled("直接入力 / +/-: 1ずつ / Ctrl + +/-: 10ずつ");
	if (ImGui::TreeNode("ファイター操作方式")) {
		ImGui::TextWrapped("カメラとマウスを別々に選択できます。4通りの組み合わせをゲーム中に試せます。");
		const char* cameraModes[] = { "案A: 機体の後方を追従", "案B: 機首65% + 敵35%" };
		const char* mouseModes[] = { "案A: 仮想ジョイスティック", "案B: TPS/FPS直接照準" };
		if (ImGui::Combo("カメラ", &balance.fighterCameraMode, cameraModes, IM_ARRAYSIZE(cameraModes))) {
			changed = true;
			saveAfterEdit = true;
		}
		if (ImGui::Combo("マウス", &balance.fighterMouseMode, mouseModes, IM_ARRAYSIZE(mouseModes))) {
			changed = true;
			saveAfterEdit = true;
		}
		if (balance.fighterMouseMode == static_cast<int>(Player::FighterMouseMode::VirtualStick)) {
			ImGui::TextWrapped("カーソルを中心から離すほど速く曲がり、端に置くと旋回を続けます。");
			editFloat("中央のデッドゾーン", &balance.fighterVirtualStickDeadzone, 0.0f, 0.45f, "%.2f");
			editFloat("最大旋回倍率", &balance.fighterVirtualStickTurnMultiplier, 0.5f, 4.0f, "%.2f x");
		} else {
			ImGui::TextWrapped("照準は画面中央に固定され、マウスを動かした分だけ機体が旋回します。");
		}
		ImGui::TreePop();
	}
	const char* modeNames[] = { "ファイター", "ガウォーク", "バトロイド" };
	for (int mode = 0; mode < 3; ++mode) {
		PlayerModeParams& params = balance.playerModes[mode];
		if (ImGui::TreeNode(modeNames[mode])) {
			ImGui::PushID(mode);
			editFloat("最大移動速度", &params.maxMoveSpeed, 0.01f, 1.0f, "%.3f");
			editFloat("移動加速度", &params.moveAcceleration, 0.001f, 0.10f, "%.3f");
			editFloat("移動減衰", &params.moveDamping, 0.10f, 1.0f, "%.2f");
			editFloat("ピッチ速度", &params.pitchSpeed, 0.001f, 0.10f, "%.3f");
			editFloat("ヨー速度", &params.yawSpeed, 0.001f, 0.10f, "%.3f");
			editFloat("ロール速度", &params.rollSpeed, 0.001f, 0.10f, "%.3f");
			changed |= ImGui::Checkbox("ガード可能", &params.canGuard); saveAfterEdit |= ImGui::IsItemDeactivatedAfterEdit();
			changed |= ImGui::Checkbox("近接攻撃可能", &params.canMelee); saveAfterEdit |= ImGui::IsItemDeactivatedAfterEdit();
			editInt("同時ロック数", &params.maxMultiLock, 1, 12);
			editFloat("通常弾威力倍率", &params.normalDamageMultiplier, 0.1f, 3.0f, "%.2f x");
			editFloat("通常弾連射倍率", &params.normalFireRateMultiplier, 0.1f, 4.0f, "%.2f x");
			editFloat("ロック取得速度倍率", &params.multiLockAcquireRateMultiplier, 0.1f, 8.0f, "%.2f x");
			editFloat("ミサイル再装填速度倍率", &params.missileReloadRateMultiplier, 0.1f, 4.0f, "%.2f x");
			editFloat("ロック角度", &params.lockOnAngleDot, -1.0f, 1.0f, "%.2f");
			editFloat("ロック距離", &params.maxLockOnDistance, 1.0f, 1000.0f, "%.0f");
			ImGui::PopID();
			ImGui::TreePop();
		}
	}
	if (ImGui::TreeNode("ファイターのターゲットカーソル表示領域")) {
		ImGui::TextWrapped("仮想ジョイスティック方式では、プレイ中のカーソル移動範囲と旋回の最大入力位置になります。直接照準方式には影響しません。");
		editFloat("横幅（画面比率）", &balance.fighterCursorWidthRatio, 0.1f, 1.0f, "%.2f");
		editFloat("縦幅（画面比率）", &balance.fighterCursorHeightRatio, 0.1f, 1.0f, "%.2f");
		ImGui::TreePop();
	}
	if (ImGui::TreeNode("変形トランジション")) {
		TransformPhysicsParams& transform = balance.transformPhysics;
		ImGui::TextDisabled("F→G: 急制動と旋回補助 / G→F: 前方へ緊急離脱ブースト");
		editFloat("F→G 急制動時間", &transform.fgBrakeDuration, 0.01f, 2.0f, "%.2f 秒");
		editFloat("F→G 急制動減衰", &transform.fgBrakeDamping, 0.001f, 1.0f, "%.3f");
		editFloat("F→G 旋回倍率", &transform.fgTurnBoostMult, 1.0f, 8.0f, "%.2f x");
		editFloat("G→F 自動加速・直進時間", &transform.gfBoostDuration, 0.01f, 2.0f, "%.2f 秒");
		ImGui::TextDisabled("加速入力なしでも加速速度を維持し、期間中は旋回・横回避を抑制します。");
		editFloat("G→F 溜め時間", &transform.gfChargeDuration, 0.01f, 0.5f, "%.2f 秒");
		editFloat("変形カメラ補間時間", &transform.cameraBlendDuration, 0.1f, 1.0f, "%.2f 秒");
		editFloat("G→F FOV追加角度", &transform.gfCameraFovDegrees, 0.0f, 25.0f, "%.1f 度");
		editFloat("G→F カメラ後退距離", &transform.gfCameraExtraBack, 0.0f, 8.0f, "%.2f");
		editFloat("G→F カメラ追従速度", &transform.gfCameraFollowSpeed, 1.0f, 12.0f, "%.2f");
		editFloat("G→F 初速倍率", &transform.gfInitialSpeedMul, 1.0f, 4.0f, "%.2f x");
		editFloat("G→F 誘導切り時間", &transform.gfHomingCutTime, 0.0f, 2.0f, "%.2f 秒");
		editFloat("再変形クールダウン", &transform.transformCooldown, 0.0f, 2.0f, "%.2f 秒");
		ImGui::TreePop();
	}

	if (ImGui::TreeNode("通常弾")) {
		editInt("プレイヤー通常弾 基礎ダメージ", &balance.playerNormalBulletDamage, 0, 100);
		ImGui::TextDisabled("命中時に形態別の通常弾威力倍率を適用します。");
		editFloat("速度##normal", &missileSettings.normalSpeed, 0.01f, 10.0f, "%.2f");
		editFloat("追尾力##normal", &missileSettings.normalHomingStrength, 0.0f, 1.0f, "%.2f");
		editFloat("表示サイズ##normal", &missileSettings.normalScale, 0.01f, 5.0f, "%.2f");
		editFloat("当たり判定半径##normal", &missileSettings.normalCollisionRadius, 0.01f, 10.0f, "%.2f");
		editInt("寿命フレーム##normal", &missileSettings.normalLifeTime, 1, 3600);
		ImGui::TreePop();
	}
	if (ImGui::TreeNode("ジャミング敵")) {
		editFloat("磁場の最大半径", &balance.jammerFieldRadius, 5.0f, 300.0f, "%.1f");
		editFloat("予兆の最大半径", &balance.jammerChargeRadius, 0.1f, balance.jammerFieldRadius, "%.1f");
		ImGui::TextDisabled("予兆は指定半径の1/3から拡大します。磁場を小さくすると予兆の上限も自動調整します。");
		ImGui::TextDisabled("出現済み・新規の敵へ即時反映します。判定と見た目は共通の半径です。");
		ImGui::TextWrapped("「敵・障害物」または「敵 & イベント」のジャミング敵の調整・テストから、専用テストを開始できます。");
		ImGui::TreePop();
	}
	if (ImGui::TreeNode("誘導ミサイル")) {
		editInt("プレイヤー誘導弾 ダメージ", &balance.playerHomingBulletDamage, 0, 100);
		editFloat("速度##homing", &missileSettings.homingSpeed, 0.01f, 10.0f, "%.2f");
		editFloat("追尾力##homing", &missileSettings.homingStrength, 0.0f, 1.0f, "%.2f");
		editFloat("表示サイズ##homing", &missileSettings.homingScale, 0.01f, 5.0f, "%.2f");
		editFloat("当たり判定半径##homing", &missileSettings.homingCollisionRadius, 0.01f, 10.0f, "%.2f");
		editFloat("軌跡の太さ", &missileSettings.homingTrailWidth, 0.0f, 10.0f, "%.2f");
		editInt("寿命フレーム##homing", &missileSettings.homingLifeTime, 1, 3600);
		editFloat("発射位置オフセット", &missileSettings.muzzleOffset, 0.0f, 20.0f, "%.2f");
		ImGui::TreePop();
	}
	if (ImGui::TreeNode("敵弾ダメージ")) {
		editInt("通常弾・扇状弾", &balance.enemyNormalBulletDamage, 0, 100);
		editInt("誘導弾", &balance.enemyHomingBulletDamage, 0, 100);
		editInt("地上ビーム", &balance.enemyGroundBeamDamage, 0, 100);
		editInt("重砲", &balance.enemyHeavyCannonDamage, 0, 100);
		editInt("ボス地上ビーム", &balance.enemyBossGroundBeamDamage, 0, 100);
		editInt("ボスビーム", &balance.enemyBossBeamDamage, 0, 100);
		ImGui::TreePop();
	}
	if (ImGui::TreeNode("低空スピード線")) {
		const bool wasEnabled = balance.speedRushEnabled;
		changed |= ImGui::Checkbox("有効", &balance.speedRushEnabled);
		saveAfterEdit |= wasEnabled != balance.speedRushEnabled;
		ImGui::TextDisabled("ファイター形態で低空・高速時のみ、カメラ近傍を後方へ流れる大気・ダストです。");
		editFloat("最大高度", &balance.speedRushMaxAltitude, 1.0f, 200.0f, "%.1f");
		editFloat("発生開始速度比", &balance.speedRushMinSpeedRatio, 0.05f, 2.0f, "%.2f");
		editInt("最大発生数/フレーム", &balance.speedRushMaxParticlesPerFrame, 1, 16);
		editFloat("カメラ前方の発生距離", &balance.speedRushSpawnDistance, 1.0f, 50.0f, "%.1f");
		editFloat("横方向の発生幅", &balance.speedRushSpawnHalfWidth, 0.1f, 30.0f, "%.1f");
		editFloat("縦方向の発生幅", &balance.speedRushSpawnHalfHeight, 0.1f, 20.0f, "%.1f");
		editFloat("流れる速さ", &balance.speedRushParticleSpeed, 0.01f, 3.0f, "%.2f");
		editFloat("線のサイズ", &balance.speedRushParticleScale, 0.01f, 3.0f, "%.2f");
		editFloat("線の寿命", &balance.speedRushParticleLifetime, 0.05f, 2.0f, "%.2f 秒");
		ImGui::TreePop();
	}
	if (ImGui::TreeNode("低空砂煙")) {
		const bool wasEnabled = balance.lowAltitudeDustEnabled;
		changed |= ImGui::Checkbox("有効##lowAltitudeDust", &balance.lowAltitudeDustEnabled);
		saveAfterEdit |= wasEnabled != balance.lowAltitudeDustEnabled;
		ImGui::TextDisabled("機体の真下に地面があり、低空飛行している時の土埃・砂煙・砂礫です。");
		editFloat("地面からの最大距離", &balance.lowAltitudeDustMaxGroundDistance, 0.1f, 100.0f, "%.1f m");
		editFloat("発生最低強度", &balance.lowAltitudeDustMinIntensity, 0.01f, 1.0f, "%.2f");
		editFloat("発生量", &balance.lowAltitudeDustEmissionMultiplier, 0.1f, 4.0f, "%.2f 倍");
		editFloat("粒のサイズ", &balance.lowAltitudeDustScaleMultiplier, 0.1f, 4.0f, "%.2f 倍");
		editFloat("残る時間", &balance.lowAltitudeDustLifetimeMultiplier, 0.1f, 4.0f, "%.2f 倍");
		editFloat("濃さ", &balance.lowAltitudeDustOpacityMultiplier, 0.1f, 2.0f, "%.2f 倍");
		ImGui::TreePop();
	}
	if (ImGui::TreeNode("必殺技・歌・ボス")) {
		editFloat("必殺技SP消費", &balance.specialAttackCost, 0.0f, 100.0f, "%.1f");
		editFloat("SP回復/秒", &balance.spGaugeRecoveryPerSecond, 0.0f, 60.0f, "%.1f");
		editInt("必殺技時間フレーム", &balance.specialAttackDurationFrames, 1, 3600);
		editInt("必殺技カットイン時間フレーム", &balance.specialAttackCutInFrames, 1, 180);
		ImGui::TextDisabled("カットイン後に発射開始。45フレーム = 0.75秒。必殺技時間は発射中の長さです。");
		if (context.startSpecialAttackTest && ImGui::Button("テストステージで必殺技演出を再生")) {
			context.startSpecialAttackTest();
		}
		ImGui::TextDisabled("実行中の敵を静止した標的へ置き換えます。ステージJSONは変更しません。");
		editInt("必殺技発射間隔フレーム", &balance.specialAttackFireIntervalFrames, 1, 300);
		editInt("歌の継続フレーム", &balance.songDurationFrames, 60, 7200);
		editInt("ボス増援の同時上限", &balance.bossMaxActiveMinions, 0, 24);
		ImGui::TreePop();
	}

	if (changed) {
		context.balanceManager->Set(balance, context.player, &missileSettings);
		if (context.applyMissileSettings) {
			context.applyMissileSettings(missileSettings);
		}
		if (context.applyAllSettings) {
			context.applyAllSettings();
		}
	}
	if (saveAfterEdit && context.saveSettings) {
		gameplayBalanceMessage_ = context.saveSettings()
			? "ゲームバランス設定を保存して即時反映しました。" : "ゲームバランス設定を保存できませんでした。";
	}
	ImGui::Separator();
	if (ImGui::Button("ゲームバランスを保存", ImVec2(-1.0f, 0.0f))) {
		if (context.applyAllSettings) {
			context.applyAllSettings();
		}
		gameplayBalanceMessage_ = (context.saveSettings && context.saveSettings())
			? "ゲームバランス設定を保存しました。" : "ゲームバランス設定を保存できませんでした。";
	}
	if (ImGui::Button("保存したゲームバランスを読み込む", ImVec2(-1.0f, 0.0f))) {
		gameplayBalanceMessage_ = (context.loadSettings && context.loadSettings())
			? "ゲームバランス設定を読み込みました。" : "ゲームバランス設定を読み込めませんでした。";
	}
	if (!gameplayBalanceMessage_.empty()) {
		ImGui::TextWrapped("%s", gameplayBalanceMessage_.c_str());
	}
	ImGui::TextDisabled("保存先: resources/gameplay_balance_settings.json");
	ImGui::Separator();
	if (context.drawAmmoSettings) {
		context.drawAmmoSettings();
	}
#else
	(void)context;
#endif
}

void PlayerTuningPanel::DrawThrusterTuningTab(Player* player) {
#ifdef ENABLE_IMGUI
	ImGui::Text("スラスターの見た目・取付位置");
	ImGui::TextWrapped("炎の幅・長さ・明るさと取付位置を調整できます。変更はゲーム画面に即反映します。");
	ImGui::TextWrapped("ゲーム／シミュレーションの編集停止中も出力65%で噴射を表示します。通常・加速の見え方を切り替えて比較できます。");
	ImGui::Separator();
	if (!player || !player->GetBoosterEffect()) {
		ImGui::TextDisabled("プレイヤーが初期化されていません。");
		return;
	}

	const BoosterEffect* booster = player->GetBoosterEffect();
	const auto saveAndApplySettings = [this, player](const char* successMessage) {
		constexpr const char* kSettingsPath = "resources/vf-15c/thruster_position.json";
		if (!player->SaveBoosterSettings(kSettingsPath)) {
			thrusterSettingsMessage_ = "保存できませんでした。resources/vf-15c に書き込み可能か確認してください。";
			return;
		}
		if (!player->LoadBoosterSettings(kSettingsPath)) {
			thrusterSettingsMessage_ = "保存後の設定を読み込めませんでした。ファイル内容を確認してください。";
			return;
		}
		player->RefreshBoosterPlacement();
		thrusterSettingsMessage_ = successMessage;
	};

	bool previewAccelerating = booster->GetEditorPreviewAcceleration();
	if (ImGui::Checkbox("加速状態をプレビュー", &previewAccelerating)) {
		player->SetBoosterEditorPreviewAcceleration(previewAccelerating);
	}
	bool thrusterPlumeEnabled = booster->IsThrusterPlumeEnabled();
	if (ImGui::Checkbox("光跡を表示", &thrusterPlumeEnabled)) {
		player->SetBoosterPlumeEnabled(thrusterPlumeEnabled);
		saveAndApplySettings("光跡の表示設定を保存して、ただちに反映しました。");
	}
	ImGui::TextDisabled("OFFにすると、ノズル本体は残して光跡と炎だけを非表示にします。");
	ImGui::Separator();
	ImGui::Text("エフェクトの見た目");
	BoosterEffect::EffectSettings effect = booster->GetEffectSettings();
	bool effectChanged = false;
	bool saveEffectSettings = false;
	const auto editEffectSlider = [&effectChanged, &saveEffectSettings](const char* label, float* value,
		float minimum, float maximum, const char* format) {
		effectChanged |= ImGui::SliderFloat(label, value, minimum, maximum, format, ImGuiSliderFlags_AlwaysClamp);
		// ドラッグ中に毎フレーム書き込まず、操作を終えた時点で保存対象にする。
		saveEffectSettings |= ImGui::IsItemDeactivatedAfterEdit();
	};
	editEffectSlider("炎の幅", &effect.widthScale, 0.25f, 6.0f, "%.2f 倍");
	editEffectSlider("炎の長さ", &effect.lengthScale, 0.25f, 4.0f, "%.2f 倍");
	editEffectSlider("明るさ", &effect.brightness, 0.1f, 3.0f, "%.2f 倍");
	editEffectSlider("周囲の光", &effect.glowScale, 0.0f, 3.0f, "%.2f 倍");
	if (ImGui::TreeNode("加速・白い芯の調整")) {
		editEffectSlider("加速時の幅倍率", &effect.boostWidthMultiplier, 1.0f, 2.0f, "%.2f 倍");
		editEffectSlider("加速時の長さ倍率", &effect.boostLengthMultiplier, 1.0f, 2.0f, "%.2f 倍");
		editEffectSlider("白い芯の長さ比率", &effect.coreLengthRatio, 0.2f, 0.8f, "%.2f");
		ImGui::TreePop();
	}
	if (effectChanged) {
		player->SetBoosterEffectSettings(effect);
	}
	if (ImGui::Button("エフェクトの見た目をリセット", ImVec2(-1.0f, 0.0f))) {
		player->ResetBoosterEffectSettings();
		saveEffectSettings = true;
	}
	if (saveEffectSettings) {
		saveAndApplySettings("エフェクト設定を保存して、ただちに反映しました。");
	}
	ImGui::TextDisabled("エフェクトの変更は、操作を終えると保存・即時反映されます。");
	ImGui::Separator();
	const int placementMode = static_cast<int>(player->GetCurrentMode());
	const char* placementModeName = placementMode == 0 ? "ファイター"
		: (placementMode == 1 ? "ガウォーク" : "バトロイド");
	ImGui::Text("取付調整（現在の形態: %s）", placementModeName);
	ImGui::TextDisabled("形態ごとに位置・サイズ・回転を別々に保存できます。");
	ImGui::Checkbox("位置合わせ用マーカー", &showThrusterPlacementMarkers_);
	player->SetBoosterPlacementMarkersVisible(showThrusterPlacementMarkers_);
	BoosterEffect::PlacementSettings placement = booster->GetPlacementSettings(placementMode);
	bool placementChanged = false;
	ImGui::Text("左右共通の補正");
	placementChanged |= ImGui::DragFloat3("位置補正 X・Y・Z##common", &placement.positionOffset.x,
		0.01f, -3.0f, 3.0f, "%.3f m");
	placementChanged |= ImGui::DragFloat3("ノズルサイズ X・Y・Z##common", &placement.scale.x,
		0.01f, 0.2f, 3.0f, "%.2f 倍");
	placementChanged |= ImGui::DragFloat3("ノズル回転 X・Y・Z##common", &placement.rotationDegrees.x,
		1.0f, -180.0f, 180.0f, "%.1f 度");
	if (placementChanged) {
		player->SetBoosterPlacementSettings(placementMode, placement);
		player->RefreshBoosterPlacement();
	}
	if (ImGui::TreeNode("左右の基本スラスターを個別に調整")) {
		const char* baseThrusterNames[] = { "左スラスター", "右スラスター" };
		const bool isGerwalk = placementMode == static_cast<int>(PlayerMode::Gerwalk);
		ImGui::TextDisabled(isGerwalk
			? "基本2基は脚側です。上側は「追加スラスター」で作成したノズルを使用します。"
			: "左右のスラスターを個別に調整できます。");
		bool baseThrusterChanged = false;
		const size_t baseThrusterCount = booster->GetBaseThrusterCount(placementMode);
		for (size_t index = 0; index < baseThrusterCount; ++index) {
			BoosterEffect::BaseThrusterSettings base = booster->GetBaseThrusterSettings(placementMode, index);
			ImGui::PushID(static_cast<int>(index));
			if (ImGui::TreeNode(baseThrusterNames[index])) {
				bool changed = false;
				changed |= ImGui::DragFloat3("位置補正 X・Y・Z", &base.positionOffset.x, 0.01f, -3.0f, 3.0f, "%.3f m");
				changed |= ImGui::DragFloat3("ノズルサイズ X・Y・Z", &base.scale.x, 0.01f, 0.2f, 3.0f, "%.2f 倍");
				changed |= ImGui::DragFloat3("ノズル回転 X・Y・Z", &base.rotationDegrees.x, 1.0f, -180.0f, 180.0f, "%.1f 度");
				if (changed) {
					player->SetBoosterBaseThrusterSettings(placementMode, index, base);
					baseThrusterChanged = true;
				}
				ImGui::TreePop();
			}
			ImGui::PopID();
		}
		if (baseThrusterChanged) {
			player->RefreshBoosterPlacement();
		}
		ImGui::TreePop();
	}
	ImGui::TextDisabled("+X: 右 / +Y: 上 / +Z: 前方。Yをマイナスにすると下がります。");
	ImGui::TextDisabled("回転は機体ローカル軸、サイズはノズルと噴射炎に反映されます。");
	if (ImGui::Button("現在の形態の取付調整をリセット", ImVec2(-1.0f, 0.0f))) {
		player->ResetBoosterPlacementAdjustment(placementMode);
		player->RefreshBoosterPlacement();
	}
	ImGui::Separator();
	ImGui::Text("追加スラスター（現在の形態のみ）");
	ImGui::TextDisabled("追加したノズルは、位置・サイズ・回転を1基ずつ編集して保存できます。最大32基です。");
	const auto& extraThrusters = booster->GetExtraThrusters(placementMode);
	bool extraThrusterChanged = false;
	bool removeExtraThruster = false;
	size_t extraThrusterToRemove = 0;
	for (size_t index = 0; index < extraThrusters.size(); ++index) {
		BoosterEffect::ExtraThrusterSettings extra = extraThrusters[index];
		bool extraChanged = false;
		ImGui::PushID(static_cast<int>(index));
		const std::string title = "追加ノズル " + std::to_string(index + 1);
		if (ImGui::TreeNode(title.c_str())) {
			extraChanged |= ImGui::DragFloat3("位置 X・Y・Z", &extra.position.x,
				0.01f, -3.0f, 3.0f, "%.3f m");
			extraChanged |= ImGui::DragFloat3("サイズ X・Y・Z", &extra.scale.x,
				0.01f, 0.2f, 3.0f, "%.2f 倍");
			extraChanged |= ImGui::DragFloat3("回転 X・Y・Z", &extra.rotationDegrees.x,
				1.0f, -180.0f, 180.0f, "%.1f 度");
			if (ImGui::Button("このノズルを削除")) {
				removeExtraThruster = true;
				extraThrusterToRemove = index;
			}
			ImGui::TreePop();
		}
		ImGui::PopID();
		if (extraChanged) {
			player->SetBoosterExtraThrusterSettings(placementMode, index, extra);
			extraThrusterChanged = true;
		}
	}
	if (removeExtraThruster) {
		player->RemoveBoosterExtraThruster(placementMode, extraThrusterToRemove);
		extraThrusterChanged = true;
	}
	if (ImGui::Button("スラスターを追加", ImVec2(-1.0f, 0.0f))) {
		if (player->AddBoosterExtraThruster(placementMode)) {
			extraThrusterChanged = true;
		} else {
		thrusterSettingsMessage_ = "追加できるスラスターは1形態につき32基までです。";
		}
	}
	if (extraThrusterChanged) {
		player->RefreshBoosterPlacement();
	}
	if (ImGui::Button("位置・エフェクト設定を保存して即時反映", ImVec2(-1.0f, 0.0f))) {
		saveAndApplySettings("取付位置・追加スラスター・エフェクト設定を保存して、ただちに反映しました。");
	}
	if (ImGui::Button("保存設定を読み込む", ImVec2(-1.0f, 0.0f))) {
		if (player->LoadBoosterSettings("resources/vf-15c/thruster_position.json")) {
			player->RefreshBoosterPlacement();
			thrusterSettingsMessage_ = "取付位置とエフェクト設定を読み込みました。";
		} else {
			thrusterSettingsMessage_ = "保存データを読み込めません。先に設定を保存するか、ファイル内容を確認してください。";
		}
	}
	if (!thrusterSettingsMessage_.empty()) {
		ImGui::TextWrapped("%s", thrusterSettingsMessage_.c_str());
	}
	ImGui::TextDisabled("保存先: resources/vf-15c/thruster_position.json");
#else
	(void)player;
#endif
}

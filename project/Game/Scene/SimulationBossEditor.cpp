#include "SimulationBossEditor.h"

#include "BossEncounterState.h"
#include "BossSpawnController.h"
#include "Game/enemy/Enemy.h"
#include "Game/obstacle/Obstacle.h"
#include "GameOverSequence.h"
#include "externals/json.hpp"

#include <Windows.h>
#include <algorithm>
#include <exception>
#include <externals/imgui/imgui.h>
#include <fstream>
#include <vector>

using json = nlohmann::json;

bool SimulationBossEditor::SaveSettings(const std::string& filePath, const SimulationBossEditorContext& initialContext) {
	SimulationBossEditorContext context = initialContext;

	auto setStatus = [&context](const std::string& msg) {
		if (context.setStatus) {
			context.setStatus(msg);
			context.statusMessage = msg;
		}
	};
	// 出現中のボスがいる場合は、最新のボスの位置とチューニングを即座に取り込む
	if (Boss* boss = (context.findActiveBoss ? context.findActiveBoss() : nullptr)) {
		const Vector3 pos = boss->GetPosition();
		context.settings.position[0] = pos.x;
		context.settings.position[1] = pos.y;
		context.settings.position[2] = pos.z;
		context.settings.tuning = boss->GetTuning();
	}

	if (context.applySettings) context.applySettings(context.settings);
	const Boss::Tuning& tuning = context.settings.tuning;
	json offsets = json::array();
	for (const Vector3& offset : tuning.rearThrusterIndividualOffsets) {
		offsets.push_back({ offset.x, offset.y, offset.z });
	}
	json root = {
		{ "version", 1 },
		{ "bossPosition", {
			context.settings.position[0],
			context.settings.position[1],
			context.settings.position[2],
		} },
		{ "tuning", {
			{ "maxHP", tuning.maxHP },
			{ "mainTurretYawTracking", tuning.mainTurretYawTracking },
			{ "mainTurretPitchTracking", tuning.mainTurretPitchTracking },
			{ "mainTurretYawFollow", tuning.mainTurretYawFollow },
			{ "mainTurretPitchFollow", tuning.mainTurretPitchFollow },
			{ "mainTurretMaxPitch", tuning.mainTurretMaxPitch },
			{ "forwardTurretsVerticalSlide", tuning.forwardTurretsVerticalSlide },
			{ "forwardTurretSlideAmount", tuning.forwardTurretSlideAmount },
			{ "forwardTurretSlideSpeed", tuning.forwardTurretSlideSpeed },
			{ "forwardTurretAimSlide", tuning.forwardTurretAimSlide },
			{ "rearThrusterCount", tuning.rearThrusterCount },
			{ "rearThrusterOffset", { tuning.rearThrusterOffset.x, tuning.rearThrusterOffset.y, tuning.rearThrusterOffset.z } },
			{ "rearThrusterSpacing", tuning.rearThrusterSpacing },
			{ "rearThrusterRadius", tuning.rearThrusterRadius },
			{ "rearThrusterLength", tuning.rearThrusterLength },
			{ "rearThrusterBrightness", tuning.rearThrusterBrightness },
			{ "rearThrusterFlareRadius", tuning.rearThrusterFlareRadius },
			{ "rearThrusterIndividualOffsets", offsets },
			{ "sideShieldVisualStyle", tuning.sideShieldVisualStyle },
			{ "sideShieldEnergyEffects", tuning.sideShieldEnergyEffects },
			{ "sideShieldEnergyScanStyle", tuning.sideShieldEnergyScanStyle },
			{ "sideShieldCollisionMode", tuning.sideShieldCollisionMode },
			{ "sideShieldOpacity", tuning.sideShieldOpacity },
		} },
	};

	const std::string dumpStr = root.dump(4);
	std::ofstream ofs(filePath, std::ios::trunc);
	if (!ofs.is_open()) {
		setStatus("ボスの位置・設定を保存できませんでした。");
		return false;
	}
	ofs << dumpStr;

	// プロジェクトソース側の resources フォルダが存在していれば、クリーンビルド後も保持されるよう保存する
	const std::vector<std::string> secondaryPaths = {
		"project/resources/boss_thruster_settings.json",
		"../project/resources/boss_thruster_settings.json",
	};
	for (const auto& secPath : secondaryPaths) {
		std::ofstream secOfs(secPath, std::ios::trunc);
		if (secOfs.is_open()) {
			secOfs << dumpStr;
		}
	}

	setStatus("ボスの位置・設定を保存しました。");
	return true;
}

bool SimulationBossEditor::LoadSettings(
	const std::string& filePath, bool verbose, const SimulationBossEditorContext& initialContext) {
	SimulationBossEditorContext context = initialContext;

	auto setStatus = [&context, verbose](const std::string& msg) {
		if (verbose && context.setStatus) {
			context.setStatus(msg);
			context.statusMessage = msg;
		}
	};

	std::ifstream ifs(filePath);
	if (!ifs.is_open()) {
		// カレントにない場合はプロジェクト側も検索
		const std::vector<std::string> fallbackPaths = {
			"project/resources/boss_thruster_settings.json",
			"../project/resources/boss_thruster_settings.json",
		};
		for (const auto& fbPath : fallbackPaths) {
			ifs.open(fbPath);
			if (ifs.is_open()) break;
		}
		if (!ifs.is_open()) {
			setStatus("保存済みのボス設定がありません。");
			return false;
		}
	}

	json root;
	try {
		ifs >> root;
	} catch (const std::exception& e) {
		OutputDebugStringA((std::string("[SimulationBossEditor] Failed to load boss settings JSON: ") + e.what() + "\n").c_str());
		setStatus("ボス設定の読み込みに失敗しました。");
		return false;
	}
	if (!root.is_object() || !root.contains("tuning") || !root["tuning"].is_object()) {
		setStatus("ボス設定の形式が正しくありません。");
		return false;
	}

	Boss::Tuning tuning = context.settings.tuning;
	const json& data = root["tuning"];
	tuning.maxHP = std::clamp(data.value("maxHP", Boss::kMaxHP), 1, 1000000);
	tuning.mainTurretYawTracking = data.value("mainTurretYawTracking", tuning.mainTurretYawTracking);
	tuning.mainTurretPitchTracking = data.value("mainTurretPitchTracking", tuning.mainTurretPitchTracking);
	tuning.mainTurretYawFollow = data.value("mainTurretYawFollow", tuning.mainTurretYawFollow);
	tuning.mainTurretPitchFollow = data.value("mainTurretPitchFollow", tuning.mainTurretPitchFollow);
	tuning.mainTurretMaxPitch = data.value("mainTurretMaxPitch", tuning.mainTurretMaxPitch);
	tuning.forwardTurretsVerticalSlide = data.value("forwardTurretsVerticalSlide", tuning.forwardTurretsVerticalSlide);
	tuning.forwardTurretSlideAmount = data.value("forwardTurretSlideAmount", tuning.forwardTurretSlideAmount);
	tuning.forwardTurretSlideSpeed = data.value("forwardTurretSlideSpeed", tuning.forwardTurretSlideSpeed);
	tuning.forwardTurretAimSlide = data.value("forwardTurretAimSlide", tuning.forwardTurretAimSlide);
	tuning.rearThrusterCount = data.value("rearThrusterCount", tuning.rearThrusterCount);
	tuning.rearThrusterSpacing = data.value("rearThrusterSpacing", tuning.rearThrusterSpacing);
	tuning.rearThrusterRadius = data.value("rearThrusterRadius", tuning.rearThrusterRadius);
	tuning.rearThrusterLength = data.value("rearThrusterLength", tuning.rearThrusterLength);
	tuning.rearThrusterBrightness = data.value("rearThrusterBrightness", tuning.rearThrusterBrightness);
	tuning.rearThrusterFlareRadius = data.value("rearThrusterFlareRadius", tuning.rearThrusterFlareRadius);
	tuning.sideShieldVisualStyle = std::clamp(data.value("sideShieldVisualStyle", tuning.sideShieldVisualStyle), 0, 1);
	tuning.sideShieldEnergyEffects = data.value("sideShieldEnergyEffects", tuning.sideShieldEnergyEffects) & Boss::kSideShieldEnergyEffectAll;
	tuning.sideShieldEnergyScanStyle = std::clamp(data.value("sideShieldEnergyScanStyle", tuning.sideShieldEnergyScanStyle), 0, 1);
	tuning.sideShieldCollisionMode = std::clamp(data.value("sideShieldCollisionMode", tuning.sideShieldCollisionMode), 0, 1);
	tuning.sideShieldOpacity = data.value("sideShieldOpacity", tuning.sideShieldOpacity);
	if (data.contains("rearThrusterOffset") && data["rearThrusterOffset"].is_array() && data["rearThrusterOffset"].size() >= 3) {
		tuning.rearThrusterOffset = {
			data["rearThrusterOffset"][0].get<float>(),
			data["rearThrusterOffset"][1].get<float>(),
			data["rearThrusterOffset"][2].get<float>()
		};
	}
	if (data.contains("rearThrusterIndividualOffsets") && data["rearThrusterIndividualOffsets"].is_array()) {
		const json& offsets = data["rearThrusterIndividualOffsets"];
		for (size_t index = 0; index < tuning.rearThrusterIndividualOffsets.size() && index < offsets.size(); ++index) {
			if (offsets[index].is_array() && offsets[index].size() >= 3) {
				tuning.rearThrusterIndividualOffsets[index] = {
					offsets[index][0].get<float>(),
					offsets[index][1].get<float>(),
					offsets[index][2].get<float>()
				};
			}
		}
	}

	if (root.contains("bossPosition") && root["bossPosition"].is_array() && root["bossPosition"].size() >= 3) {
		context.settings.position[0] = root["bossPosition"][0].get<float>();
		context.settings.position[1] = root["bossPosition"][1].get<float>();
		context.settings.position[2] = root["bossPosition"][2].get<float>();
	}
	context.settings.tuning = tuning;
	if (context.applySettings) context.applySettings(context.settings);
	if (Boss* boss = (context.findActiveBoss ? context.findActiveBoss() : nullptr)) {
		boss->SetTuning(tuning);
		boss->SetPosition({ context.settings.position[0], context.settings.position[1], context.settings.position[2] });
		boss->UpdateModel();
	}
	setStatus("保存したボスの位置・設定を読み込みました。");
	return true;
}

void SimulationBossEditor::DrawControls(const SimulationBossEditorContext& initialContext) {
#ifdef ENABLE_IMGUI
	SimulationBossEditorContext context = initialContext;

	auto setStatus = [&context](const std::string& msg) {
		if (context.setStatus) {
			context.setStatus(msg);
			context.statusMessage = msg;
		}
	};
	Boss::Tuning& tuning = context.settings.tuning;
	const auto originalDisplay = context.display;

	ImGui::Text("=== ボス戦テスト / ボス調整 ===");
	ImGui::TextDisabled("開始すると現在の敵を入れ替え、指定位置にボスを1体だけ出現させます。");
	if (ImGui::CollapsingHeader("デバッグ専用テストアリーナ##boss", ImGuiTreeNodeFlags_DefaultOpen)) {
		ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f), "実行時だけ作る検証用構成です。ステージJSON・リリース版には追加しません。");
		if (context.startDebugTestArena && ImGui::Button("シールド判定テストアリーナを開始##boss")) {
			context.startDebugTestArena();
			if (context.readSettings) context.settings = context.readSettings();
			if (context.readDisplay) context.display = context.readDisplay();
		}
		{
			ImGui::Checkbox("当たり判定ワイヤーを表示##boss", &context.display.showDebugColliders);
		}
		{
			ImGui::Checkbox("選択中のシールド判定を表示##boss", &context.display.showSideShieldCollisionComparison);
			ImGui::TextDisabled("旧は赤、新は水色で、選択していない判定は表示しません。");
		}
		{
			ImGui::Checkbox("プレイヤー弾で当たり判定を確認##boss", &context.display.enableShieldCollisionProjectileTest);
			ImGui::TextDisabled("有効中もボスの移動・砲撃・敵弾は停止し、発射したプレイヤー弾だけが進みます。");
		}
		{
			ImGui::Separator();
			ImGui::Text("テスト画面の描画対象");
			ImGui::Checkbox("ステージ（空・地形・障害物）##boss", &context.display.showTestStage);
			ImGui::Checkbox("プレイヤー##boss", &context.display.showTestPlayer);
			ImGui::Checkbox("ボス・シールド##boss", &context.display.showTestBoss);
			ImGui::Checkbox("弾・ミサイル##boss", &context.display.showTestProjectiles);
			ImGui::Checkbox("パーティクル・エフェクト##boss", &context.display.showTestParticles);
			ImGui::Checkbox("HUD##boss", &context.display.showTestHud);
		}
		if (Boss* boss = (context.findActiveBoss ? context.findActiveBoss() : nullptr)) {
			ImGui::Separator();
			ImGui::Text("シールド当たり判定の比較");
			const char* shieldCollisionModes[] = { "旧: 広い簡易領域", "新: 円弧シェル詳細判定" };
			int collisionMode = tuning.sideShieldCollisionMode;
			if (ImGui::Combo("今回弾に使う判定##shieldCollisionTest", &collisionMode,
				shieldCollisionModes, IM_ARRAYSIZE(shieldCollisionModes))) {
				tuning.sideShieldCollisionMode = collisionMode;
				boss->SetTuning(tuning);
				boss->UpdateModel();
				setStatus(collisionMode == static_cast<int>(Boss::SideShieldCollisionMode::BroadVolume)
					? "旧：広い簡易領域で判定します。"
					: "新：円弧シェル詳細判定で判定します。");
			}
			if (context.display.enableShieldCollisionProjectileTest) {
				ImGui::TextDisabled("Game View 上の狙いたい位置を左クリックすると、プレイヤー通常弾をそこへ発射します。");
				ImGui::TextDisabled("水色の火花が出れば、選択中のシールド判定で受け止めています。");
			} else {
				ImGui::TextDisabled("「プレイヤー弾で当たり判定を確認」を有効にすると、Game View をクリックして発射できます。");
			}

			bool shieldOnly = boss->IsSideShieldOnlyPreview();
			if (ImGui::Checkbox("シールドだけ表示（本体・砲台を隠す）##boss", &shieldOnly)) {
				boss->SetSideShieldOnlyPreview(shieldOnly);
				setStatus(shieldOnly ? "シールドだけを表示します。" : "ボス全体の表示へ戻しました。");
			}
			bool manualShieldDeploy = boss->IsSideShieldManualPreview();
			if (ImGui::Checkbox("シールド展開を手動操作##boss", &manualShieldDeploy)) {
				boss->SetSideShieldManualPreview(manualShieldDeploy);
			}
			if (manualShieldDeploy) {
				float deployProgress = boss->GetSideShieldPreviewDeployProgress();
				if (ImGui::SliderFloat("シールド展開率##boss", &deployProgress, 0.0f, 1.0f, "%.2f")) {
					boss->SetSideShieldPreviewDeployProgress(deployProgress);
				}
				ImGui::TextDisabled("0=閉じる / 1=全展開。停止中でも形状を確認できます。");
			}
		} else {
			ImGui::TextDisabled("ボス出現後に、シールドだけの表示へ切り替えられます。");
		}
		ImGui::Separator();
		ImGui::Text("発光膜の表示要素（4項目を個別に比較）");
		auto drawEnergyEffectCheckbox = [&tuning](const char* label, int effect) {
			bool enabled = (tuning.sideShieldEnergyEffects & effect) != 0;
			if (!ImGui::Checkbox(label, &enabled)) return false;
			if (enabled) tuning.sideShieldEnergyEffects |= effect;
			else tuning.sideShieldEnergyEffects &= ~effect;
			return true;
		};
		bool energyEffectsChanged = false;
		energyEffectsChanged |= drawEnergyEffectCheckbox("フレネル縁発光##boss", Boss::kSideShieldEnergyEffectFresnel);
		energyEffectsChanged |= drawEnergyEffectCheckbox("ハニカム格子##boss", Boss::kSideShieldEnergyEffectHoneycomb);
		energyEffectsChanged |= drawEnergyEffectCheckbox("走査線##boss", Boss::kSideShieldEnergyEffectScanline);
		energyEffectsChanged |= drawEnergyEffectCheckbox("プラズマ揺らぎ（模様が流れる）##boss", Boss::kSideShieldEnergyEffectFlicker);
		const char* scanStyles[] = { "縦方向（既存）", "中心から円状に拡散" };
		energyEffectsChanged |= ImGui::Combo("走査線の形##boss", &tuning.sideShieldEnergyScanStyle, scanStyles, IM_ARRAYSIZE(scanStyles));
		ImGui::TextDisabled("格子×走査線は交点だけ強く発光します。上下端はフェード＋細い発光枠、膜は加算合成です。");
		if (tuning.sideShieldVisualStyle != 1) {
			ImGui::TextDisabled("発光膜を選ぶと、ここで選んだ要素が表示されます。");
		}
		if (energyEffectsChanged) {
			if (Boss* boss = (context.findActiveBoss ? context.findActiveBoss() : nullptr)) {
				boss->SetTuning(tuning);
				boss->UpdateModel();
			}
			setStatus("発光膜の表示要素を更新しました。");
		}
		if (ImGui::Button("発光膜の設定を保存##saveEnergyEffects")) {
			SaveSettings("resources/boss_thruster_settings.json", context);
			if (context.readSettings) context.settings = context.readSettings();
		}
		ImGui::SameLine();
		ImGui::TextDisabled("変更したチェック状態と走査線の形を保存します。");
		if (context.focusDebugCameraOnShield) {
			if (ImGui::Button("左シールドを見る##boss")) context.focusDebugCameraOnShield(0);
			ImGui::SameLine();
			if (ImGui::Button("右シールドを見る##boss")) context.focusDebugCameraOnShield(1);
			ImGui::SameLine();
			if (ImGui::Button("ボス全体を見る##boss")) context.focusDebugCameraOnShield(-1);
		}
		if (context.selectSimulationCategory) {
			if (ImGui::Button("パーティクル調整へ##boss")) context.selectSimulationCategory(3);
			ImGui::SameLine();
			if (ImGui::Button("カメラ調整へ##boss")) context.selectSimulationCategory(4);
		}
		ImGui::TextDisabled("フリーカメラ: 右ドラッグで視点、WASDで移動、中ドラッグでパン、ホイールで前後移動。");
	}
	ImGui::Separator();
	ImGui::DragFloat3("ボス出現座標 (X,Y,Z)##boss", context.settings.position.data(), 0.25f, -100.0f, 100.0f, "%.2f");
	ImGui::SameLine();
	if (ImGui::Button("座標を保存##saveBossPosQuick")) {
		if (context.applySettings) context.applySettings(context.settings);
		SaveSettings("resources/boss_thruster_settings.json", context);
		if (context.readSettings) context.settings = context.readSettings();
	}

	Boss* activeBoss = (context.findActiveBoss ? context.findActiveBoss() : nullptr);
	if (ImGui::Button("この位置でボス戦を開始##boss") && context.startBossBattle) {
		if (context.applySettings) context.applySettings(context.settings);
		context.startBossBattle();
		setStatus("ボス戦を開始しました。再生中のまま砲台とスラスターを調整できます。");
		activeBoss = context.findActiveBoss ? context.findActiveBoss() : nullptr;
	}
	ImGui::SameLine();
	if (ImGui::Button("現在のボス位置を取得##boss") && activeBoss) {
		const Vector3 position = activeBoss->GetPosition();
		context.settings.position[0] = position.x;
		context.settings.position[1] = position.y;
		context.settings.position[2] = position.z;
	}
	if (activeBoss) {
		if (ImGui::Button("設定した座標へボスを移動##boss")) {
			activeBoss->SetPosition({ context.settings.position[0], context.settings.position[1], context.settings.position[2] });
			activeBoss->UpdateModel();
		}
		ImGui::SameLine();
		ImGui::TextColored(ImVec4(0.25f, 1.0f, 0.45f, 1.0f), "ボス出現中  HP: %d/%d", activeBoss->GetHP(), activeBoss->GetMaxHP());
		if (ImGui::Button("ボスを即時撃破##boss")) {
			// 通常のダメージ経路を通すことで、ゲーム側の撃破演出・クリア処理も同じように検証できる。
			activeBoss->TakeDamage(activeBoss->GetHP());
			setStatus("ボスを即時撃破しました。通常ゲームではクリア演出が始まります。");
		}
		ImGui::TextDisabled("ボス本体を即時撃破し、撃破演出を確認します。");
	}

	bool changed = false;
	if (ImGui::InputInt("ボス最大HP##boss", &tuning.maxHP)) {
		tuning.maxHP = std::clamp(tuning.maxHP, 1, 1000000);
		changed = true;
	}
	ImGui::TextDisabled("HP変更時は出現中のボスも満タンに更新します。下の保存ボタンで次回起動にも反映します。");
	if (ImGui::CollapsingHeader("砲台の回転・スライド##boss", ImGuiTreeNodeFlags_DefaultOpen)) {
		changed |= ImGui::Checkbox("主砲の横追尾 (ヨー)##boss", &tuning.mainTurretYawTracking);
		changed |= ImGui::Checkbox("主砲の縦追尾 (ピッチ)##boss", &tuning.mainTurretPitchTracking);
		changed |= ImGui::SliderFloat("主砲 横追尾の速さ##boss", &tuning.mainTurretYawFollow, 0.0f, 0.35f, "%.3f");
		changed |= ImGui::SliderFloat("主砲 縦追尾の速さ##boss", &tuning.mainTurretPitchFollow, 0.0f, 0.35f, "%.3f");
		changed |= ImGui::SliderFloat("主砲 最大仰角##boss", &tuning.mainTurretMaxPitch, 0.0f, 1.20f, "%.2f rad");
		ImGui::TextDisabled("艦首の左右2砲台: 横回転なし、ピッチ（上下回転）だけで照準します。中央砲・主砲は従来どおり横回転します。");
	}
	if (ImGui::CollapsingHeader("後部スラスター##boss", ImGuiTreeNodeFlags_DefaultOpen)) {
		changed |= ImGui::SliderInt("スラスター数##boss", &tuning.rearThrusterCount, 0, 12);
		changed |= ImGui::DragFloat3("スラスター位置補正##boss", &tuning.rearThrusterOffset.x, 0.02f, -2.0f, 2.0f, "%.2f");
		changed |= ImGui::SliderFloat("スラスター間隔調整##boss", &tuning.rearThrusterSpacing, 0.05f, 1.20f, "%.2f");
		changed |= ImGui::SliderFloat("炎の太さ##boss", &tuning.rearThrusterRadius, 0.02f, 1.20f, "%.2f");
		changed |= ImGui::SliderFloat("炎の長さ##boss", &tuning.rearThrusterLength, 0.05f, 6.00f, "%.2f");
		changed |= ImGui::SliderFloat("炎の明るさ##boss", &tuning.rearThrusterBrightness, 0.0f, 2.50f, "%.2f");
		changed |= ImGui::SliderFloat("根元フレア半径##boss", &tuning.rearThrusterFlareRadius, 0.02f, 1.50f, "%.2f");
		ImGui::TextDisabled("中央・左・右パネルの各4穴へ、合計12基を配置できます。");
	}
	if (ImGui::CollapsingHeader("側面シールド##boss", ImGuiTreeNodeFlags_DefaultOpen)) {
		const char* shieldVisualStyles[] = { "六角形（既存）", "発光膜（ピンポイントバリア風）" };
		changed |= ImGui::Combo("シールド外観##boss", &tuning.sideShieldVisualStyle,
			shieldVisualStyles, IM_ARRAYSIZE(shieldVisualStyles));
		const char* shieldCollisionModes[] = { "現行: 広い簡易領域", "推奨: 円弧シェル詳細判定" };
		changed |= ImGui::Combo("シールド当たり判定##boss", &tuning.sideShieldCollisionMode,
			shieldCollisionModes, IM_ARRAYSIZE(shieldCollisionModes));
		changed |= ImGui::SliderFloat("シールド不透明度##boss", &tuning.sideShieldOpacity, 0.05f, 1.0f, "%.2f");
		ImGui::TextDisabled(tuning.sideShieldVisualStyle == 0
			? "既存の六角形テクスチャを使います。"
			: "薄い水色の発光膜と、視線角度で明るくなる縁を使います。");
		ImGui::TextDisabled("変更は即時反映され、保存すると次回のボス戦にも反映されます。");
		ImGui::TextDisabled("デバッグコライダー: 赤=現行の簡易領域 / 水色=円弧シェル詳細領域");
	}
	if (changed) {
		if (activeBoss) {
			activeBoss->SetTuning(tuning);
			activeBoss->UpdateModel();
			setStatus("出現中のボスへ設定を反映しました。");
		} else {
			setStatus("設定しました。次のボス戦開始時に反映されます。");
		}
	}
	ImGui::Separator();
	if (ImGui::Button("ボスの位置・設定を保存##boss")) {
		SaveSettings("resources/boss_thruster_settings.json", context);
		if (context.readSettings) context.settings = context.readSettings();
	}
	ImGui::SameLine();
	if (ImGui::Button("保存したボスの位置・設定を読み込む##boss")) {
		LoadSettings("resources/boss_thruster_settings.json", true, context);
		if (context.readSettings) context.settings = context.readSettings();
	}
	ImGui::TextDisabled("保存先: resources/boss_thruster_settings.json (ボスHP・出現座標・砲台・スラスター・シールド設定)");
	if (context.applySettings) context.applySettings(context.settings);
	if (context.applyDisplay && !(context.display == originalDisplay)) context.applyDisplay(context.display);
	if (!context.statusMessage.empty()) {
		ImGui::TextWrapped("%s", context.statusMessage.c_str());
	}
#else
	(void)initialContext;
#endif
}

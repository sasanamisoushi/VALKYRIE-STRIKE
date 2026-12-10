#include "MissilePresetManager.h"
#include "AmmoManager.h"
#include "Game/bullet/MissileDirectionLimit.h"
#include "Game/bullet/MissileManager.h"
#include "GamePlaySceneHelpers.h"
#include <externals/imgui/imgui.h>
#include <fstream>
#include "engine/Input/Input.h"
#include "engine/base/Logger.h"
#include "engine/math/MyMath.h"

MissilePresetManager::MissilePresetManager(MissilePresetSceneContext context)
	: context_(std::move(context)) {}

void MissilePresetManager::RefreshMissilePresetNames() {
	missilePresetNames_[0].clear();
	missilePresetNames_[1].clear();

	std::ifstream ifs(kMissilePresetsFilePath);
	if (!ifs.is_open()) {
		selectedMissilePresetIndex_[0] = 0;
		selectedMissilePresetIndex_[1] = 0;
		return;
	}

	json root;
	try {
		ifs >> root;
	} catch (const std::exception& e) {
		CG2::Engine::GetLogger().Log(std::string("[MissilePresetManager] Failed to parse presets: ") + e.what());
		selectedMissilePresetIndex_[0] = 0;
		selectedMissilePresetIndex_[1] = 0;
		return;
	}

	const char *keys[] = { "normal", "homing" };
	for (int typeIndex = 0; typeIndex < 2; ++typeIndex) {
		if (!root.contains(keys[typeIndex]) || !root[keys[typeIndex]].is_array()) {
			continue;
		}

		for (const auto &presetData : root[keys[typeIndex]]) {
			if (presetData.is_object() && presetData.contains("name") && presetData["name"].is_string()) {
				missilePresetNames_[typeIndex].push_back(presetData["name"].get<std::string>());
			}
		}

		if (selectedMissilePresetIndex_[typeIndex] >= static_cast<int>(missilePresetNames_[typeIndex].size())) {
			selectedMissilePresetIndex_[typeIndex] = missilePresetNames_[typeIndex].empty()
				? 0
				: static_cast<int>(missilePresetNames_[typeIndex].size()) - 1;
		}
	}
}

bool MissilePresetManager::SaveMissilePreset(const std::string &filePath, int missileTypeIndex, const std::string &presetName) {
	if (!context_.readSettings) return false;
	auto settings = context_.readSettings();

	const int typeIndex = std::clamp(missileTypeIndex, 0, 1);
	const std::string trimmedName = TrimActionName(presetName);
	if (trimmedName.empty()) {
		missilePresetMessage_ = "保存名を入力してください。";
		return false;
	}

	json root;
	{
		std::ifstream ifs(filePath);
		if (ifs.is_open()) {
			try {
				ifs >> root;
			} catch (const std::exception& e) {
				CG2::Engine::GetLogger().Log(std::string("[MissilePresetManager] Resetting unreadable preset file: ") + e.what());
				root = json::object();
			}
		}
	}
	if (!root.is_object()) {
		root = json::object();
	}

	const char *keys[] = { "normal", "homing" };
	if (!root.contains(keys[typeIndex]) || !root[keys[typeIndex]].is_array()) {
		root[keys[typeIndex]] = json::array();
	}

	json preset;
	preset["name"] = trimmedName;
	if (typeIndex == 0) {
		preset["speed"] = settings.normalSpeed;
		preset["scale"] = settings.normalScale;
		preset["collisionRadius"] = settings.normalCollisionRadius;
		preset["lifeTime"] = settings.normalLifeTime;
		if (context_.ammoManager) {
			preset["magazineCapacity"] = context_.ammoManager->GetNormalMagazineCapacity();
		}
	} else {
		preset["speed"] = settings.homingSpeed;
		preset["homingStrength"] = settings.homingStrength;
		preset["scale"] = settings.homingScale;
		preset["collisionRadius"] = settings.homingCollisionRadius;
		preset["trailWidth"] = settings.homingTrailWidth;
		preset["lifeTime"] = settings.homingLifeTime;
		if (context_.ammoManager) {
			preset["magazineCapacity"] = context_.ammoManager->GetHomingMagazineCapacity();
		}
	}
	preset["muzzleOffset"] = settings.muzzleOffset;

	json &presets = root[keys[typeIndex]];
	bool updated = false;
	for (auto &existingPreset : presets) {
		if (existingPreset.is_object() && existingPreset.value("name", "") == trimmedName) {
			existingPreset = preset;
			updated = true;
			break;
		}
	}
	if (!updated) {
		presets.push_back(preset);
	}

	std::ofstream ofs(filePath, std::ios::trunc);
	if (!ofs.is_open()) {
		missilePresetMessage_ = "ミサイル設定を保存できませんでした。";
		return false;
	}

	ofs << root.dump(4);
	ofs.close();

	RefreshMissilePresetNames();
	for (size_t index = 0; index < missilePresetNames_[typeIndex].size(); ++index) {
		if (missilePresetNames_[typeIndex][index] == trimmedName) {
			selectedMissilePresetIndex_[typeIndex] = static_cast<int>(index);
			break;
		}
	}

	missilePresetMessage_ =
		std::string(typeIndex == 0 ? "通常弾" : "ホーミング") + "設定「" + trimmedName + "」を保存しました。";
	return true;
}

bool MissilePresetManager::ApplyMissilePreset(const std::string &filePath, int missileTypeIndex, const std::string &presetName) {
	if (!context_.readSettings || !context_.applySettings) return false;
	auto settings = context_.readSettings();

	const int typeIndex = std::clamp(missileTypeIndex, 0, 1);
	const std::string trimmedName = TrimActionName(presetName);
	if (trimmedName.empty()) {
		missilePresetMessage_ = "読み込むミサイル設定名がありません。";
		return false;
	}

	std::ifstream ifs(filePath);
	if (!ifs.is_open()) {
		missilePresetMessage_ = "ミサイル設定ファイルが見つかりません。";
		return false;
	}

	json root;
	try {
		ifs >> root;
	} catch (const std::exception& e) {
		CG2::Engine::GetLogger().Log(std::string("[MissilePresetManager] Failed to apply preset: ") + e.what());
		missilePresetMessage_ = "ミサイル設定ファイルを読み込めませんでした。";
		return false;
	}

	const char *keys[] = { "normal", "homing" };
	if (!root.contains(keys[typeIndex]) || !root[keys[typeIndex]].is_array()) {
		missilePresetMessage_ = "選択した種類の保存設定がありません。";
		return false;
	}

	const json *preset = nullptr;
	for (const auto &presetData : root[keys[typeIndex]]) {
		if (presetData.is_object() && presetData.value("name", "") == trimmedName) {
			preset = &presetData;
			break;
		}
	}
	if (!preset) {
		missilePresetMessage_ = "選択したミサイル設定が見つかりません。";
		return false;
	}

	if (typeIndex == 0) {
		settings.normalSpeed = ReadJsonFloat(*preset, "speed", settings.normalSpeed);
		settings.normalScale = ReadJsonFloat(*preset, "scale", settings.normalScale);
		settings.normalCollisionRadius = ReadJsonFloat(*preset, "collisionRadius", settings.normalCollisionRadius);
		settings.normalLifeTime = ReadJsonInt(*preset, "lifeTime", settings.normalLifeTime);
		if (context_.ammoManager && preset->contains("magazineCapacity")) {
			const int normCap = ReadJsonInt(*preset, "magazineCapacity", context_.ammoManager->GetNormalMagazineCapacity());
			context_.ammoManager->SetMagazineCapacities(normCap, context_.ammoManager->GetHomingMagazineCapacity());
		}
	} else {
		settings.homingSpeed = ReadJsonFloat(*preset, "speed", settings.homingSpeed);
		settings.homingStrength = ReadJsonFloat(*preset, "homingStrength", settings.homingStrength);
		settings.homingScale = ReadJsonFloat(*preset, "scale", settings.homingScale);
		settings.homingCollisionRadius = ReadJsonFloat(*preset, "collisionRadius", settings.homingCollisionRadius);
		settings.homingTrailWidth = ReadJsonFloat(*preset, "trailWidth", settings.homingTrailWidth);
		settings.homingLifeTime = ReadJsonInt(*preset, "lifeTime", settings.homingLifeTime);
		if (context_.ammoManager && preset->contains("magazineCapacity")) {
			const int homCap = ReadJsonInt(*preset, "magazineCapacity", context_.ammoManager->GetHomingMagazineCapacity());
			context_.ammoManager->SetMagazineCapacities(context_.ammoManager->GetNormalMagazineCapacity(), homCap);
		}
	}
	settings.muzzleOffset = ReadJsonFloat(*preset, "muzzleOffset", settings.muzzleOffset);

	context_.applySettings(settings);
	missilePresetMessage_ =
		std::string(typeIndex == 0 ? "通常弾" : "ホーミング") + "設定「" + trimmedName + "」を読み込みました。";
	return true;
}

void MissilePresetManager::DrawMissileSettingsUI() {
	if (!context_.readSettings) return;
	auto settings = context_.readSettings();

#ifdef ENABLE_IMGUI
	ImGui::Text("ミサイル設定");
	ImGui::DragFloat("発射位置距離", &settings.muzzleOffset, 0.05f, 0.0f, 5.0f, "%.2f");

	if (context_.applySettings) context_.applySettings(settings);
	if (context_.drawAmmoSettingsUI) {
		context_.drawAmmoSettingsUI();
	}

	ImGui::Separator();
	const char *presetTypes[] = { "通常弾", "ホーミング" };
	ImGui::Combo("保存する種類", &missilePresetTypeIndex_, presetTypes, IM_ARRAYSIZE(presetTypes));
	ImGui::InputText("ミサイル保存名", missilePresetName_, IM_ARRAYSIZE(missilePresetName_));
	if (ImGui::Button("この種類の設定を保存")) {
		SaveMissilePreset(kMissilePresetsFilePath, missilePresetTypeIndex_, missilePresetName_);
	}
	ImGui::SameLine();
	if (ImGui::Button("ミサイル保存一覧を更新")) {
		RefreshMissilePresetNames();
	}

	const int loadTypeIndex = std::clamp(missilePresetTypeIndex_, 0, 1);
	if (!missilePresetNames_[loadTypeIndex].empty()) {
		std::vector<const char *> presetItems;
		presetItems.reserve(missilePresetNames_[loadTypeIndex].size());
		for (const std::string &name : missilePresetNames_[loadTypeIndex]) {
			presetItems.push_back(name.c_str());
		}
		if (selectedMissilePresetIndex_[loadTypeIndex] >= static_cast<int>(presetItems.size())) {
			selectedMissilePresetIndex_[loadTypeIndex] = 0;
		}
		ImGui::Combo("読み込む設定", &selectedMissilePresetIndex_[loadTypeIndex], presetItems.data(), static_cast<int>(presetItems.size()));
		if (ImGui::Button("選択したミサイル設定を読み込む")) {
			ApplyMissilePreset(
				kMissilePresetsFilePath,
				loadTypeIndex,
				missilePresetNames_[loadTypeIndex][selectedMissilePresetIndex_[loadTypeIndex]]);
		}
	} else {
		ImGui::TextDisabled("%sの保存設定はまだありません。", presetTypes[loadTypeIndex]);
	}
	if (!missilePresetMessage_.empty()) {
		ImGui::TextWrapped("%s", missilePresetMessage_.c_str());
	}

	settings = context_.readSettings();
	ImGui::Separator();
	ImGui::Text("通常弾（左クリック）");
	ImGui::DragFloat("通常弾速度", &settings.normalSpeed, 0.05f, 0.1f, 6.0f, "%.2f");
	ImGui::DragFloat("通常弾サイズ", &settings.normalScale, 0.01f, 0.05f, 2.0f, "%.2f");
	ImGui::DragFloat("通常弾当たり判定", &settings.normalCollisionRadius, 0.01f, 0.05f, 2.0f, "%.2f");
	ImGui::SliderInt("通常弾寿命", &settings.normalLifeTime, 10, 900);

	ImGui::Separator();
	ImGui::Text("ホーミングミサイル（右クリック）");
	ImGui::DragFloat("追尾速度", &settings.homingSpeed, 0.05f, 0.1f, 6.0f, "%.2f");
	ImGui::DragFloat("曲がりやすさ", &settings.homingStrength, 0.005f, 0.0f, 0.6f, "%.3f");
	ImGui::DragFloat("ミサイルサイズ", &settings.homingScale, 0.01f, 0.05f, 3.0f, "%.2f");
	ImGui::DragFloat("ミサイル当たり判定", &settings.homingCollisionRadius, 0.01f, 0.05f, 3.0f, "%.2f");
	ImGui::DragFloat("煙の太さ", &settings.homingTrailWidth, 0.01f, 0.05f, 3.0f, "%.2f");
	ImGui::SliderInt("ミサイル寿命", &settings.homingLifeTime, 10, 1200);

	if (context_.applySettings) context_.applySettings(settings);
	ImGui::Separator();
	if (ImGui::Button("通常弾をテスト発射")) {
		FirePlayerMissile(MissileType::Normal);
	}
	ImGui::SameLine();
	if (ImGui::Button("ホーミングをテスト発射")) {
		FirePlayerMissile(MissileType::MissileWithTrail);
	}
	ImGui::TextDisabled("選択中だけ確認では、弾はこのテストボタンを押した時だけ出ます。");
#endif
}

bool MissilePresetManager::FirePlayerMissile(MissileType type, const Enemy*target, float horizontalOffset, bool consumeAmmo,
	const Vector3* targetPoint, bool forceForwardLaunch) {
	if (!context_.player || !context_.missileManager || !context_.makeMissileTuning) {
		return false;
	}
	if (consumeAmmo && (!context_.tryConsumeAmmo || !context_.tryConsumeAmmo(type))) {
		return false;
	}

	MissileTuning tuning = context_.makeMissileTuning(type);
	const bool fighterHomingLaunch = type == MissileType::MissileWithTrail &&
		context_.player->GetCurrentMode() == PlayerMode::Fighter;
	const bool forwardHomingLaunch = fighterHomingLaunch ||
		(type == MissileType::MissileWithTrail && forceForwardLaunch);
	const bool gerwalkNormalFire = type == MissileType::Normal &&
		context_.player->GetCurrentMode() == PlayerMode::Gerwalk;
	if (gerwalkNormalFire) tuning.minimumDirectionY = -0.5f; // 水平から下へ最大30度
	tuning.launchForwardBeforeHoming = forwardHomingLaunch;
	const Vector3 playerPos = context_.player->GetPosition();
	// 必殺技中は、固定された機体の向きではなく操作中のカメラ照準方向へ発射する。
	Vector3 forward = NormalizeOrVector3(forwardHomingLaunch && !forceForwardLaunch
		? context_.player->GetForwardVector() : context_.player->GetAttackDirection(), { 0.0f, 0.0f, 1.0f });
	if (gerwalkNormalFire) {
		forward = MissileDirectionLimit::ClampDownward(
			forward, context_.player->GetForwardVector(), tuning.minimumDirectionY);
	}
	Vector3 right = NormalizeOrVector3(CG2::Engine::MyMath::Cross({ 0.0f, 1.0f, 0.0f }, forward), { 1.0f, 0.0f, 0.0f });
	const float muzzleOffset = (std::max)(0.0f, context_.readSettings ? context_.readSettings().muzzleOffset : 0.0f);
	const Vector3 muzzlePos = {
		playerPos.x + forward.x * muzzleOffset + right.x * horizontalOffset,
		playerPos.y + forward.y * muzzleOffset,
		playerPos.z + forward.z * muzzleOffset + right.z * horizontalOffset,
	};

	Vector3 fireDirection = forward;
	// ファイターの誘導弾は、対象が背後でも機首方向に射出してから追尾する。
	const bool shouldAim = !forwardHomingLaunch && (target != nullptr || targetPoint != nullptr);

	if (shouldAim) {
		Vector3 targetPosition = targetPoint ? *targetPoint : target->GetAimPosition();
		if (!targetPoint) {
			const float collisionRadius = target->GetCollisionRadius();
			targetPosition.y += collisionRadius * 0.3f;
		}
		fireDirection = NormalizeOrVector3(SubtractVector3(targetPosition, muzzlePos), forward);
	}
	if (gerwalkNormalFire) {
		fireDirection = MissileDirectionLimit::ClampDownward(fireDirection, forward, tuning.minimumDirectionY);
	}

	const Vector3 playerVelocity = context_.player->GetVelocity();
	const float forwardSpeed = (std::max)(0.01f, tuning.speed) +
		(fighterHomingLaunch ? (std::max)(0.0f, CG2::Engine::MyMath::Dot(playerVelocity, forward)) : 0.0f);
	Vector3 velocity = forwardHomingLaunch
		? Vector3{ forward.x * forwardSpeed, forward.y * forwardSpeed, forward.z * forwardSpeed }
		: Vector3{ fireDirection.x * forwardSpeed + playerVelocity.x,
			fireDirection.y * forwardSpeed + playerVelocity.y,
			fireDirection.z * forwardSpeed + playerVelocity.z };
	if (gerwalkNormalFire) {
		const float speed = std::sqrt(LengthSqVector3(velocity));
		const Vector3 limitedDirection = MissileDirectionLimit::ClampDownward(
			velocity, forward, tuning.minimumDirectionY);
		velocity = { limitedDirection.x * speed, limitedDirection.y * speed, limitedDirection.z * speed };
	}

	context_.missileManager->Shoot(muzzlePos, velocity, type, tuning, target, targetPoint);
	return true;
}


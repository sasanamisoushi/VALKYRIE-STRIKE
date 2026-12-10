#include "StageLoader.h"
#include "engine/Utility/StageValidation.h"
#include "externals/json.hpp"
#include "3D/ModelManager.h"
#include "Game/enemy/Enemy.h"
#include "Game/enemy/JammerEnemy.h"
#include "Game/obstacle/Obstacle.h"
#include "Game/Player/Player.h"
#include <Windows.h>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <limits>
#include <unordered_map>

using json = nlohmann::json;

namespace {

bool TryReadVector3(const json& value, Vector3& result) {
	if (!value.is_array() || value.size() < 3 ||
		!value[0].is_number() || !value[1].is_number() || !value[2].is_number()) {
		return false;
	}
	const Vector3 parsed{ value[0].get<float>(), value[1].get<float>(), value[2].get<float>() };
	if (!std::isfinite(parsed.x) || !std::isfinite(parsed.y) || !std::isfinite(parsed.z)) {
		return false;
	}
	result = parsed;
	return true;
}

std::string ReadStringOrDefault(const json& object, const char* key, const char* fallback) {
	if (object.is_object() && object.contains(key) && object[key].is_string()) {
		return object[key].get<std::string>();
	}
	return fallback;
}

bool ReadBoolOrDefault(const json& object, const char* key, bool fallback) {
	if (object.is_object() && object.contains(key) && object[key].is_boolean()) {
		return object[key].get<bool>();
	}
	return fallback;
}

float ReadFloatOrDefault(const json& object, const char* key, float fallback) {
	if (object.is_object() && object.contains(key) && object[key].is_number()) {
		const float value = object[key].get<float>();
		if (std::isfinite(value)) {
			return value;
		}
	}
	return fallback;
}

int ReadNonNegativeIntOrDefault(const json& object, const char* key, int fallback) {
	if (!object.is_object() || !object.contains(key) || !object[key].is_number_integer()) {
		return fallback;
	}
	const json& value = object[key];
	if (value.is_number_unsigned()) {
		const uint64_t number = value.get<uint64_t>();
		return number <= static_cast<uint64_t>((std::numeric_limits<int>::max)())
			? static_cast<int>(number) : fallback;
	}
	const int64_t number = value.get<int64_t>();
	return number >= 0 && number <= (std::numeric_limits<int>::max)()
		? static_cast<int>(number) : fallback;
}

std::wstring Utf8ToWide(const std::string& text) {
	if (text.empty()) {
		return {};
	}

	int wideSize = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.c_str(), -1, nullptr, 0);
	if (wideSize <= 0) {
		return std::wstring(text.begin(), text.end());
	}

	std::wstring wideText(static_cast<size_t>(wideSize), L'\0');
	MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.c_str(), -1, wideText.data(), wideSize);
	if (!wideText.empty() && wideText.back() == L'\0') {
		wideText.pop_back();
	}
	return wideText;
}

Vector3 ToGamePosition(const Vector3 &point) {
	return {
		point.x,
		point.z,
		point.y
	};
}

std::unordered_map<std::string, EnemyFlightPath> LoadFlightPaths(const json &root) {
	std::unordered_map<std::string, EnemyFlightPath> paths;

	if (!root.contains("paths") || !root["paths"].is_array()) {
		return paths;
	}

	for (const auto &pathData : root["paths"]) {
		if (!pathData.is_object() || !pathData.contains("id") || !pathData["id"].is_string()) {
			continue;
		}

		EnemyFlightPath path;
		path.loop = ReadBoolOrDefault(pathData, "loop", false);
		path.speed = ReadFloatOrDefault(pathData, "speed", 0.05f);

		if (pathData.contains("points") && pathData["points"].is_array()) {
			for (const auto &point : pathData["points"]) {
				Vector3 position;
				if (point.is_array() && point.size() == 3 && TryReadVector3(point, position)) {
					path.points.push_back(ToGamePosition(position));
				}
			}
		}

		paths[pathData["id"].get<std::string>()] = std::move(path);
	}

	return paths;
}

std::vector<std::string> SplitStringByComma(const std::string& str) {
	std::vector<std::string> result;
	size_t start = 0;
	size_t end = str.find(',');
	while (end != std::string::npos) {
		std::string token = str.substr(start, end - start);
		// trim
		token.erase(0, token.find_first_not_of(" \t"));
		token.erase(token.find_last_not_of(" \t") + 1);
		if (!token.empty()) {
			result.push_back(token);
		}
		start = end + 1;
		end = str.find(',', start);
	}
	std::string token = str.substr(start);
	token.erase(0, token.find_first_not_of(" \t"));
	token.erase(token.find_last_not_of(" \t") + 1);
	if (!token.empty()) {
		result.push_back(token);
	}
	return result;
}

EnemySpawnData BuildEnemySpawnData(const json &objData, const Vector3 &position, const Vector3 &rotation, const std::unordered_map<std::string, EnemyFlightPath> &paths) {
	EnemySpawnData spawnData;
	spawnData.name = ReadStringOrDefault(objData, "name", "UnknownEnemy");
	spawnData.position = position;
	spawnData.rotation = rotation;

	std::string typeStr = "";
	if (objData.contains("enemy") && objData["enemy"].is_object() && objData["enemy"].contains("type") && objData["enemy"]["type"].is_string()) {
		typeStr = objData["enemy"]["type"].get<std::string>();
	} else if (objData.contains("enemy_type") && objData["enemy_type"].is_string()) {
		typeStr = objData["enemy_type"].get<std::string>();
	}
	spawnData.enemyType = typeStr;

	StageLoader::DetermineEnemyTypeFlags(typeStr, spawnData.name, spawnData.isGround, spawnData.isJammer, spawnData.isBoss);

	bool hasExplicitInitialSpawnSetting = false;
	bool explicitInitialSpawnValue = true;

	auto parseInitialSpawnFlag = [&](const json &container) {
		if (container.contains("is_initial_spawn") && container["is_initial_spawn"].is_boolean()) {
			hasExplicitInitialSpawnSetting = true;
			explicitInitialSpawnValue = container["is_initial_spawn"].get<bool>();
		} else if (container.contains("isInitialSpawn") && container["isInitialSpawn"].is_boolean()) {
			hasExplicitInitialSpawnSetting = true;
			explicitInitialSpawnValue = container["isInitialSpawn"].get<bool>();
		}
	};

	parseInitialSpawnFlag(objData);

	if (objData.contains("enemy") && objData["enemy"].is_object()) {
		const auto &enemyObj = objData["enemy"];
		parseInitialSpawnFlag(enemyObj);
	}

	if (objData.contains("path_id") && objData["path_id"].is_string()) {
		auto pathIt = paths.find(objData["path_id"].get<std::string>());
		if (pathIt != paths.end()) {
			spawnData.flightPath = pathIt->second;
		}
	}

	if (objData.contains("reinforcement") && objData["reinforcement"].is_object()) {
		const auto &reinforcement = objData["reinforcement"];
		parseInitialSpawnFlag(reinforcement);
		spawnData.reinforcementTriggerName = ReadStringOrDefault(reinforcement, "trigger", "");
		spawnData.reinforcementTriggerNames = SplitStringByComma(spawnData.reinforcementTriggerName);
		spawnData.remainingReinforcementTriggers = spawnData.reinforcementTriggerNames;
		
		spawnData.reinforcementDelayFrames = ReadNonNegativeIntOrDefault(reinforcement, "delay", 0);
	}

	if (spawnData.isBoss) {
		spawnData.isInitialSpawn = false;
	} else if (hasExplicitInitialSpawnSetting) {
		spawnData.isInitialSpawn = explicitInitialSpawnValue;
	} else {
		// 出現トリガーのある敵は、指定された敵が全て倒された後にのみ出現する。
		spawnData.isInitialSpawn = !spawnData.HasReinforcementTrigger();
	}

	return spawnData;
}

std::string GetObjectBaseName(const json& objData) {
	if (!objData.contains("name") || !objData["name"].is_string()) {
		return "ObstacleBox";
	}

	std::string objName = objData["name"].get<std::string>();
	size_t dotPos = objName.find('.');
	return (dotPos != std::string::npos) ? objName.substr(0, dotPos) : objName;
}

bool ResourceFileExists(const std::string& fileName) {
	std::string filePath = "resources/" + fileName;
	std::wstring widePath = Utf8ToWide(filePath);
	DWORD attributes = GetFileAttributesW(widePath.c_str());
	return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

bool TryLoadModelFile(const std::string& modelFile) {
	if (modelFile.empty()) {
		return false;
	}

	CG2::Engine::ModelManager* modelManager = CG2::Engine::ModelManager::GetInstance();
	if (modelManager->FindModel(modelFile) != nullptr) {
		return true;
	}

	if (!ResourceFileExists(modelFile)) {
		OutputDebugStringA((" [StageLoader] Model file not found: resources/" + modelFile + "\n").c_str());
		return false;
	}

	modelManager->LoadModel(modelFile);
	return modelManager->FindModel(modelFile) != nullptr;
}

std::string ResolveObstacleModelName(const json& objData) {
	std::string objectName = GetObjectBaseName(objData);
	if (objectName.find("StageBounds") != std::string::npos) {
		return objectName;
	}

	if (objData.contains("model") && objData["model"].is_string()) {
		std::string modelFile = objData["model"].get<std::string>();
		if (TryLoadModelFile(modelFile)) {
			return modelFile;
		}
	}

	return objectName;
}

void ApplyFlightPath(Enemy &enemy, const EnemySpawnData &spawnData) {
	if (spawnData.flightPath.IsValid()) {
		enemy.SetFlightPath(spawnData.flightPath.points, spawnData.flightPath.loop, spawnData.flightPath.speed);
	}
}

}

void StageLoader::DetermineEnemyTypeFlags(const std::string& typeStr, const std::string& nameStr, bool& outIsGround, bool& outIsJammer, bool& outIsBoss) {
	std::string upperType = typeStr;
	for (char &c : upperType) { c = static_cast<char>(toupper(static_cast<unsigned char>(c))); }
	std::string upperName = nameStr;
	for (char &c : upperName) { c = static_cast<char>(toupper(static_cast<unsigned char>(c))); }

	outIsBoss = false;
	outIsJammer = false;
	outIsGround = true; // 最強力なデフォルト設計：明示的に飛行型指定がない限りすべて地上敵(GroundEnemy)にする

	if (upperType == "BOSS" || upperName.find("BOSS") != std::string::npos) {
		outIsBoss = true;
		outIsGround = false;
		outIsJammer = false;
	} else if (upperType == "VF2" || upperType == "JAMMER" || upperName.find("VF2") != std::string::npos || upperName.find("JAMMER") != std::string::npos) {
		outIsJammer = true;
		outIsGround = false;
		outIsBoss = false;
	} else if (upperType == "VF1" || upperType == "FLY" || upperType == "AIR" || upperName.find("VF1") != std::string::npos) {
		outIsGround = false;
		outIsJammer = false;
		outIsBoss = false;
	} else {
		// VF3, GROUND, LAND, AIENEMY, その他のすべての雑魚敵は100%地上敵(GroundEnemy)とする
		outIsGround = true;
		outIsJammer = false;
		outIsBoss = false;
	}
}

bool StageLoader::LoadSceneJson(
	const std::string &filePath, 
	std::list<std::unique_ptr<Enemy>> &enemies,
	std::list<std::unique_ptr<Obstacle>> &obstacles,
	Player *player,
	std::vector<EnemySpawnData> *enemySpawns,
	std::optional<StagePlayerSpawn> *playerSpawn) {
	if (playerSpawn) {
		playerSpawn->reset();
	}
	
	// ファイルを開く
	std::ifstream ifs(filePath);
	if (!ifs.is_open()) {
		OutputDebugStringA((" [StageLoader] File not found: " + filePath + "\n").c_str());
#ifdef CG2_ENABLE_STAGE_VALIDATION
		CG2::Engine::StageValidation::SetErrorReport(filePath, "scene.json が見つかりません: " + filePath);
#endif
		return false;
	}

	// JSONをパース（解読）
	json root;
	try {
		ifs >> root;
	} catch (const json::parse_error &e) {
		std::string errorMsg = " [StageLoader] Parse error: " + std::string(e.what()) + "\n";
		OutputDebugStringA(errorMsg.c_str());
#ifdef CG2_ENABLE_STAGE_VALIDATION
		CG2::Engine::StageValidation::SetErrorReport(filePath, "JSON の解析に失敗しました: " + std::string(e.what()));
#endif
		return false;
	}

#ifdef CG2_ENABLE_STAGE_VALIDATION
	const CG2::Engine::StageValidation::Report &validationReport = CG2::Engine::StageValidation::ValidateSceneJson(root, filePath);
	// バリデーションエラーがあってもゲーム用ロードは中断せず、全オブジェクト（地形・敵）を必ず生成・ロードする
#endif
	if (!root.is_object() || !root.contains("objects") || !root["objects"].is_array()) {
		OutputDebugStringA((" [StageLoader] objects array is missing: " + filePath + "\n").c_str());
		return false;
	}

	std::unordered_map<std::string, EnemyFlightPath> flightPaths = LoadFlightPaths(root);

	// "objects" 配列をループで回す
	if (root.contains("objects") && root["objects"].is_array()) {

		for (auto &objData : root["objects"]) {
			if (!objData.is_object()) {
				continue;
			}
			auto readTransformVector = [](const json &transform, const char *key, const Vector3 &fallback) {
				if (!transform.is_object() || !transform.contains(key)) {
					return fallback;
				}

				Vector3 value;
				return TryReadVector3(transform[key], value) ? value : fallback;
			};

			const json emptyTransform = json::object();
			const json &transform = objData.contains("transform") && objData["transform"].is_object()
				? objData["transform"]
				: emptyTransform;

			// 1. 位置座標を取得 (BlenderのZをC++のYに、BlenderのYをC++のZに変換)
			const Vector3 blenderPosition = readTransformVector(transform, "translation", { 0.0f, 0.0f, 0.0f });
			Vector3 position = { blenderPosition.x, blenderPosition.z, blenderPosition.y };

			const Vector3 blenderScale = readTransformVector(transform, "scale", { 1.0f, 1.0f, 1.0f });
			Vector3 scale = { blenderScale.x, blenderScale.z, blenderScale.y };

			// 回転角を取得して度数法からラジアンへ変換 (BlenderのX->X, BlenderのZ->Y, BlenderのY->Z)
			const Vector3 blenderRotation = readTransformVector(transform, "rotation", { 0.0f, 0.0f, 0.0f });
			const float toRad = 3.14159265f / 180.0f;
			Vector3 rotation = {
				blenderRotation.x * toRad,
				blenderRotation.z * toRad,
				blenderRotation.y * toRad
			};

			// 2. カテゴリの取得と、未設定時のオブジェクト名による自動救済判別
			std::string name = ReadStringOrDefault(objData, "name", "");
			std::string category = "";
			if (objData.contains("category") && objData["category"].is_string()) {
				category = objData["category"].get<std::string>();
			} else if (objData.contains("game_obj_type") && objData["game_obj_type"].is_string()) {
				category = objData["game_obj_type"].get<std::string>();
			}

			std::string upperName = name;
			for (char &c : upperName) { c = static_cast<char>(toupper(static_cast<unsigned char>(c))); }

			if (category.empty() || category == "NONE") {
				if (upperName.find("PLAYER") != std::string::npos) {
					category = "PLAYER";
				} else if (upperName.find("ENEMY") != std::string::npos || upperName.find("VF3") != std::string::npos || upperName.find("VF1") != std::string::npos || upperName.find("BOSS") != std::string::npos) {
					category = "ENEMY";
				} else if (upperName.find("TERRAIN") != std::string::npos || upperName.find("STAGE") != std::string::npos || upperName.find("OBSTACLE") != std::string::npos || upperName.find("BLOCK") != std::string::npos || upperName.find("OBJECT") != std::string::npos) {
					category = "OBSTACLE";
				}
			}

			if (category == "PLAYER") {
				if (player || playerSpawn) {
					// プレイヤーの位置が大平山地形と正対する標準スタート位置に調整
					Vector3 safePlayerPos = position;
					if (safePlayerPos.y < 0.5f) {
						safePlayerPos.y = 1.5f;
					}
					if (playerSpawn) {
						*playerSpawn = StagePlayerSpawn{ safePlayerPos, rotation };
					} else {
						player->SetPosition(safePlayerPos);
						player->SetRotation(rotation);
					}
				}
				continue;
			}

			if (category == "ENEMY") {
				EnemySpawnData spawnData = BuildEnemySpawnData(objData, position, rotation, flightPaths);
				if (enemySpawns) {
					enemySpawns->push_back(spawnData);
				} else {
					std::unique_ptr<Enemy> newEnemy;
					if (spawnData.isJammer) newEnemy = std::make_unique<JammerEnemy>();
					else newEnemy = std::make_unique<Enemy>();
					newEnemy->Initialize(spawnData.position);
					newEnemy->SetRotation(spawnData.rotation);
					ApplyFlightPath(*newEnemy, spawnData);
					enemies.push_back(std::move(newEnemy));
				}
				continue;
			}

			if (category == "OBSTACLE") {
				auto newObstacle = std::make_unique<Obstacle>();
				std::string modelName = ResolveObstacleModelName(objData);
				
				Vector3 initPos = position;
				Vector3 initRot = rotation;
				Vector3 initScale = scale;
				std::string objectName = GetObjectBaseName(objData);
				newObstacle->Initialize(modelName, initPos, initRot, initScale);

				if (objData.contains("useMeshCollider") && objData["useMeshCollider"].is_boolean()) {
					newObstacle->SetUseMeshCollider(objData["useMeshCollider"].get<bool>());
				}
				if (objData.contains("isCollisionEnabled") && objData["isCollisionEnabled"].is_boolean()) {
					newObstacle->SetCollisionEnabled(objData["isCollisionEnabled"].get<bool>());
				}
				if (objData.contains("collisionOffset") && objData["collisionOffset"].is_array()) {
					const auto &arr = objData["collisionOffset"];
					Vector3 offset;
					if (arr.size() == 3 && TryReadVector3(arr, offset)) {
						newObstacle->SetCollisionOffset(offset);
					}
				}
				if (objData.contains("collisionScale") && objData["collisionScale"].is_array()) {
					const auto &arr = objData["collisionScale"];
					Vector3 collisionScale;
					if (arr.size() == 3 && TryReadVector3(arr, collisionScale)) {
						newObstacle->SetCollisionScale(collisionScale);
					}
				}

				// 地形モデルは強制的にメッシュコライダーを使用する
				objectName = GetObjectBaseName(objData);
				if (objectName.find("Terrain") != std::string::npos || objectName.find("terrain") != std::string::npos) {
					newObstacle->SetUseMeshCollider(true);
				}

				if (modelName.find("StageBounds") != std::string::npos) {
					newObstacle->SetStageBounds(true);
				}
				// プレイヤー／敵の更新より前から地形三角形を使えるよう、生成直後に構築する。
				newObstacle->Update();
				obstacles.push_back(std::move(newObstacle));
				continue;
			}
		}
	}
	return true;
}

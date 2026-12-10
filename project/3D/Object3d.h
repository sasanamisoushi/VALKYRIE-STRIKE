#pragma once
#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl.h>
#include <DirectXMath.h>
#include <string>
#include <vector>
#include <cstdint>
#include <cassert>
#include <MyMath.h>
#include"Model.h"
#include "ModelManager.h"
#include "engine/Camera/Camera.h"
#include <memory>

namespace CG2::Engine {

class Object3dCommon;

struct TransformationMatrix {
	Matrix4x4 WVP;
	Matrix4x4 World;
	Matrix4x4 WorldInverseTranspose;
};

struct DirectionalLight {
	Vector4 color; //ライトの色
	Vector3 direction;
	float intensity;
};

struct CameraForGPU {
	Vector3 worldPosition;
};

// 環境マップ・クリップ面・距離フォグの設定構造体（HLSLと合わせる）
struct EnvMapParam {
	int32_t enable;
	float weight;
	float padding[2];
	// ワールド空間のクリップ面。normal.xyz * worldPosition + distance が
	// 0 未満のピクセルを描画しない。演出用にオブジェクト単位で利用する。
	Vector4 clipPlane = { 0.0f, 0.0f, 0.0f, 0.0f };
	int32_t clipPlaneEnabled = 0;
	float fogStart = 420.0f;
	float fogEnd = 1650.0f;
	int32_t fogEnabled = 0;
	Vector3 fogColor = { 0.68f, 0.78f, 0.88f };
	float fogPadding = 0.0f;
	int32_t heightFogEnabled = 0;
	float heightFogBottom = 52.0f;
	float heightFogTop = 155.0f;
	float heightFogStrength = 0.78f;
};

class Object3d {
public: 

	//初期化
	void Initialize(Object3dCommon *object3dCommon);

	//更新
	void Update(CG2::Engine::Camera* renderCamera = nullptr);

	//描画
	void Draw();

	//座標変換行列データ作成
	void CreateTransformationData();

	//平行光源データ作成
	void CreateDirectionLightData();

	// カメラデータ作成関数
	void CreateCameraData();

	// データ作成関数
	void CreateEnvMapParamData();

	//セッター
	void SetModel(const std::string &filepath);
	void SetModelPointer(Model* modelPtr) { this->model = modelPtr; }
	void SetScale(const Vector3 &scale) { this->transform.scale = scale; }
	void SetRotate(const Vector3 &rotate) { this->transform.rotate = rotate; this->useQuaternion_ = false; }
	void SetTranslate(const Vector3 &translate) { this->transform.translate = translate; }
	void SetCamera(CG2::Engine::Camera *camera) { this->camera = camera; }
	void SetQuaternionRotate(const Quaternion& q) { this->quaternionRotate_ = q; this->useQuaternion_ = true; }
	void SetEnvironmentMapEnabled(bool enabled) {
		if (envMapParamData_) {
			envMapParamData_->enable = enabled ? 1 : 0;
		}
	}
	void SetWorldClipPlane(const Vector3& normal, float distance) {
		if (envMapParamData_) {
			envMapParamData_->clipPlane = { normal.x, normal.y, normal.z, distance };
			envMapParamData_->clipPlaneEnabled = 1;
		}
	}
	void ClearWorldClipPlane() {
		if (envMapParamData_) {
			envMapParamData_->clipPlaneEnabled = 0;
		}
	}

	void CreateSkinCluster(const Skeleton& skeleton);
	bool HasValidSkinCluster() const { return skinCluster.IsValid(); }
	void UpdateSkinCluster(const Skeleton& skeleton);

	//ゲッター
	const Vector3 &GetScale()const { return transform.scale; }
	const Vector3 &GetRotate()const { return transform.rotate; }
	const Vector3 &GetTranslate()const { return transform.translate; }
	const Quaternion& GetQuaternionRotate() const { return quaternionRotate_; }
	const DirectionalLight* GetDirectionalLightData() const { return directionLightData; }
	void SetDirectionalLightAppearance(const Vector4& color, float intensity) {
		if (directionLightData) {
			directionLightData->color = color;
			directionLightData->intensity = (std::max)(0.0f, intensity);
		}
	}
	Model* GetModel() { return model; }
	const Model* GetModel() const { return model; }
	void SetFogEnabled(bool enabled) { fogEnabled_ = enabled; }
	bool IsFogEnabled() const { return fogEnabled_; }

private:
	EulerTransform transform{};
	SkinCluster skinCluster{};

	Object3dCommon *object3dCommon = nullptr;

	
	std::unique_ptr<MyMath> math = std::make_unique<MyMath>();

	//座標変換行列バッファリソース
	Microsoft::WRL::ComPtr<ID3D12Resource> wvpResource;
	TransformationMatrix *transformationMatrixData = nullptr;

	//平行光源リソース
	Microsoft::WRL::ComPtr<ID3D12Resource> directionLightResource;
	DirectionalLight *directionLightData = nullptr;

	

	bool useMonsterBall = true;


	//モデル
	Model *model = nullptr;

	//カメラ
	CG2::Engine::Camera *camera = nullptr;

	// カメラ用リソースとマップ用ポインタ
	Microsoft::WRL::ComPtr<ID3D12Resource> cameraResource;
	CameraForGPU *cameraData = nullptr;
	

	// 環境マップパラメータ用のリソースとポインタ
	Microsoft::WRL::ComPtr<ID3D12Resource> envMapParamResource_;
	EnvMapParam *envMapParamData_ = nullptr;

	bool useQuaternion_ = false;
	Quaternion quaternionRotate_ = {0.0f, 0.0f, 0.0f, 1.0f};
	// 通常オブジェクトは霧を使わない。遠景の湖面・山並みだけが明示的に有効化する。
	bool fogEnabled_ = false;
};

} // namespace CG2::Engine

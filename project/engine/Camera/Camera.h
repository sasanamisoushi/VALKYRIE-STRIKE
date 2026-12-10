#pragma once
#include <cmath>
#include "MyMath.h"
#include <WinApp.h>
#include <memory>

struct EulerTransform {
	Vector3 scale;
	Vector3 rotate;
	Vector3 translate;
};

struct QuaternionTransform {
	Vector3 scale;
	Quaternion rotate;
	Vector3 translate;
};

namespace CG2::Engine {

class Camera {
public:

	//更新
	virtual void Update();

	//コンストラクタ
	Camera();

	// 仮想デストラクタを追加する（継承の安全のため）
	virtual ~Camera() = default;


	//setter
	void SetRotate(const Vector3 &rotate) { this->transform.rotate=rotate; }
	void SetTranslate(const Vector3 &translate) { this->transform.translate = translate; }
	void SetFovY(float fov) { if (std::isfinite(fov) && fov > 0.001f && fov < 3.1405f) horizontal_ = fov; }
	float GetFovY() const { return horizontal_; }
	void SetAspectRatio(float ratio) { if (std::isfinite(ratio) && ratio > 0.0001f) aspectRatio_ = ratio; }
	void SetNearClip(float nearClip) { SetClipPlanes(nearClip, furClipRange_); }
	void SetFarClip(float farClip) { SetClipPlanes(nearClipRange_, farClip); }
	bool SetClipPlanes(float nearClip, float farClip) {
		if (!std::isfinite(nearClip) || !std::isfinite(farClip) || nearClip <= 0.0f || farClip - nearClip < 0.0001f) return false;
		nearClipRange_ = nearClip; furClipRange_ = farClip; return true;
	}
	void SetQuaternion(const Quaternion &q) {
		this->quaternion_ = q;
		this->useQuaternion_ = true; // フラグをONにする
	}
	//getter
	const Matrix4x4 &GetWorldMatrix() const { return worldMatrix; }
	const Matrix4x4 &GetViewMatrix()const { return viewMatrix; }
	const Matrix4x4 &GetProjectionMatrix()const { return projectionMatrix;}
	const Matrix4x4 &GetViewProjectionMatrix()const { return viewProjectionMatrix; }
	const Vector3 &GetRotate()const { return transform.rotate; }
	const Vector3 &GetTranslate()const { return transform.translate; }

private:
	
	EulerTransform transform;

	// クォータニオン用の変数と、切り替えフラグ
	Quaternion quaternion_ = { 0.0f, 0.0f, 0.0f, 1.0f }; 
	bool useQuaternion_ = false;

	Matrix4x4 worldMatrix;
	Matrix4x4 viewMatrix;

	std::unique_ptr<MyMath> math_ = std::make_unique<MyMath>();

	Matrix4x4 projectionMatrix;
	float horizontal_= 0.45f;  //水平方向視野角
	float aspectRatio_ = float(CG2::Engine::WinApp::kClientWidth) / float(CG2::Engine::WinApp::kClientHeight); //アスペクト比
	float nearClipRange_ = 0.1f; //ニアクリップ距離
	float furClipRange_ = 3000.0f; //ファークリップ距離

	//合成行列
	Matrix4x4 viewProjectionMatrix;
};

} // namespace CG2::Engine


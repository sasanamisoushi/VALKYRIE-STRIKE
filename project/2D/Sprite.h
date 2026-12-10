#pragma once
#include "MyMath.h"
#include <cstdint>
#include <Windows.h>
#include <wrl.h>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <string>
#include <memory>


using Microsoft::WRL::ComPtr;


namespace CG2::Engine {

class SpriteCommon;

class Sprite {
public:
	//初期化
	void Initialize(SpriteCommon *spriteCommon, const std::string &textureFilePath);

	//更新処理
	void Update();

	//描画
	void Draw();

	//テクスチャ差し替え
	void TextureReplacement(const std::string &textureFilePath);

	~Sprite();

	//頂点データ
	struct VertexData {
		Vector4 Position;
		Vector2 Texcoord;
		Vector3 normal;
	};

	//マテリアルデータ
	struct Material {
		Vector4 color;
		int32_t enableLighting;
		float padding[3];
		Matrix4x4 uvTransform;
		float shininess;
	};

	//座標変換秒列データ
	struct TransformationMatrix {
		Matrix4x4 WVP;
		Matrix4x4 World;
	};
	
	struct EulerTransform {
		Vector3 scale;
		Vector3 rotate;
		Vector3 translate;
	};

	//--------getter-------
	//位置
	const Vector2 &GetPosition()const { return position_; }
	//回転
	float GetRotation() const { return rotation_; }
	//色
	const Vector4 &GetColor()const { return materialData_->color; }
	//サイズ
	const Vector2 &GetSize()const { return size_; }
	//アンカーポイント
	const Vector2 &GetAnchorPoint()const { return anchorPoint_; }
	//左右フリップ
	bool GetIsFlipX()const { return isFlipX_; }
	//上下フリップ
	bool GetIsFlipY()const { return isFlipY_; }
	//テクスチャ左上座標
	const Vector2 &GetTextureLeftTop()const { return textureLeftTop_; }
	//テクスチャ切り出しサイズ
	const Vector2 &GetTextureSize()const { return textureSize_; }

	//---------setter-----------
	//位置
	void SetPosition(const Vector2 &position) { position_ = position; }
	//回転
	void SetRotation(float rotation) { rotation_ = rotation; }
	//色
	void SetColor(const Vector4 &color) { materialData_->color = color; }
	//サイズ
	void SetSize(const Vector2 &size) { size_ = size; }
	//アンカーポイント
	void SetAnchorPoint(const Vector2 &anchorPoint) { anchorPoint_ = anchorPoint; }
	//左右フリップ
	bool SetIsFlipX(bool isFlipX) { this->isFlipX_ = isFlipX; }
	//上下フリップ
	bool SetIsFlipY(bool isFlipY) { this->isFlipY_ = isFlipY; }
	//テクスチャ左上座標
	void SetTextureLeftTop(const Vector2 &textureLeftTop) { textureLeftTop_ = textureLeftTop; }
	//テクスチャ切り出しサイズ
	void SetTextureSize(const Vector2 &textureSize) { textureSize_ = textureSize; }
	// ピクセルシェーダーで適用するUV変換。回転やスクロールをスプライト本体の形状と分離できる。
	void SetUVTransform(const Matrix4x4& uvTransform) { materialData_->uvTransform = uvTransform; }

private:
	SpriteCommon *spriteCommon_ = nullptr;
	std::unique_ptr<MyMath> math_;

	// 頂点バッファ
	ComPtr<ID3D12Resource> vertexResource_;

	// インデックスバッファ
	ComPtr<ID3D12Resource> indexResource_;

	//バッファリソース内のデータを指するポインタ
	VertexData *vertexData_ = nullptr;
	uint32_t *indexData_ = nullptr;

	//バッファリソースの使い道を補足するバッファビュー
	D3D12_VERTEX_BUFFER_VIEW vertexBufferView_{};
	D3D12_INDEX_BUFFER_VIEW indexBufferView_{};

	//頂点データ作成
	void CreateVertexData();

	//マテリアルリソースを作る
	ComPtr<ID3D12Resource> materialResource_;
	//マテリアルにデータを書き込む
	Material *materialData_ = nullptr;

	//マテリアルデータの作成
	void CreateMaterialData();

	//Sprite用のTransformationMatrix用のリソースを作る
	ComPtr<ID3D12Resource> transformationMatrixResource_;
	//データを書き込む
	TransformationMatrix *transformationMatrixData_ = nullptr;

	//座標変換行列データ作成
	void CreateTransformationData();

	//位置
	Vector2 position_ = { 0.0f,0.0f };

	//回転
	float rotation_ = 0.0f;

	//サイズ
	Vector2 size_ = { 640.0f,360.0f };

	//テクスチャ番号
	uint32_t textureIndex_ = 0;

	//アンカーポイント
	Vector2 anchorPoint_ = { 0.0f,0.0f };

	//左右フリップ
	bool isFlipX_ = false;

	//上下フリップ
	bool isFlipY_ = false;

	//テクスチャ左上座標
	Vector2 textureLeftTop_ = { 0.0f,0.0f };

	//テクスチャ切り出しサイズ
	Vector2 textureSize_ = { 60.0f,60.0f };

	//テクスチャサイズをイメージに合わせる
	void AdjustTextureSize();

	// テクスチャファイルパス
	std::string textureFilePath_;

};

} // namespace CG2::Engine


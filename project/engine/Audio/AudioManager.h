#pragma once
#include <xaudio2.h>
#include <wrl.h>
#include <string>
#include <cstdint>
#include <memory>
#include <vector>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>

namespace CG2::Engine {
//音声データ
struct SoundData {
	//波形フォーマット
	WAVEFORMATEX wfex;
	//音声データバッファ
	std::vector<BYTE> buffer;
};


//チャンクヘッダ
struct ChunkHeader {
	char id[4];  //チャンク毎のID
	int32_t size; //チャンクサイズ
};

//RIFFヘッダチャンク
struct RiffHeader {
	ChunkHeader chunk; //"RIFF"
	char type[4];   //"WAVE"
};

//FMTチャンク
struct FormatChunk {
	ChunkHeader chunk; //"fmt"
	WAVEFORMATEX fmt;  //波形フォーマット
};

class AudioManager {
public:
	//シングルトンインスタンスの取得
	static AudioManager *GetInstance();
	
	//終了処理
	void Finalize();

	//初期化
	void Initialize();
	
	//WAVファイルの読み込み
	SoundData LoadWave(const std::string &filename);

	//音声読み込み(MFを使った版)
	SoundData LoadAudio(const std::string &filename);

	//音声再生
	IXAudio2SourceVoice *PlayWave(const SoundData &soundData, bool loop = false);

	// アプリ全体の音量（0.0: ミュート / 1.0: 通常）
	void SetMasterVolume(float volume);
	float GetMasterVolume() const { return masterVolume_; }
	bool IsAudioAvailable() const { return xAudio2_ != nullptr && masterVoice_ != nullptr; }

	//音声データの解放
	void UnloadWave(SoundData &soundData);

	struct ConstructionKey {
	private:
		ConstructionKey() = default;
		friend class AudioManager;
	};
	explicit AudioManager(ConstructionKey) {}
	~AudioManager() = default;

private:
	static std::unique_ptr<AudioManager> instance;

	AudioManager(const AudioManager &)=delete;
	AudioManager &operator=(const AudioManager &) = delete;

	//XAudio2のインターフェース
	Microsoft::WRL::ComPtr<IXAudio2> xAudio2_;
	IXAudio2MasteringVoice *masterVoice_ = nullptr;
	float masterVolume_ = 1.0f;
	bool comInitialized_ = false;
	bool mfInitialized_ = false;

};
}

